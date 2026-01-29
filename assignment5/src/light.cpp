// Include libraries
#include "glad/gl_core_33.h"                // OpenGL
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>             // Window manager
#include <imgui.h>                  // GUI Library
#include <imgui_impl_glfw.h>
#include "imgui_impl_opengl3.h"

#include <Eigen/Core>              // Linear algebra
//#include <Eigen/Geometry>

using Eigen::Vector3f;

#include "light.h"

#include <cfloat>

DirectionalLight::DirectionalLight() :
	direction_(0, 0, 0),
	intensity_(1, 1, 1)
{}

DirectionalLight::DirectionalLight(const Vector3f& direction, const Vector3f& intensity) :
	direction_(direction.normalized()),	intensity_(intensity)
{}

void DirectionalLight::getIncidentIllumination(const Vector3f& p,
		Vector3f& dir_to_light, Vector3f& incident_intensity, float& distance) const {
	(void)p; // suppress compiler warning for unused parameter

	// YOUR CODE HERE (R4)
	// You should fill in the appropriate information about the "infinitely distant" light
	// for the renderer to use. See the comment in the base class for extra information.

	dir_to_light = -direction_.normalized();
	incident_intensity = intensity_;
	distance = FLT_MAX;
}

PointLight::PointLight(const Vector3f& position, const Vector3f& intensity,
		float constantAttenuation,
		float linearAttenuation,
		float quadraticAttenuation) :
	position_(position),
	intensity_(intensity),
	constant_attenuation_(constantAttenuation),
	linear_attenuation_(linearAttenuation),
	quadratic_attenuation_(quadraticAttenuation)
{}

void PointLight::getIncidentIllumination(const Vector3f& p,
		Vector3f& dir_to_light, Vector3f& incident_intensity, float& distance) const {
	// YOUR CODE HERE (R4)
	// Evaluate the incident illumination at point p, accounting
	// for distance attenuation. Distance attenuation should be
	// computed using 1/(ar^2+br+c), with a, b, c given by the members
	// quadratic_attenuation_, linear_attenuation_ and constant_attenuation_.
	// To facilitate the implementation of Phong, do not take the
	// incident cosine into account here.


	Vector3f v = position_ - p;
	distance = v.norm();
	if (distance <= 0.0f) {
		dir_to_light = Vector3f(0,0,1);
		incident_intensity = intensity_;
		return;
	}
	dir_to_light = v / distance;

	float denom = quadratic_attenuation_ * distance * distance + linear_attenuation_ * distance + constant_attenuation_;
	if (denom <= 0.0f) denom = 1.0f;
	float att = 1.0f / denom;
	incident_intensity = intensity_ * att;
}
