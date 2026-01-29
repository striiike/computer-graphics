// Include libraries
#include "glad/gl_core_33.h" // OpenGL
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h> // Window manager
#include <imgui.h>		// GUI Library
#include <imgui_impl_glfw.h>
#include "imgui_impl_opengl3.h"

#include <Eigen/Core> // Linear algebra
// #include <Eigen/Geometry>

#include "ray_tracer.h"

#include "args.h"
#include "camera.h"
#include "hit.h"
#include "light.h"
#include "material.h"
#include "object.h"
#include "ray.h"
#include "scene_parser.h"

#define EPSILON 0.001f

using namespace std;

namespace
{

	// Compute the mirror direction for the incoming direction, given the surface normal.
	Vector3f mirrorDirection(const Vector3f &normal, const Vector3f &incoming)
	{
		// YOUR CODE HERE (R8)
		// Pay attention to the direction which things point towards, and that you only
		// pass in normalized vectors.

		Vector3f d = incoming.normalized();
		Vector3f n = normal.normalized();
		Vector3f r = d - 2.0f * d.dot(n) * n;
		return r.normalized();
	}

	bool transmittedDirection(const Vector3f &normal, const Vector3f &incoming,
							  float index_i, float index_t, Vector3f &transmitted)
	{
		// YOUR CODE HERE (EXTRA)
		// Compute the transmitted direction for the incoming direction, given the surface normal
		// and indices of refraction. Pay attention to the direction which things point towards!
		// You should only pass in normalized vectors!
		// The function should return true if the computation was successful, and false
		// if the transmitted direction can't be computed due to total internal reflection.
		
		// Snell's law in vector form
		// Reference: https://www.scratchapixel.com/lessons/3d-basic-rendering/introduction-to-shading/reflection-refraction-fresnel
		Vector3f n = normal.normalized();
		Vector3f d = incoming.normalized();
		
		float eta = index_i / index_t;
		float cos_i = -n.dot(d);
		float discriminant = 1.0f - eta * eta * (1.0f - cos_i * cos_i);
		
		if (discriminant < 0.0f)
			return false;  // Total internal reflection
		
		float cos_t = sqrtf(discriminant);
		transmitted = eta * d + (eta * cos_i - cos_t) * n;
		transmitted.normalize();
		
		return true;
	}

} // namespace

Vector3f RayTracer::traceRay(Ray &ray, float tmin, int bounces, float refr_index, Hit &hit, Vector3f debug_color, bool debug_trace) const
{
	// initialize a hit to infinitely far away
	hit = Hit(FLT_MAX);

	// Ask the root node (the single "Group" in the scene) for an intersection.
	bool intersect = false;
	if (m_scene.getGroup() != nullptr)
		intersect = m_scene.getGroup()->intersect(ray, hit, tmin);

	// Write out the ray segment if visualizing (for debugging purposes)
	if (debug_trace)
		debug_rays.push_back(RaySegment(ray.origin, ray.direction.normalized() * min(100.0f, hit.t), hit.normal, debug_color));

	// if the ray missed, we return the background color.
	if (!intersect)
		return m_scene.getBackgroundColor();

	const Material *m = hit.material.get();
	assert(m != nullptr);

	// get the intersection point and normal.
	Vector3f normal = hit.normal;
	Vector3f point = ray.pointAtParameter(hit.t);

	// YOUR CODE HERE (R1)
	// Apply ambient lighting using the ambient light of the scene
	// and the diffuse color of the material.

	// ambient = scene ambient * material diffuse (element-wise)
	Vector3f answer = m_scene.getAmbientLight().cwiseProduct(m->diffuse_color(point));

	// YOUR CODE HERE (R4 & R7)
	// For R4, loop over all the lights in the scene and add their contributions to the answer.
	// If you wish to include the shadow rays in the debug visualization, insert the segments
	// into the debug_rays list similar to what is done to the primary rays after intersection.
	// For R7, if args_.shadows is on, also shoot a shadow ray from the hit point to the light
	// to confirm it isn't blocked; if it is, ignore the contribution of the light.

	for (int i = 0; i < m_scene.getNumLights(); ++i)
	{
		auto light = m_scene.getLight(i);
		Vector3f dir_to_light, incident_intensity;
		float distanceToLight = 0.0f;
		light->getIncidentIllumination(point, dir_to_light, incident_intensity, distanceToLight);

		bool in_shadow = false;
		if (m_state.ropt_shadows && m_scene.getGroup() != nullptr)
		{
			float EPS = 1e-5f;
			Vector3f shadow_origin = point + normal * EPS;
			Ray shadow_ray(shadow_origin, dir_to_light);
			Hit shadow_hit(distanceToLight);
			in_shadow = m_scene.getGroup()->intersect(shadow_ray, shadow_hit, EPS) && shadow_hit.t < distanceToLight;

			// Debug: visualize shadow ray
			if (debug_trace)
			{
				Vector3f shadow_end = in_shadow ? shadow_ray.pointAtParameter(shadow_hit.t) : shadow_ray.pointAtParameter(distanceToLight);
				debug_rays.push_back(RaySegment(shadow_origin, (shadow_end - shadow_origin).normalized() * (shadow_end - shadow_origin).norm(), Vector3f::Zero(), Vector3f(1.0f, 1.0f, 0.0f)));
			}
		}
		if (in_shadow)
			continue;

		answer += m->shade(ray, hit, dir_to_light, incident_intensity, m_state.ropt_shade_back);
	}

	// are there bounces left?
	if (bounces >= 1)
	{
		// reflection, but only if reflective coefficient > 0!
		if (m->reflective_color(point).norm() > 0.0f)
		{
			// YOUR CODE HERE (R8)
			// Generate and trace a reflected ray to the ideal mirror direction and add
			// the contribution to the result. Remember to modulate the returned light
			// by the reflective color of the material of the hit point.
			Vector3f refl_dir = mirrorDirection(normal, ray.direction);
			Vector3f refl_origin = point + refl_dir * EPSILON;
			Ray refl_ray(refl_origin, refl_dir);
			Hit refl_hit(FLT_MAX);
			Vector3f refl_color = traceRay(refl_ray, EPSILON, bounces - 1, refr_index, refl_hit, debug_color, debug_trace);
			answer += m->reflective_color(point).cwiseProduct(refl_color);
		}

		// refraction, but only if surface is transparent!
		if (m->transparent_color(point).norm() > 0.0f)
		{
			// YOUR CODE HERE (EXTRA)
			// Generate a refracted direction and trace the ray. For this, you need
			// the index of refraction of the object. You should consider a ray going through
			// the object "against the normal" to be entering the material, and a ray going
			// through the other direction as exiting the material to vacuum (refractive index=1).
			// (Assume rays always start in vacuum, and don't worry about multiple intersecting
			// refractive objects!) Remembering this will help you figure out which way you
			// should use the material's refractive index. Remember to modulate the result
			// with the material's refractiveColor().
			// REMEMBER you need to account for the possibility of total internal reflection as well.



			// Determine if ray is entering or exiting based on dot product with normal
			float cos_theta = ray.direction.dot(normal);
			
			float n_i, n_t;
			Vector3f refr_normal;
			
			if (cos_theta < 0.0f) {
				// Entering: ray and normal point in opposite directions
				n_i = 1.0f;
				n_t = m->refraction_index(point);
				refr_normal = normal;
			} else {
				// Exiting: ray and normal point in same direction
				n_i = m->refraction_index(point);
				n_t = 1.0f;
				refr_normal = -normal;
			}
			
			Vector3f refr_dir;
			if (transmittedDirection(refr_normal, ray.direction, n_i, n_t, refr_dir)) {
				// Refraction successful - offset slightly to avoid self-intersection
				Vector3f refr_origin = point + refr_dir * EPSILON;
				Ray refr_ray(refr_origin, refr_dir);
				Hit refr_hit(FLT_MAX);
				
				Vector3f refr_color = traceRay(refr_ray, EPSILON, bounces - 1, 1.0f, refr_hit, debug_color, debug_trace);
				answer += m->transparent_color(point).cwiseProduct(refr_color);
			} else {
				// Total internal reflection
				Vector3f tir_dir = mirrorDirection(refr_normal, ray.direction);
				Vector3f tir_origin = point + tir_dir * EPSILON;
				Ray tir_ray(tir_origin, tir_dir);
				Hit tir_hit(FLT_MAX);
				Vector3f tir_color = traceRay(tir_ray, EPSILON, bounces - 1, 1.0f, tir_hit, debug_color, debug_trace);
				answer += m->transparent_color(point).cwiseProduct(tir_color);
			}
		}
	}
	return answer;
}
