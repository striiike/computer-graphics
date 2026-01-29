#pragma once

#include <Eigen/Core>
#include <nlohmann/json.hpp>
#include "eigen_json_serializers.h"
#include <string>
#include <cmath>

#include "ray.h"

using std::string;

class Camera
{
public:
	// generate rays for given screen-space coordinate
    virtual Ray generateRay(const Vector2f& point, float fAspect) = 0;

	static inline Vector2f normalizedImageCoordinateFromPixelCoordinate(const Vector2f& pixel, const Vector2i& imageSize) {
		// YOUR CODE HERE (R1)
		// Given floating-point pixel coordinates (px,py), you should return the corresponding normalized screen coordinates in [-1,1]^2
		// Pay attention to which direction is "up" :)

		// pixel: origin at top-left, y increases downward
		// map x: [0, width] -> [-1, 1]
		// map y: [0, height] -> [1, -1] (so top becomes +1, bottom -1)
		float px = pixel.x();
		float py = pixel.y();
		float w = float(imageSize.x());
		float h = float(imageSize.y());

		float nx = (px / w) * 2.0f - 1.0f;
		float ny = 1.0f - (py / h) * 2.0f;

		return Vector2f(nx, ny);
	}


    virtual float getTMin() const = 0;
    virtual string getType() const = 0;

	Matrix3f getOrientation()
    {
		Matrix3f result;
		result.col(0) = horizontal;
		result.col(1) = up;
		result.col(2) = direction;
		return result;
	}

	void setOrientation(Matrix3f orientation)
    {
		horizontal	= orientation.col(0);
		up			= orientation.col(1);
		direction	= orientation.col(2);
	}

    Vector3f    getCenter()                     { return center; }
    void        setCenter(Vector3f position)    { center = position; }
    Vector3f    getDirection() const            { return direction; }
    Vector3f    getUp() const                   { return up; }

protected:
	Vector3f center; 
	Vector3f direction;
	Vector3f up;
	Vector3f horizontal;
};


class OrthographicCamera: public Camera
{
public:
	OrthographicCamera(const Vector3f& center, const Vector3f& direction, const Vector3f& up, float size) {
		this->center = center;
		this->direction = direction.normalized();	
		this->horizontal = direction.cross(up).normalized();
		// need to make an orthonormal vector to the projection
		this->up = horizontal.cross(direction).normalized();
		this->size = size;
	}

	virtual Ray generateRay(const Vector2f& point, float fAspect ) override
    {
		// YOUR CODE HERE (R1)
		// Generate a ray with the given screen coordinates, which you should assume lie in [-1,1]^2

		// Image plane spans: size along up, size * fAspect along horizontal
		float half_v = 0.5f * size;
		float half_u = 0.5f * size * fAspect;
		Vector3f origin = center + horizontal * (point.x() * half_u) + up * (point.y() * half_v);
		Vector3f dir = direction;
		return Ray(origin, dir);
	}

    virtual string getType() const override { return "orthographic"; }

	float getSize() const { return size; }
	void setSize(float new_size) { size = new_size; }

	virtual float getTMin() const {
		return -1.0f*FLT_MAX;
	}

private:
	float size ; 
};


class PerspectiveCamera: public Camera
{
public:
	PerspectiveCamera(const Vector3f& center_, const Vector3f& direction_, const Vector3f& up_ , float fov_y)
	{
		this->center = center_;
		this->direction = direction_.normalized();
		this->horizontal = direction_.cross(up_).normalized();
		this->up = horizontal.cross(direction_).normalized();
		this->fov_y = fov_y;
	}

	virtual Ray generateRay( const Vector2f& point, float fAspect ) override
	{	
		// YOUR CODE HERE (R3)
		// Generate a ray with the given screen coordinates, which you should assume lie in [-1,1]^2
		// How to do this is described in the lecture notes.

		// set distance to image plane = 1
		float half_v = std::tan(fov_y * 0.5f);
		float half_u = half_v * fAspect;

		// {z', x', y'} * (1, x, y)
		Vector3f dir_world = (direction + horizontal * (point.x() * half_u) + up * (point.y() * half_v)).normalized();
		return Ray(center, dir_world);
	}

    virtual string getType() const override { return "perspective"; }

	float getFov() const { return fov_y; }
	void setFov(float new_fov) { fov_y = new_fov; }

	virtual float getTMin() const { 
		return 0.0f;
	}

private:
	float fov_y;
};