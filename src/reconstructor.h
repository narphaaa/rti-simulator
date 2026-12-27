// ============================================================================
// reconstructor.h - Reconstruction Engine (Inverse Problem Solver)
// ============================================================================
// the forward model says "given obstacles, what do the sensors read?". this
// goes the other way: given the readings y, recover the attenuation image x.
//
// the difficulty is counting. 24 nodes give 276 readings, and a 2m room at
// 0.1m has 8000 voxels. infinitely many images fit the data exactly, so each
// method is really a different rule for choosing between them:
//
//   back-projection   smear every reading back along its link.  x = W^T y
//   least squares     the smallest image that fits the data exactly
//   tikhonov          the smallest image that fits it roughly, so that noise
//                     isn't chased
//   smooth            the same trade-off, plus the knowledge that people are
//                     bigger than voxels, so neighbours should be similar
//
// ---- why this is fast ----
//
// the textbook formula  x = (W^T W + lambda I)^-1 W^T y  means solving a
// voxels x voxels system: at 27,000 voxels that matrix alone is 5.8GB. but
//
//   (W^T W + lambda I)^-1 W^T  =  W^T (W W^T + lambda I)^-1
//
// (multiply out both sides to check). the matrix on the right is links x
// links, the size of the *data*, and it doesn't grow with resolution at all.
//
// it's also diagonalised once, W W^T = U S U^T, after which any lambda costs
// just a division per link. that makes it cheap to try dozens of values and
// pick the best automatically.
// ============================================================================

#ifndef RECONSTRUCTOR_H
#define RECONSTRUCTOR_H

#include "forward_model.h"
#include "voxel_grid.h"

#include <Eigen/Dense>

#include <string>
#include <vector>

enum class Method { back_projection, least_squares, tikhonov, smooth };

const std::vector<Method>& all_methods();
std::string to_string(Method method);
Method method_from_string(const std::string& name);  // throws std::invalid_argument

class Reconstructor {
public:
    // pass this as lambda to have it chosen from the data
    static constexpr double AUTO = -1.0;

    // how far apart two voxels can be and still be expected to match, in
    // metres. about the width of a person.
    static constexpr double DEFAULT_CORRELATION = 0.3;

    // does all the work that depends only on geometry
    Reconstructor(const ForwardModel& forward, const VoxelGrid& grid,
                  double correlation_length = DEFAULT_CORRELATION);

    // attenuation can't be negative, so every method clamps its result at zero.
    // lambda is only used by tikhonov and smooth.
    Eigen::VectorXd reconstruct(Method method, const Eigen::VectorXd& measurements,
                                double lambda = AUTO) const;

    Eigen::VectorXd back_projection(const Eigen::VectorXd& measurements) const;
    Eigen::VectorXd least_squares(const Eigen::VectorXd& measurements) const;
    Eigen::VectorXd tikhonov(const Eigen::VectorXd& measurements, double lambda = AUTO) const;
    Eigen::VectorXd smooth(const Eigen::VectorXd& measurements, double lambda = AUTO) const;

    // the lambda that AUTO picks for tikhonov or smooth
    double choose_lambda(Method method, const Eigen::VectorXd& measurements) const;

    // how strongly the average link responds to the prior. as lambda, it gives
    // the readings and the prior an equal say.
    double average_strength(Method method) const;

    // copy a reconstruction into a grid, for display and scoring
    VoxelGrid to_grid(const Eigen::VectorXd& image) const;

private:
    // the links x links matrix W C W^T, diagonalised. C is the prior: the
    // identity for tikhonov, "nearby voxels are alike" for smooth.
    struct Spectrum {
        Eigen::MatrixXd vectors;
        Eigen::VectorXd values;
    };
    static Spectrum diagonalise(const Eigen::MatrixXd& matrix);
    static double pick_lambda(const Spectrum& s, const Eigen::VectorXd& y);
    static Eigen::VectorXd solve(const Spectrum& s, const Eigen::VectorXd& y, double lambda);
    void check(const Eigen::VectorXd& measurements) const;

    WeightMatrix W_;
    VoxelGrid empty_grid_;         // remembers the room's shape
    Spectrum plain_;
    Spectrum smooth_;
    Eigen::MatrixXd smoothed_Wt_;  // C W^T: each link's row of W, blurred
};

#endif // RECONSTRUCTOR_H
