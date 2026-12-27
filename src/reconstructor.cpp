// ============================================================================
// reconstructor.cpp - Implementation of the Reconstruction Engine
// ============================================================================

#include "reconstructor.h"

#include <Eigen/Eigenvalues>

#include <cmath>
#include <cstdlib>
#include <limits>
#include <stdexcept>

const std::vector<Method>& all_methods() {
    static const std::vector<Method> methods = {
        Method::back_projection, Method::least_squares, Method::tikhonov, Method::smooth};
    return methods;
}

std::string to_string(Method method) {
    switch (method) {
        case Method::back_projection: return "back-projection";
        case Method::least_squares:   return "least-squares";
        case Method::tikhonov:        return "tikhonov";
        case Method::smooth:          return "smooth";
    }
    throw std::invalid_argument("unknown method");
}

Method method_from_string(const std::string& name) {
    for (Method m : all_methods()) {
        if (to_string(m) == name) return m;
    }
    throw std::invalid_argument("unknown method '" + name
        + "' (try back-projection, least-squares, tikhonov or smooth)");
}

namespace {

// ============================================================================
// blur_rows - compute C W^T, where C[a][b] = exp(-distance(a, b) / length)
// ============================================================================
// C is voxels x voxels, so it's never built. W only has a few dozen non-zeros
// per link, and each one spreads over the grid with a weight that depends only
// on how many voxels away it is. those weights go in a small lookup table.
// ============================================================================
Eigen::MatrixXd blur_rows(const WeightMatrix& W, const VoxelGrid& grid, double length) {
    const int nx = grid.get_nx(), ny = grid.get_ny(), nz = grid.get_nz();
    const double vs = grid.get_voxel_size();

    // row of the table = offset along x, column = offset along y and z
    Eigen::MatrixXd table(nx, ny * nz);
    for (int dz = 0; dz < nz; ++dz) {
        for (int dy = 0; dy < ny; ++dy) {
            for (int dx = 0; dx < nx; ++dx) {
                const double distance = vs * std::sqrt(double(dx) * dx + double(dy) * dy
                                                       + double(dz) * dz);
                table(dx, dy + dz * ny) = std::exp(-distance / length);
            }
        }
    }

    Eigen::MatrixXd result = Eigen::MatrixXd::Zero(W.cols(), W.rows());
    for (int link = 0; link < W.rows(); ++link) {
        double* out = result.col(link).data();
        for (WeightMatrix::InnerIterator it(W, link); it; ++it) {
            int i, j, k;
            grid.to_3d_index(static_cast<size_t>(it.col()), i, j, k);
            double* voxel = out;
            for (int z = 0; z < nz; ++z) {
                for (int y = 0; y < ny; ++y) {
                    const double* near = table.col(std::abs(y - j) + std::abs(z - k) * ny).data();
                    for (int x = 0; x < nx; ++x) {
                        *voxel++ += it.value() * near[std::abs(x - i)];
                    }
                }
            }
        }
    }
    return result;
}

} // namespace

Reconstructor::Reconstructor(const ForwardModel& forward, const VoxelGrid& grid,
                             double correlation_length)
    : W_(forward.weights()), empty_grid_(grid)
{
    if (static_cast<int>(grid.get_total()) != forward.num_voxels()) {
        throw std::invalid_argument("grid and forward model have different sizes");
    }
    if (!(correlation_length > 0.0) || !std::isfinite(correlation_length)) {
        throw std::invalid_argument("correlation length must be positive");
    }
    empty_grid_.reset();

    plain_ = diagonalise(Eigen::MatrixXd(W_ * W_.transpose()));
    smoothed_Wt_ = blur_rows(W_, grid, correlation_length);
    smooth_ = diagonalise(W_ * smoothed_Wt_);
}

Reconstructor::Spectrum Reconstructor::diagonalise(const Eigen::MatrixXd& matrix) {
    const Eigen::SelfAdjointEigenSolver<Eigen::MatrixXd> solver(matrix);
    if (solver.info() != Eigen::Success) {
        throw std::runtime_error("could not diagonalise the link matrix");
    }
    // these matrices can't have negative eigenvalues, so any are rounding error
    return {solver.eigenvectors(), solver.eigenvalues().cwiseMax(0.0)};
}

void Reconstructor::check(const Eigen::VectorXd& measurements) const {
    if (measurements.size() != W_.rows()) {
        throw std::invalid_argument("expected one measurement per link");
    }
    if (!measurements.allFinite()) {
        throw std::invalid_argument("measurements must be finite numbers");
    }
}

// (U S U^T + lambda I)^-1 y  =  U (S + lambda)^-1 U^T y
Eigen::VectorXd Reconstructor::solve(const Spectrum& s, const Eigen::VectorXd& y,
                                     double lambda) {
    const Eigen::ArrayXd scaled = (s.vectors.transpose() * y).array()
                                  / (s.values.array() + lambda);
    return s.vectors * scaled.matrix();
}

// ============================================================================
// pick_lambda - generalised cross-validation
// ============================================================================
// the idea: hide one reading, reconstruct from the rest, and see how well the
// image predicts the hidden one. too little regularisation fits the noise and
// predicts badly, too much ignores the data and predicts badly. GCV is a
// shortcut that scores this for every reading at once, without re-solving:
//
//                 mean( (r_i * z_i)^2 )               lambda
//   score  =     -----------------------   ,  r_i = ------------
//                    mean( r_i )^2                  s_i + lambda
//
// where z = U^T y and s are the eigenvalues. it needs no knowledge of the
// noise level. Golub, Heath and Wahba (1979), Technometrics 21(2):215-223
// ============================================================================
double Reconstructor::pick_lambda(const Spectrum& s, const Eigen::VectorXd& y) {
    const Eigen::ArrayXd z = (s.vectors.transpose() * y).array();
    const double largest = s.values.maxCoeff();
    double best_lambda = largest;
    double best_score = std::numeric_limits<double>::infinity();

    // 10^-5 to 10^2 times the largest eigenvalue, 10 steps per factor of 10
    for (int step = -50; step <= 20; ++step) {
        const double lambda = largest * std::pow(10.0, step / 10.0);
        const Eigen::ArrayXd r = lambda / (s.values.array() + lambda);
        const double score = (r * z).square().mean() / (r.mean() * r.mean());
        if (score < best_score) {
            best_score = score;
            best_lambda = lambda;
        }
    }
    return best_lambda;
}

double Reconstructor::choose_lambda(Method method, const Eigen::VectorXd& measurements) const {
    check(measurements);
    if (method == Method::tikhonov) return pick_lambda(plain_, measurements);
    if (method == Method::smooth) return pick_lambda(smooth_, measurements);
    throw std::invalid_argument(to_string(method) + " doesn't use lambda");
}

// the eigenvalues add up to the diagonal of W C W^T, one entry per link
double Reconstructor::average_strength(Method method) const {
    if (method == Method::tikhonov) return plain_.values.mean();
    if (method == Method::smooth) return smooth_.values.mean();
    throw std::invalid_argument(to_string(method) + " doesn't use lambda");
}

Eigen::VectorXd Reconstructor::reconstruct(Method method, const Eigen::VectorXd& measurements,
                                           double lambda) const {
    check(measurements);
    const bool automatic = lambda == AUTO;
    if (!automatic && (!(lambda > 0.0) || !std::isfinite(lambda))) {
        throw std::invalid_argument("lambda must be positive");
    }

    Eigen::VectorXd image;
    switch (method) {
        case Method::back_projection:
            image = W_.transpose() * measurements;
            break;

        case Method::least_squares: {
            // W W^T is singular when links carry duplicate information. those
            // directions have a zero eigenvalue and must be dropped rather than
            // divided by, which gives the Moore-Penrose pseudoinverse.
            const double cutoff = plain_.values.maxCoeff() * 1e-10;
            const Eigen::ArrayXd z = (plain_.vectors.transpose() * measurements).array();
            const Eigen::ArrayXd scaled =
                (plain_.values.array() > cutoff).select(z / plain_.values.array(), 0.0);
            image = W_.transpose() * (plain_.vectors * scaled.matrix());
            break;
        }

        case Method::tikhonov:
            image = W_.transpose() * solve(plain_, measurements,
                automatic ? pick_lambda(plain_, measurements) : lambda);
            break;

        case Method::smooth:
            image = smoothed_Wt_ * solve(smooth_, measurements,
                automatic ? pick_lambda(smooth_, measurements) : lambda);
            break;
    }
    return image.cwiseMax(0.0);
}

Eigen::VectorXd Reconstructor::back_projection(const Eigen::VectorXd& y) const {
    return reconstruct(Method::back_projection, y);
}
Eigen::VectorXd Reconstructor::least_squares(const Eigen::VectorXd& y) const {
    return reconstruct(Method::least_squares, y);
}
Eigen::VectorXd Reconstructor::tikhonov(const Eigen::VectorXd& y, double lambda) const {
    return reconstruct(Method::tikhonov, y, lambda);
}
Eigen::VectorXd Reconstructor::smooth(const Eigen::VectorXd& y, double lambda) const {
    return reconstruct(Method::smooth, y, lambda);
}

VoxelGrid Reconstructor::to_grid(const Eigen::VectorXd& image) const {
    if (image.size() != W_.cols()) {
        throw std::invalid_argument("expected one value per voxel");
    }
    VoxelGrid grid = empty_grid_;
    Eigen::Map<Eigen::VectorXd>(grid.data().data(), image.size()) = image;
    return grid;
}
