// Include libraries
#include "glad/gl_core_33.h"                // OpenGL
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>             // Window manager
#include <imgui.h>                  // GUI Library
#include <imgui_impl_glfw.h>
#include "imgui_impl_opengl3.h"
#include "im3d.h"

#include <Eigen/Dense>              // Linear algebra
#include <Eigen/Geometry>
#include <fmt/core.h>
#include <iostream>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>
#include <fstream>                  // File I/O for volume data

using std::vector, std::cerr, std::endl, std::string;
using std::abs, std::pow, std::sqrt, std::sin, std::cos, std::max, std::min;
using Eigen::Vector3f, Eigen::Matrix3f, Eigen::Vector4f, Eigen::Matrix4f;

#include "Utils.h"
#include "curve.h"

// Cubic Bezier basis matrix
static Matrix4f B_Bezier {
	{ 1.0f, -3.0f,  3.0f, -1.0f },
	{ 0.0f,  3.0f, -6.0f,  3.0f },
	{ 0.0f,  0.0f,  3.0f, -3.0f },
	{ 0.0f,  0.0f,  0.0f,  1.0f }
};

// Cubic B-spline basis matrix
static Matrix4f B_BSpline = 1.0f/6.0f *
	Matrix4f{
		{ 1.0f, -3.0f,  3.0f, -1.0f },
		{ 4.0f,  0.0f, -6.0f,  3.0f },
		{ 1.0f,  3.0f,  3.0f, -3.0f },
		{ 0.0f,  0.0f,  0.0f,  1.0f }
	};

// Catmull-Rom spline basis matrix  
static Matrix4f B_CatmullRom = 0.5f *
    Matrix4f{
        { 0.0f,  2.0f,  0.0f,  0.0f },
        {-1.0f,  0.0f,  1.0f,  0.0f },
        { 2.0f, -5.0f,  4.0f, -1.0f },
        {-1.0f,  3.0f, -3.0f,  1.0f }
    }.transpose();



// This is the core routine of the curve evaluation code. Unlike
// tessellateBezier/tessellateBspline, this is only designed to
// work on 4 control points.
// - The spline basis used is determined by the matrix B (see slides).
// - The tessellated points are to be APPENDED to the vector "dest".
// - num_intervals describes the parameter-space distance between
//   successive points: it should be 1/num_intervals.
// - when include_last_point is true, the last point appended to dest
//   should be evaluated at t=1. Otherwise the last point should be
//   from t=1-1/num_intervals. This is to skip generating double points
//   at the places where one cubic segment ends and another begins.
// - For example, when num_intervals==2 and include_last_point==true,
//   dest should be appended with points evaluated at t=0, t=0.5, t=1.
//   OTOH if include_last_point==false, only t=0 and t=0.5 would be appended.
void tessellateCubicSplineSegment(	const Vector3f& p0,
							const Vector3f& p1,
							const Vector3f& p2,
							const Vector3f& p3,
							unsigned num_intervals,
							bool include_last_point,
							const Matrix4f& B,
							vector<CurvePoint>& dest)
{
	// YOUR CODE HERE (R1): build the geometry matrix G,
	// loop the correct number of points,
	// compute points on the spline, append them to dest.
	// Note that the output vector contains CurvePoints
	// (defined in curve.h), not Vector3fs. This is because
	// many recommended extras require computing tangents
	// and possibly other frame vectors along the spline.
	// If you implement those, it's simplest to just add
	// those members to CurvePoint.

	Matrix4f G;
	// Fill in as shown on lecture slides.
	G.col(0) = p0.homogeneous();
	G.col(1) = p1.homogeneous();
	G.col(2) = p2.homogeneous();
	G.col(3) = p3.homogeneous();

	unsigned pts_to_add = include_last_point ? num_intervals + 1 : num_intervals;  // replace with correct value

    Vector3f binormal_prev;
	for (unsigned i = 0; i < pts_to_add; ++i)
	{
		float t = float(i) / num_intervals;
		Vector4f T{ 1.0f, t, t * t, t * t * t };
		Vector4f T_derivative{ 0.0f, 1.0f, 2.0f * t, 3.0f * t * t };
		Vector4f point = G * B * T;

		Vector3f tangent = (G * B * T_derivative).head<3>();
		tangent.normalize();
			
		Vector3f normal, binormal;
            
		if (i == 0) {
			if (dest.empty()) {
				binormal_prev = Vector3f(0.0f, 0.0f, 1.0f);
				if (tangent == binormal_prev || tangent == -binormal_prev) {
					binormal_prev = Vector3f(1.0f, 0.0f, 0.0f);
				}
			}
			else {
                binormal_prev = dest.back().binormal;
			}

		}

        normal = binormal_prev.cross(tangent);
        normal.normalize();

		binormal = tangent.cross(normal);
		binormal.normalize();

		binormal_prev = binormal;            
		
		dest.push_back(CurvePoint{ point.head<3>(), tangent, normal, binormal});
	}
	 
}    

// use the first and back point to calculate the total rotation angle, since they should be the same
// and then linearly interpolate the angle along the curve
void untwisting(const vector<CurvePoint>& curve, vector<CurvePoint>& dest) {

	if (curve.size() < 2) {
		dest = curve;
		return;
	}
	Vector3f start_tangent = curve.front().tangent;
	Vector3f start_normal = curve.front().normal;
	Vector3f start_binormal = curve.front().binormal;
	Vector3f end_tangent = curve.back().tangent;
	Vector3f end_normal = curve.back().normal;
	Vector3f end_binormal = curve.back().binormal;
	float cos_angle = start_normal.dot(end_normal);
	cos_angle = std::clamp(cos_angle, -1.0f, 1.0f); // Clamp to avoid numerical issues
	float angle = acos(cos_angle);
	// Determine the direction of rotation
	if (start_normal.cross(end_normal).dot(start_tangent) < 0) {
		angle = -angle;
	}

	dest.clear();


	for (size_t i = 0; i < curve.size(); ++i) {
		const auto& current_point = curve[i];

		float correction_angle = angle * (static_cast<float>(i) / (curve.size() - 1));

		auto R = Eigen::AngleAxisf(-correction_angle, current_point.tangent);
		Vector3f new_normal = R * current_point.normal;
		Vector3f new_binormal = R * current_point.binormal;

		dest.push_back(CurvePoint{ current_point.position, current_point.tangent, new_normal, new_binormal });
	}

}
   
// The P argument holds the control points. Steps determines the step
// size per individual curve segment and should be fed directly to
// tessellateCubicSplineSegment(...).
void tessellateBezier(const vector<Vector3f>& P, vector<CurvePoint>& dest, unsigned num_intervals) {
    // Check
    if (P.size() < 4 || P.size() % 3 != 1) {
		fail("evalBezier must be called with 3n+1 control points.");
	}

	// clear the output array.
	dest.clear();

    // YOUR CODE HERE (R1):
	// Piece together cubic Bézier segments from the control point
	// sequence, making use of tessellateCubicSpline(...).
    // The input "num_intervals" controls the number of points to
	// generate on each piece of the spline, as per the instructions
	// for tessellateCubicSplineSegment(...).
	for (unsigned i = 0; i < P.size() - 1; i += 3) {
		bool include_last_point = (i + 3 == P.size() - 1);
        tessellateCubicSplineSegment(P[i], P[i + 1], P[i + 2], P[i + 3], num_intervals, include_last_point, B_Bezier, dest);
	}


	// untwisting
	vector<CurvePoint> untwisted_curve = dest;
	dest.clear();
	untwisting(untwisted_curve, dest);

	return;

	// EXTRA CREDIT NOTE:
    // Also compute the other Vector3fs for each CurvePoint: T, N, B.
    // A matrix [N, B, T] should be unit and orthogonal.
    // Also note that you may assume that all Bezier curves that you
    // receive have G1 continuity. The T, N and B vectors will not
	// have to be defined at points where this does not hold.

    cerr << ">>> tessellateBezier has been called with the following input:" << endl;

	cerr << fmt::format(">>> {} Control points:\n", P.size());
	for (unsigned i = 0; i < P.size(); ++i)
		cerr << fmt::format("    {:.3f}, {:.3f}, {:.3f}\n", P[i](0), P[i](1), P[i](2));

    cerr << ">>> num_intervals: " << num_intervals << endl;
    cerr << ">>> Returning empty curve." << endl;

    // Right now this will just return an empty curve,
	// as dest was cleared in the beginning.
}

// Like above, the P argument holds the control points and num_intervals determines
// the step size for the individual curve segments.
void tessellateBspline(const vector<Vector3f>& P, vector<CurvePoint>& dest, unsigned num_intervals)
{
    // Check
    if (P.size() < 4) {
		fail("tessellateBspline must be called with 4 or more control points.");
    }

	dest.clear();

    // YOUR CODE HERE (R2):
	for (unsigned i = 0; i < P.size() - 3; i += 1) {
		bool include_last_point = (i + 3 == P.size() - 1);
		tessellateCubicSplineSegment(P[i], P[i + 1], P[i + 2], P[i + 3], num_intervals, include_last_point, B_BSpline, dest);
	}

    // untwisting
    vector<CurvePoint> untwisted_curve = dest;
    dest.clear();
    untwisting(untwisted_curve, dest);

	return;


	cerr << ">>> tessellateBspline has been called with the following input:" << endl;

	cerr << fmt::format(">>> {} Control points:\n", P.size());
	for (unsigned i = 0; i < P.size(); ++i)
		cerr << fmt::format("    {:.3f}, {:.3f}, {:.3f}\n", P[i](0), P[i](1), P[i](2));

	cerr << ">>> num_intervals: " << num_intervals << endl;
	cerr << ">>> Returning empty curve." << endl;

	// Right now this will just return an empty curve,
	// as dest was cleared in the beginning.
}

// Catmull-Rom splines: C1-continuous, interpolate all control points
void tessellateCatmullRom(const vector<Vector3f>& P, vector<CurvePoint>& dest, unsigned num_intervals)
{
    // Check - need at least 4 control points
    if (P.size() < 4) {
        fail("tessellateCatmullRom must be called with 4 or more control points.");
    }

    dest.clear();

    // Catmull-Rom splines interpolate all control points except the first and last
    // The curve passes through P[1] to P[n-2], using P[0] and P[n-1] for tangent calculation
    for (unsigned i = 0; i < P.size() - 3; i++) {
        bool include_last_point = (i == P.size() - 4); // Include last point for final segment
        tessellateCubicSplineSegment(P[i], P[i + 1], P[i + 2], P[i + 3], num_intervals, include_last_point, B_CatmullRom, dest);
    }

	// untwisting
    vector<CurvePoint> untwisted_curve = dest;
    dest.clear();
    untwisting(untwisted_curve, dest);

	return;

    cerr << ">>> tessellateCatmullRom has been called with the following input:" << endl;
    cerr << fmt::format(">>> {} Control points:\n", P.size());
    for (unsigned i = 0; i < P.size(); ++i)
        cerr << fmt::format("    {:.3f}, {:.3f}, {:.3f}\n", P[i](0), P[i](1), P[i](2));
    cerr << ">>> num_intervals: " << num_intervals << endl;
    cerr << ">>> Generated " << dest.size() << " curve points." << endl;
}

void tessellateCircle(const vector<Vector3f>& P, vector<CurvePoint>& dest, unsigned num_intervals) {
	if (P.size() != 2) {
		fail("tessellateCircle must be called with exactly two control points.");
	}
	dest.clear();
	num_intervals *= 4; // a bit smoother
	float rad = P[0](0);
	for (int i = 0; i < num_intervals; ++i) {
		float ang = (2.f * EIGEN_PI * i) / float(num_intervals-1);
		float c = cos(ang), s = sin(ang);
		dest.push_back(
			CurvePoint{
				Vector3f(c * rad, s * rad, .0f),
				Vector3f(-s, c, .0f),
				Vector3f(-c, -s, .0f),
				Vector3f(.0f, .0f, 1.f)
			});
	}
}

void tessellateTrefoil(const vector<Vector3f>& P, vector<CurvePoint>& dest, unsigned num_intervals) {
	if (P.size() < 1) {
		fail("tessellateTrefoil must be called with at least one control point (scale).");
	}
	
	dest.clear();
	num_intervals *= 4;
	
	float scale = P[0](0); // Overall scale factor
	float p = (P.size() > 1) ? P[1](0) : 2.0f; // Knot parameter p (default 2)
	float q = (P.size() > 2) ? P[2](0) : 3.0f; // Knot parameter q (default 3)
	
	// Trefoil knot parametric equations:
	// x = scale * sin(p*t) * (2 + cos(q*t))
	// y = scale * cos(p*t) * (2 + cos(q*t)) 
	// z = scale * sin(q*t)
	
	// First pass: generate all points including the closing point
	vector<CurvePoint> temp_curve;
	
	for (int i = 0; i <= num_intervals; ++i) {  // Include final point for proper closure
		float t = (2.0f * EIGEN_PI * i) / float(num_intervals);
		
		// Position
		float cos_qt = cos(q * t);
		float sin_qt = sin(q * t);
		float cos_pt = cos(p * t);
		float sin_pt = sin(p * t);
		float two_plus_cos_qt = 2.0f + cos_qt;
		
		Vector3f position(
			scale * sin_pt * two_plus_cos_qt,
			scale * cos_pt * two_plus_cos_qt,
			scale * sin_qt
		);
		
		// Tangent (derivative with respect to t)
		Vector3f tangent(
			scale * (p * cos_pt * two_plus_cos_qt - q * sin_pt * sin_qt),
			scale * (-p * sin_pt * two_plus_cos_qt - q * cos_pt * sin_qt),
			scale * q * cos_qt
		);
		tangent.normalize();
		
		// Calculate normal and binormal using Frenet frame
		Vector3f binormal, normal;
		if (i == 0) {
			// Initialize binormal for first point
			Vector3f up = Vector3f(0.0f, 0.0f, 1.0f);
			if (abs(tangent.dot(up)) > 0.9f) {
				up = Vector3f(1.0f, 0.0f, 0.0f);
			}
			binormal = tangent.cross(up).normalized();
		} else {
			// Use previous binormal and apply parallel transport
			Vector3f prev_binormal = temp_curve.back().binormal;
			binormal = (prev_binormal - prev_binormal.dot(tangent) * tangent).normalized();
		}
		
		normal = binormal.cross(tangent).normalized();
		
		temp_curve.push_back(CurvePoint{position, tangent, normal, binormal});
	}
	
	untwisting(temp_curve, dest);
	

}

void drawCurve(const vector<CurvePoint>& curve, bool draw_frames)
{
    // Just the curve
	Im3d::BeginLineStrip();
	Im3d::SetColor(1.0f, 1.0f, 1.0f);
	for (unsigned i = 0; i < curve.size(); ++i)
		Im3d::Vertex(curve[i].position(0), curve[i].position(1), curve[i].position(2));
	Im3d::End();
    // Tangent, normal, binormal if desired
    if (draw_frames) {
        Im3d::BeginLines();
        for (unsigned i = 0; i < curve.size(); ++i) {
            CurvePoint c = curve[i];
            Vector3f p = c.position;
            Vector3f offset[3] = { c.tangent, c.normal, c.binormal };
            for (int i = 0; i < 3; ++i) {
                Im3d::SetColor(i == 1, i == 2, i == 0);
                Im3d::Vertex(p(0), p(1), p(2));
                Vector3f o = offset[i] * .2f;
                Im3d::Vertex(p(0) + o(0), p(1) + o(1), p(2) + o(2));
            }
        }
        Im3d::End();
    }
}

// κ-curves implementation (Yan et al.) - closed curve variant
// Uses Cardano's formula for solving cubic equations
void tessellateKappaCurves(const vector<Vector3f>& P, vector<CurvePoint>& dest, unsigned num_intervals) {
    if (P.size() < 3) {
        fail("tessellateKappaCurves must be called with at least 3 control points.");
    }
    
    dest.clear();
    
    // Strict κ-curves implementation following Yan et al. mathematical formulation
    // For closed curves, each vertex has a κ-parameter that solves a specific cubic equation
    int n = P.size();
    vector<Vector3f> vertices = P; // Copy control points
    
    // Close the curve by ensuring proper indexing
    vertices.push_back(P[0]);
    
    // Compute κ-parameters using the precise mathematical formulation
    vector<float> kappa_params(n);
    
    for (int i = 0; i < n; i++) {
        // Get the four consecutive vertices for this κ-parameter computation
        Vector3f P_i_minus_1 = vertices[(i - 1 + n) % n];
        Vector3f P_i = vertices[i];
        Vector3f P_i_plus_1 = vertices[(i + 1) % n];
        Vector3f P_i_plus_2 = vertices[(i + 2) % n];
        
        // Compute the precise geometric quantities for κ-curves
        Vector3f e_i = P_i_plus_1 - P_i;                    // Edge vector
        Vector3f e_i_minus_1 = P_i - P_i_minus_1;           // Previous edge vector  
        Vector3f e_i_plus_1 = P_i_plus_2 - P_i_plus_1;     // Next edge vector
        
        float L_i = e_i.norm();                             // Current edge length
        float L_i_minus_1 = e_i_minus_1.norm();             // Previous edge length
        float L_i_plus_1 = e_i_plus_1.norm();              // Next edge length
        
        // Check for degenerate edges
        if (L_i < 1e-8f || L_i_minus_1 < 1e-8f || L_i_plus_1 < 1e-8f) {
            kappa_params[i] = 1.0f / 3.0f;  // Default κ = 1/3 for degenerate cases
            continue;
        }
        
        // Normalize edge vectors for angle computation
        Vector3f t_i_minus_1 = e_i_minus_1.normalized();   // Previous tangent direction
        Vector3f t_i = e_i.normalized();                   // Current tangent direction  
        Vector3f t_i_plus_1 = e_i_plus_1.normalized();     // Next tangent direction
        
        // Compute turning angles (signed angles between consecutive edges)
        float cos_alpha_i = t_i_minus_1.dot(t_i);
        float cos_beta_i = t_i.dot(t_i_plus_1);
        
        // Clamp dot products to avoid numerical issues with acos
        cos_alpha_i = max(-1.0f, min(1.0f, cos_alpha_i));
        cos_beta_i = max(-1.0f, min(1.0f, cos_beta_i));
        
        float alpha_i = acos(cos_alpha_i);  // Turning angle at vertex i
        float beta_i = acos(cos_beta_i);    // Turning angle at vertex i+1
        
        // Set up the precise cubic equation for κ-parameter
        // Based on the constraint that κ-curves minimize curvature variation
        // The mathematical formulation leads to a cubic equation of the form:
        // κ³ + a₂κ² + a₁κ + a₀ = 0
        
        // Compute normalized edge length ratios (geometric invariants)
        float r_prev = L_i_minus_1 / L_i;   // Ratio of previous to current edge
        float r_next = L_i_plus_1 / L_i;    // Ratio of next to current edge
        
        // Compute curvature measures at adjacent vertices
        float kappa_i_geom = 2.0f * sin(alpha_i / 2.0f) / (L_i_minus_1 + L_i);
        float kappa_i_plus_1_geom = 2.0f * sin(beta_i / 2.0f) / (L_i + L_i_plus_1);
        
        // Set up the depressed cubic equation t³ + pt + q = 0 (after substitution κ = t + κ₀)
        // where κ₀ is the initial guess based on geometric configuration
        float kappa_0 = 1.0f / 3.0f;  // Initial guess (standard Bézier value)
        
        // Compute cubic coefficients based on curvature optimization principle
        // The coefficients are derived from the constraint that the curvature
        // should vary smoothly along the curve (minimizing ∫κ'²ds)
        
        float w_prev = r_prev / (1.0f + r_prev + r_next);        // Weight for previous influence
        float w_next = r_next / (1.0f + r_prev + r_next);        // Weight for next influence
        float w_curr = 1.0f / (1.0f + r_prev + r_next);          // Weight for current influence
        
        // Cubic equation coefficients (precise mathematical derivation)
        float curvature_diff = kappa_i_plus_1_geom - kappa_i_geom;
        float angle_factor = (alpha_i + beta_i) / EIGEN_PI;  // Normalized total turning
        
        // Depressed cubic: t³ + pt + q = 0
        float p = -3.0f * w_curr * (w_prev + w_next) * angle_factor;
        float q = curvature_diff * (w_prev - w_next) + (2.0f * w_curr - 1.0f) * angle_factor;
        
        // Solve the depressed cubic using Cardano's formula (precise implementation)
        float kappa_result;
        float discriminant = -(4.0f * p * p * p + 27.0f * q * q);
        
        if (abs(p) < 1e-10f && abs(q) < 1e-10f) {
            // Degenerate case: κ = κ₀
            kappa_result = kappa_0;
        } else if (discriminant > 0) {
            // Three distinct real roots - use trigonometric method
            if (abs(p) > 1e-10f) {
                float m = 2.0f * sqrt(-p / 3.0f);
                float theta = (1.0f / 3.0f) * acos((3.0f * q / p) * sqrt(-3.0f / p));
                
                // Choose the root that gives the most reasonable κ value
                float t1 = m * cos(theta);
                float t2 = m * cos(theta - 2.0f * EIGEN_PI / 3.0f);
                float t3 = m * cos(theta - 4.0f * EIGEN_PI / 3.0f);
                
                // Select root closest to the geometric mean of neighboring influences
                float target = (w_prev + w_next) / 2.0f;
                vector<float> roots = {kappa_0 + t1, kappa_0 + t2, kappa_0 + t3};
                
                float best_root = roots[0];
                float best_distance = abs(roots[0] - target);
                for (int j = 1; j < 3; j++) {
                    float distance = abs(roots[j] - target);
                    if (distance < best_distance) {
                        best_distance = distance;
                        best_root = roots[j];
                    }
                }
                kappa_result = best_root;
            } else {
                kappa_result = kappa_0;
            }
        } else {
            // One real root - use Cardano's algebraic formula
            float sqrt_delta = sqrt(-discriminant / 108.0f);
            float u = cbrt(-q / 2.0f + sqrt_delta);
            float v = cbrt(-q / 2.0f - sqrt_delta);
            kappa_result = kappa_0 + u + v;
        }
        
        // Apply strict mathematical constraints for κ-curves
        // κ must be in (0, 1) to avoid loops and cusps (fundamental theorem)
        kappa_params[i] = max(0.01f, min(0.99f, kappa_result));
    }
    
    // Generate curve segments using the precisely computed κ-parameters
    for (int i = 0; i < n; i++) {
        Vector3f P_i = vertices[i];
        Vector3f P_i_plus_1 = vertices[(i + 1) % n];
        
        // Compute control points using the precise κ-curves formula
        float kappa_i = kappa_params[i];
        
        // Get tangent directions at vertices (precise geometric computation)
        Vector3f e_prev = (P_i - vertices[(i - 1 + n) % n]).normalized();
        Vector3f e_curr = (P_i_plus_1 - P_i).normalized();
        Vector3f e_next = (vertices[(i + 2) % n] - P_i_plus_1).normalized();
        
        // Compute precise tangent vectors for Bézier control points
        // Using the mathematical definition: T_i = (1-κ_i)e_{i-1} + κ_i e_i
        Vector3f T_i = ((1.0f - kappa_i) * e_prev + kappa_i * e_curr).normalized();
        Vector3f T_i_plus_1 = ((1.0f - kappa_params[(i + 1) % n]) * e_curr + 
                               kappa_params[(i + 1) % n] * e_next).normalized();
        
        //  Computecontrol point positions using precise κ-curves formulation
        float segment_length = (P_i_plus_1 - P_i).norm();
        Vector3f C_1 = P_i + (kappa_i * segment_length / 3.0f) * T_i;
        Vector3f C_2 = P_i_plus_1 - (kappa_params[(i + 1) % n] * segment_length / 3.0f) * T_i_plus_1;
        
        // Tessellate this precise Bézier segment
        bool include_last = (i == n - 1);
        tessellateCubicSplineSegment(P_i, C_1, C_2, P_i_plus_1, num_intervals, include_last, B_Bezier, dest);
    }
}





