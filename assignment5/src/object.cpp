// Include libraries
#include "glad/gl_core_33.h"                // OpenGL
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>             // Window manager
#include <imgui.h>                  // GUI Library
#include <imgui_impl_glfw.h>
#include "imgui_impl_opengl3.h"

#include <Eigen/Core>              // Linear algebra
#include <memory>

#include "object.h"
#include "material.h"
#include "hit.h"
#include "vec_utils.h"

//using std::string, std::make_shared;
//
//
//nlohmann::json ObjectBase::to_json()
//{
//    auto j = nlohmann::json{
//        {"type", class_name()},
//        {"data", to_json_impl()}
//    };
//    return j;
//}
//
//shared_ptr<ObjectBase> ObjectBase::from_json(const nlohmann::json& j)
//{
//    string type = j.at("type");
//    shared_ptr<ObjectBase> o(nullptr);
//
//    if (type == "box")
//    {
//        o = make_shared<BoxObject>(Vector3f::Zero(), Vector3f::Zero(), make_shared<Material>(nullptr));
//        o->from_json(j.at("data"));
//    }
//    else if (type == "group")
//    {
//        o = make_shared<GroupObject>();
//        o->from_json(j.at("data"));
//    }
//}


shared_ptr<ObjectBase> GroupObject::operator[](int i) const
{
	assert(i >= 0 && size_t(i) < size());
	return objects_[i];
}

void GroupObject::insert(shared_ptr<ObjectBase> o)
{
	assert(o);
	objects_.emplace_back(o);
}

bool GroupObject::intersect(const Ray& r, Hit& h, float tmin) const {
	// We intersect the ray with each object contained in the group.
	bool intersected = false;
	for (int i = 0; i < int(size()); ++i) {
		ObjectBase* o = objects_[i].get();
		assert(o != nullptr);
		assert(h.t >= tmin);
		bool tmp = o->intersect(r, h, tmin);
		assert(h.t >= tmin);
		if (tmp)
			intersected = true;
	}
	assert(h.t >= tmin);
	return intersected;
}

bool BoxObject::intersect(const Ray& r, Hit& h, float tmin) const {
	// YOUR CODE HERE (EXTRA)
	// Intersect the box with the ray!


	// Axis-aligned bounding box (AABB) intersection using the slab method
	// For each axis, compute the intersection t values with the two planes perpendicular to that axis
	// The ray intersects the box if and only if the intervals overlap
	
	float tmin_result = tmin;
	float tmax_result = h.t;
	Vector3f normal_min = Vector3f::Zero();
	Vector3f normal_max = Vector3f::Zero();
	bool use_min_normal = true;
	
	for (int i = 0; i < 3; ++i) {
		float invD = 1.0f / r.direction[i];
		float t0 = (m_min[i] - r.origin[i]) * invD;
		float t1 = (m_max[i] - r.origin[i]) * invD;
		
		Vector3f n0 = Vector3f::Zero();
		Vector3f n1 = Vector3f::Zero();
		n0[i] = -1.0f;
		n1[i] = 1.0f;
		
		if (invD < 0.0f) {
			std::swap(t0, t1);
			std::swap(n0, n1);
		}
		
		if (t0 > tmin_result) {
			tmin_result = t0;
			normal_min = n0;
			use_min_normal = true;
		}
		if (t1 < tmax_result) {
			tmax_result = t1;
			normal_max = n1;
			use_min_normal = false;
		}
		
		if (tmin_result > tmax_result)
			return false;
	}
	
	if (tmin_result >= tmin && tmin_result < h.t) {
		h.set(tmin_result, this->material(), normal_min);
		return true;
	}
	
  return false;
}

bool PlaneObject::intersect( const Ray& r, Hit& h, float tmin ) const {
	// YOUR CODE HERE (R5)
	// Intersect the ray with the plane.
	// Pay attention to respecting tmin and h.t!
	// Equation for a plane:
	// ax + by + cz = d;
	// normal . p - d = 0
	// (plug in ray)
	// origin + direction * t = p(t)
	// origin . normal + t * direction . normal = d;
	// t = (d - origin . normal) / (direction . normal);


    float denom = normal_.dot(r.direction);
    if (fabs(denom) < 1e-6f) return false;

    float t = (offset_ - normal_.dot(r.origin)) / denom;

    if (t >= tmin && t < h.t) {
        h.set(t, this->material(), normal_);
        return true;
    }

	return false;
}

TransformObject::TransformObject(const Matrix4f& m, shared_ptr<ObjectBase> o) :
	matrix_(m),
	object_(o)
{
	assert(o != nullptr);
	inverse_ = matrix_.inverse();
	inverse_transpose_ = inverse_.transpose();
}

bool TransformObject::intersect(const Ray& r, Hit& h, float tmin) const {
	// YOUR CODE HERE (EXTRA)
	// Transform the ray to the coordinate system of the object inside,
	// intersect, then transform the normal back. If you don't renormalize
	// the ray direction, you can just keep the t value and do not need to
	// recompute it!
	// Remember how points, directions, and normals are transformed differently!

	// Transform the ray to the coordinate system of the object inside
	// Points transform as: p' = M^-1 * p (using homogeneous coordinates)
	// Directions transform as: d' = M^-1 * d (upper-left 3x3 only)
	
	// Transform ray origin (point) and direction (vector)
	Vector3f transformed_origin = VecUtils::transformPoint(inverse_, r.origin);
	Vector3f transformed_direction = VecUtils::transformDirection(inverse_, r.direction);
	
	Ray transformed_ray(transformed_origin, transformed_direction);
	
	if (object_->intersect(transformed_ray, h, tmin)) {
		// Transform the normal back to world space
		// Normals transform by the inverse transpose: n' = (M^-1)^T * n
		Vector3f transformed_normal = (inverse_transpose_.block(0, 0, 3, 3) * h.normal).normalized();
		h.normal = transformed_normal;
		return true;
	}
	
	return false;
}

bool SphereObject::intersect( const Ray& r, Hit& h, float tmin ) const {
	// Note that the sphere is not necessarily centered at the origin.
	
	Vector3f tmp = center_ - r.origin;
	Vector3f dir = r.direction;

	float A = dir.dot(dir);
	float B = - 2 * dir.dot(tmp);
    float C = tmp.dot(tmp) - (radius_* radius_);
	float radical = B*B - 4*A*C;
	if (radical < 0)
		return false;

	radical = sqrtf(radical);
	float t_m = ( -B - radical ) / ( 2 * A );
	float t_p = ( -B + radical ) / ( 2 * A );
	Vector3f pt_m = r.pointAtParameter( t_m );
	Vector3f pt_p = r.pointAtParameter( t_p );

	assert(r.direction.norm() > 0.9f);

	bool flag = t_m <= t_p;
	if (!flag) {
		::printf( "sphere ts: %f %f %f\n", tmin, t_m, t_p );
		return false;
	}
	assert( t_m <= t_p );

	// choose the closest hit in front of tmin
	float t = (t_m < tmin) ? t_p : t_m;

	if (h.t > t  && t >= tmin) {
		Vector3f normal = r.pointAtParameter(t);
		normal -= center_;
		normal.normalize();
		h.set(t, this->material(), normal);
		return true;
	}
	return false;
} 

TriangleObject::TriangleObject(const Vector3f& a, const Vector3f& b, const Vector3f& c, shared_ptr<Material> m) :
	ObjectBase(m)
{
	vertices_[0] = a;
	vertices_[1] = b;
	vertices_[2] = c;
}

bool TriangleObject::intersect( const Ray& r, Hit& h, float tmin ) const
{
	// YOUR CODE HERE (R6)
	// Intersect the triangle with the ray!
	// Again, pay attention to respecting tmin and h.t!

	// using Moller-Trumbore algorithm

    const float EPS = 1e-6f;
    const Vector3f& v0 = vertices_[0];
    const Vector3f& v1 = vertices_[1];
    const Vector3f& v2 = vertices_[2];

    Vector3f edge1 = v1 - v0;
    Vector3f edge2 = v2 - v0;

    Vector3f pvec = r.direction.cross(edge2);
    float det = edge1.dot(pvec);

    if (fabs(det) < EPS) return false;

    float invDet = 1.0f / det;
    Vector3f tvec = r.origin - v0;
    float beta = tvec.dot(pvec) * invDet;
    if (beta < -EPS || beta > 1.0f + EPS) return false;

    Vector3f qvec = tvec.cross(edge1);
    float gamma = r.direction.dot(qvec) * invDet;
    if (gamma < -EPS || beta + gamma > 1.0f + EPS) return false;

    float t = edge2.dot(qvec) * invDet;
    if (t >= tmin && t < h.t) {
        Vector3f normal = edge1.cross(edge2);
        normal.normalize();
        h.set(t, this->material(), normal);
        return true;
    }

	return false;
}

const Vector3f& TriangleObject::vertex(int i) const {
	assert(i >= 0 && i < 3);
	return vertices_[i];
}


