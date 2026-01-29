
#pragma once

#include "skeleton.h"
#include <Eigen/Dense>
#include <vector>

class IKSolver {
public:
    struct Config {
        float damping = 0.1f;           // DLS damping factor (λ)
        float max_angle_step = 0.2f;    // Max radians per joint per iteration
        float tolerance = 0.01f;        // Convergence threshold (meters)
        int max_iterations = 10;        // Max iterations per frame
    };

    // Solve one IK step: move end_joint toward target_pos.
    // Returns true if converged (error < tolerance).
    // Modifies skeleton joint rotations directly.
    static bool solveStep(
        Skeleton& skeleton,
        unsigned int end_joint,
        const Eigen::Vector3f& target_pos,
        const Config& config = Config()
    );

    // Compute analytical Jacobian: J[3 x N] where N = num params (3 * chain_length for Euler angles)
    // Each column is ∂p/∂θ_i = axis_i × (p_end - joint_i_pos)
    static Eigen::MatrixXf computeJacobian(
        const Skeleton& skeleton,
        unsigned int end_joint,
        const Eigen::Vector3f& end_pos
    );

    // Get joint chain from root to end_joint (inclusive)
    static std::vector<unsigned int> getChain(const Skeleton& skeleton, unsigned int end_joint);

private:
    // Apply angle deltas with clamping and joint limits
    static void applyAngleDeltas(
        Skeleton& skeleton,
        const std::vector<unsigned int>& chain,
        const Eigen::VectorXf& delta_angles,
        float max_step
    );
};
