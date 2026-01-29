#pragma once

//#include "base/Math.h"

#include <iostream>

using Eigen::Vector2f, Eigen::Vector3f, Eigen::Vector4f, Eigen::Matrix3f, Eigen::Matrix4f, Eigen::Vector2i;

struct Ray
{
	Ray(const Vector3f& orig, const Vector3f& dir) {
		origin = orig;
		direction = dir;
	}

	Vector3f pointAtParameter(float t) const {
		return origin + direction * t;
	}

	Vector3f origin;
	Vector3f direction;
};

inline std::ostream& operator<<(std::ostream& os, const Vector3f& v) {
	return os << "[" << v(0) << ", " << v(1) << ", " << v(2) << "]";
}

inline std::ostream& operator<<(std::ostream& os, const Vector2f& v) {
	return os << "[" << v(0) << ", " << v(1) << "]";
}

inline std::ostream& operator<<(std::ostream& os, const Ray& r) {
	return os << "Ray <" << r.origin << ", " << r.direction << ">";
}
