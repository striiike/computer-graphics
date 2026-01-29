#pragma once

#include "hit.h"
#include "object.h"
#include "ray.h"

class SceneParser;
struct AppState;

struct RaySegment
{
	RaySegment(const Vector3f& origin, const Vector3f& offset, const Vector3f& normal_at_offset, const Vector3f& color) :
        origin(origin),
        offset(offset),
        normal_at_offset(normal_at_offset),
        color(color) {}
	Vector3f origin, offset, normal_at_offset, color;
};

class RayTracer
{
public:
	RayTracer(const SceneParser& scene, const AppState& state) :
		m_state(state),
		m_scene(scene) {}

	// You need to fill in the implementation for this function.
    Vector3f traceRay(Ray& ray, float tmin, int bounces, float refr_index, Hit& hit, Vector3f debug_color, bool debug_trace) const;
	
	// For the debug visualisation: mutable means that we can modify it inside the traceRay method even though it is const.
	mutable std::vector < RaySegment > debug_rays;
private:
	RayTracer& operator=(const RayTracer&); // squelch compiler warning
	Vector3f computeShadowColor(Ray& ray, float distanceToLight) const;

	const SceneParser&	m_scene;
	const AppState&		m_state;
};
