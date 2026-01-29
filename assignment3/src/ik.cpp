#include "ik.h"
#include <iostream>

using Eigen::Vector3f;
using Eigen::Matrix3f;
using Eigen::MatrixXf;
using Eigen::VectorXf;

std::vector<unsigned int> IKSolver::getChain(const Skeleton& skeleton, unsigned int end_joint) {
    // Build the joint chain from end_joint back to root (excluding root to keep it fixed)
    std::vector<unsigned int> chain;
    int current = end_joint;
    while (current >= 0) {
        chain.push_back(current);
        current = skeleton.getJointParent(current);
    }
    std::reverse(chain.begin(), chain.end());
    
    // Remove root joint (index 0) to keep it fixed
    if (!chain.empty() && chain[0] == 0) {
        chain.erase(chain.begin());
    }
    
    return chain;
}

MatrixXf IKSolver::computeJacobian(
    const Skeleton& skeleton,
    unsigned int end_joint,
    const Vector3f& end_pos
) {
    // Compute 3 x (3*chain_size) Jacobian matrix
    // Each column is the derivative of end-effector position w.r.t. a joint angle
    // Using the formula: d(p)/d(theta) = axis x r, where r = end_pos - joint_pos
    auto chain = getChain(skeleton, end_joint);
    int num_params = chain.size() * 3;
    MatrixXf J(3, num_params);
    
    std::vector<Eigen::Matrix4f> transforms;
    skeleton.getToWorldTransforms(transforms);
    
    for (size_t i = 0; i < chain.size(); ++i) {
        unsigned int joint_id = chain[i];
        Vector3f joint_pos = transforms[joint_id].block<3,1>(0, 3);
        Matrix3f R_world = transforms[joint_id].block<3,3>(0, 0);
        
        // Get rotation axes in world space
        Vector3f axis_x = R_world * Vector3f(1, 0, 0);
        Vector3f axis_y = R_world * Vector3f(0, 1, 0);
        Vector3f axis_z = R_world * Vector3f(0, 0, 1);
        
        Vector3f r = end_pos - joint_pos;
        
        // Jacobian columns: axis x r for each axis
        J.col(i * 3 + 0) = axis_x.cross(r);
        J.col(i * 3 + 1) = axis_y.cross(r);
        J.col(i * 3 + 2) = axis_z.cross(r);
    }
    
    return J;
}

void IKSolver::applyAngleDeltas(
    Skeleton& skeleton,
    const std::vector<unsigned int>& chain,
    const VectorXf& delta_angles,
    float max_step
) {
    // Apply angle increments to all joints in the chain
    // Clamp the magnitude of each delta to max_step for stability
    for (size_t i = 0; i < chain.size(); ++i) {
        unsigned int joint_id = chain[i];
        Vector3f current_rot = skeleton.getJointRotation(joint_id);
        
        Vector3f delta(
            delta_angles[i * 3 + 0],
            delta_angles[i * 3 + 1],
            delta_angles[i * 3 + 2]
        );
        
        float mag = delta.norm();
        if (mag > max_step) {
            delta *= (max_step / mag);
        }
        
        skeleton.setJointRotation(joint_id, current_rot + delta);
    }
}

bool IKSolver::solveStep(
    Skeleton& skeleton,
    unsigned int end_joint,
    const Vector3f& target_pos,
    const Config& config
) {
    // Solve one iteration of IK using Damped Least Squares
    // Returns true if converged (error < tolerance)
    auto chain = getChain(skeleton, end_joint);
    if (chain.empty()) return false;
    
    for (int iter = 0; iter < config.max_iterations; ++iter) {
        skeleton.updateToWorldTransforms();
        
        std::vector<Eigen::Matrix4f> transforms;
        skeleton.getToWorldTransforms(transforms);
        Vector3f current_pos = transforms[end_joint].block<3,1>(0, 3);
        
        Vector3f error = target_pos - current_pos;
        float error_mag = error.norm();
        
        if (error_mag < config.tolerance) {
            return true;
        }
        
        // Compute Jacobian and solve: Δθ = J^T (JJ^T + λ²I)^{-1} Δp
        MatrixXf J = computeJacobian(skeleton, end_joint, current_pos);
        MatrixXf JJt = J * J.transpose();
        MatrixXf A = JJt + config.damping * config.damping * Eigen::Matrix3f::Identity();
        
        Vector3f alpha = A.ldlt().solve(error);
        VectorXf delta_angles = J.transpose() * alpha;
        
        applyAngleDeltas(skeleton, chain, delta_angles, config.max_angle_step);
    }
    
    return false;
}
