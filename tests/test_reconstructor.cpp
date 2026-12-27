// the solver uses rearranged formulas for speed. most of these tests compare
// it with the textbook version, computed the slow and obvious way.

#include "reconstructor.h"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <stdexcept>

using Catch::Matchers::WithinAbs;
using Eigen::MatrixXd;
using Eigen::VectorXd;

namespace {

struct Fixture {
    NodeNetwork network = NodeNetwork::create_named("ring16", 2.0, 2.0, 2.0);
    VoxelGrid grid = VoxelGrid(2.0, 2.0, 2.0, 0.25);
    ForwardModel forward = ForwardModel(grid, network);
    Reconstructor reconstructor = Reconstructor(forward, grid);
    MatrixXd W = MatrixXd(forward.weights());

    VectorXd measure(double noise = 0.5) const {
        Scene scene;
        scene.add_person("person", 0.8, 1.3);
        Random random(4);
        return simulate_measurements(scene, network, noise, random);
    }
};

double largest_difference(const VectorXd& a, const VectorXd& b) {
    return (a - b).cwiseAbs().maxCoeff();
}

} // namespace

TEST_CASE("back-projection is W^T y") {
    const Fixture f;
    const VectorXd y = f.measure();
    CHECK(largest_difference(f.reconstructor.back_projection(y),
                             (f.W.transpose() * y).cwiseMax(0.0)) < 1e-12);
}

TEST_CASE("tikhonov matches the textbook formula") {
    const Fixture f;
    const double lambda = GENERATE(0.01, 0.1, 1.0, 10.0);
    const VectorXd y = f.measure();
    // (W^T W + lambda I) x = W^T y, voxels x voxels
    MatrixXd normal = f.W.transpose() * f.W;
    normal.diagonal().array() += lambda;
    const VectorXd textbook = normal.ldlt().solve(f.W.transpose() * y).cwiseMax(0.0);
    CHECK(largest_difference(f.reconstructor.tikhonov(y, lambda), textbook) < 1e-10);
}

TEST_CASE("smooth matches its textbook formula") {
    const Fixture f;
    const double lambda = GENERATE(0.1, 1.0);
    const VectorXd y = f.measure();
    // build the full prior: C[a][b] = exp(-distance / 0.3m)
    const int n = f.forward.num_voxels();
    MatrixXd C(n, n);
    for (int a = 0; a < n; ++a) {
        for (int b = 0; b < n; ++b) {
            int i, j, k, p, q, r;
            f.grid.to_3d_index(static_cast<size_t>(a), i, j, k);
            f.grid.to_3d_index(static_cast<size_t>(b), p, q, r);
            C(a, b) = std::exp(-0.25 * std::sqrt((i - p) * (i - p) + (j - q) * (j - q)
                                                 + (k - r) * (k - r)) / 0.3);
        }
    }
    // the minimiser of ||Wx - y||^2 + lambda x^T C^-1 x
    const MatrixXd normal = f.W.transpose() * f.W + lambda * C.ldlt().solve(MatrixXd::Identity(n, n));
    const VectorXd textbook = normal.ldlt().solve(f.W.transpose() * y).cwiseMax(0.0);
    CHECK(largest_difference(f.reconstructor.smooth(y, lambda), textbook) < 1e-9);
}

TEST_CASE("least squares is the pseudoinverse solution") {
    // cube8 with coarse voxels has links that duplicate each other, so W W^T
    // is singular and a plain inverse would blow up
    const auto layout = GENERATE(as<std::string>{}, "cube8", "ring16", "ring24");
    const auto network = NodeNetwork::create_named(layout, 2.0, 2.0, 2.0);
    const VoxelGrid grid(2.0, 2.0, 2.0, 0.5);
    const ForwardModel forward(grid, network);
    const Reconstructor reconstructor(forward, grid);
    Random random(2);
    const VectorXd y = simulate_measurements(Scene::create_two_people(), network, 0.5, random);

    const VectorXd reference = MatrixXd(forward.weights()).completeOrthogonalDecomposition()
                                   .solve(y).cwiseMax(0.0);
    CHECK(largest_difference(reconstructor.least_squares(y), reference) < 1e-8);
}

TEST_CASE("tikhonov approaches least squares as lambda goes to zero") {
    const Fixture f;
    const VectorXd y = f.measure();
    const VectorXd limit = f.reconstructor.least_squares(y);
    CHECK(largest_difference(f.reconstructor.tikhonov(y, 1e-7), limit) < 1e-3);
}

TEST_CASE("more regularisation makes a fainter image") {
    const Fixture f;
    const VectorXd y = f.measure();
    double previous = 1e9;
    for (double lambda : {0.01, 0.1, 1.0, 10.0, 100.0, 1e6}) {
        const double size = f.reconstructor.tikhonov(y, lambda).norm();
        CHECK(size < previous);
        previous = size;
    }
    CHECK(previous < 1e-3);
}

TEST_CASE("the automatic lambda minimises the cross-validation score") {
    const Fixture f;
    const double noise = GENERATE(0.1, 0.5, 2.0);
    const VectorXd y = f.measure(noise);
    const auto m = static_cast<double>(y.size());
    // the definition, using the full "hat" matrix H that maps y to its fit
    const auto score = [&](double lambda) {
        const MatrixXd gram = f.W * f.W.transpose();
        MatrixXd regularised = gram;
        regularised.diagonal().array() += lambda;
        const MatrixXd H = gram * regularised.inverse();
        const MatrixXd rest = MatrixXd::Identity(H.rows(), H.cols()) - H;
        return ((rest * y).squaredNorm() / m) / std::pow(rest.trace() / m, 2);
    };
    const double chosen = f.reconstructor.choose_lambda(Method::tikhonov, y);
    for (double factor : {0.2, 0.5, 0.75, 1.3, 2.0, 5.0}) {
        CHECK(score(chosen) <= score(chosen * factor) * (1.0 + 1e-3));
    }
    CHECK(f.reconstructor.tikhonov(y).isApprox(f.reconstructor.tikhonov(y, chosen)));
}

TEST_CASE("noisier data gets more regularisation") {
    const Fixture f;
    CHECK(f.reconstructor.choose_lambda(Method::smooth, f.measure(0.1))
          < f.reconstructor.choose_lambda(Method::smooth, f.measure(3.0)));
}

TEST_CASE("every method handles silence and never returns negatives") {
    const Fixture f;
    for (Method method : all_methods()) {
        INFO(to_string(method));
        CHECK(f.reconstructor.reconstruct(method, VectorXd::Zero(f.W.rows())).isZero());
        const VectorXd image = f.reconstructor.reconstruct(method, f.measure(3.0));
        CHECK(image.size() == f.W.cols());
        CHECK(image.allFinite());
        CHECK(image.minCoeff() >= 0.0);
    }
}

TEST_CASE("a reconstructor outlives what it was built from") {
    // it used to keep references to both of these
    const auto network = NodeNetwork::create_named("cube8", 2.0, 2.0, 2.0);
    const auto make = [&] {
        const VoxelGrid grid(2.0, 2.0, 2.0, 0.5);
        return Reconstructor(ForwardModel(grid, network), grid);
    };
    const Reconstructor reconstructor = make();
    const VectorXd image = reconstructor.smooth(VectorXd::Ones(28));
    CHECK(reconstructor.to_grid(image).get_total() == 64);
    CHECK_THAT(reconstructor.to_grid(image).get_flat(10), WithinAbs(image(10), 0.0));
}

TEST_CASE("average strength is the average diagonal entry") {
    const Fixture f;
    CHECK_THAT(f.reconstructor.average_strength(Method::tikhonov),
               WithinAbs((f.W * f.W.transpose()).diagonal().mean(), 1e-10));

    const int voxels = static_cast<int>(f.grid.get_total());
    MatrixXd C(voxels, voxels);
    for (int a = 0; a < voxels; ++a) {
        for (int b = 0; b < voxels; ++b) {
            double ax, ay, az, bx, by, bz;
            int i, j, k;
            f.grid.to_3d_index(static_cast<size_t>(a), i, j, k);
            f.grid.get_voxel_centre(i, j, k, ax, ay, az);
            f.grid.to_3d_index(static_cast<size_t>(b), i, j, k);
            f.grid.get_voxel_centre(i, j, k, bx, by, bz);
            C(a, b) = std::exp(-std::hypot(ax - bx, ay - by, az - bz) / Reconstructor::DEFAULT_CORRELATION);
        }
    }
    CHECK_THAT(f.reconstructor.average_strength(Method::smooth),
               WithinAbs((f.W * C * f.W.transpose()).diagonal().mean(), 1e-10));
    CHECK_THROWS_AS(f.reconstructor.average_strength(Method::least_squares), std::invalid_argument);
}

TEST_CASE("method names go both ways") {
    for (Method method : all_methods()) CHECK(method_from_string(to_string(method)) == method);
    CHECK_THROWS_AS(method_from_string("magic"), std::invalid_argument);
}

TEST_CASE("bad solver inputs are refused") {
    const Fixture f;
    const VectorXd y = f.measure();
    VectorXd broken = y;
    broken(3) = std::nan("");
    CHECK_THROWS_AS(f.reconstructor.tikhonov(VectorXd::Zero(5)), std::invalid_argument);
    CHECK_THROWS_AS(f.reconstructor.tikhonov(broken), std::invalid_argument);
    CHECK_THROWS_AS(f.reconstructor.tikhonov(y, 0.0), std::invalid_argument);
    CHECK_THROWS_AS(f.reconstructor.tikhonov(y, -3.0), std::invalid_argument);
    CHECK_THROWS_AS(f.reconstructor.choose_lambda(Method::back_projection, y), std::invalid_argument);
    CHECK_THROWS_AS(f.reconstructor.to_grid(VectorXd::Zero(5)), std::invalid_argument);
    CHECK_THROWS_AS(Reconstructor(f.forward, VoxelGrid(1, 1, 1, 0.5)), std::invalid_argument);
    CHECK_THROWS_AS(Reconstructor(f.forward, f.grid, 0.0), std::invalid_argument);
}
