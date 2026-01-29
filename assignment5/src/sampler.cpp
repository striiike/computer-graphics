// Include libraries
#include "glad/gl_core_33.h"                // OpenGL
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>             // Window manager
#include <imgui.h>                  // GUI Library
#include <imgui_impl_glfw.h>
#include "imgui_impl_opengl3.h"

#include <Eigen/Core>              // Linear algebra
//#include <Eigen/Geometry>

#include "sampler.h"

#include <cassert>

const std::array<const char*, 3> Sampler::sampler_names { "regular", "uniform random", "jittered random" };

Sampler::Sampler(int num_samples, int random_seed)
{
    num_samples_ = num_samples;
    generator_.seed(random_seed);
}

Sampler* Sampler::constructSampler(const string& t, int num_samples, int random_seed)
{
	if( t == "uniform random") {
		return new UniformSampler(num_samples, random_seed);
	} else if ( t == "regular") {
		return new RegularSampler(num_samples);
	} else if ( t == "jittered random") {
		return new JitteredSampler(num_samples, random_seed);
	} else {
        fail(fmt::format("Unknown sampler type {} encountered", t));
		return nullptr;
	}
}

UniformSampler::UniformSampler(int num_samples, int random_seed) :
	Sampler(num_samples, random_seed)
{}

Vector2f UniformSampler::getSamplePosition(int i)
{
    return random_Vector2f();
}

RegularSampler::RegularSampler(int num_samples) :
	Sampler(num_samples, 0)
{
	// test that it's a perfect square
	int dim = (int)sqrtf(float(num_samples_));
	assert(num_samples_ == dim * dim);
    sqrt_n_ = dim;
}

Vector2f RegularSampler::getSamplePosition(int n)
{
	// YOUR CODE HERE (R9)
	// Return a sample through the center of the Nth subpixel.

	
	int row = n / sqrt_n_;
	int col = n % sqrt_n_;
	float x = (col + 0.5f) / sqrt_n_;
	float y = (row + 0.5f) / sqrt_n_;

	return Vector2f(x, y);
}

JitteredSampler::JitteredSampler(int num_samples, int random_seed) :
	RegularSampler(num_samples)
{
    generator_.seed(random_seed);   // must do here, as base class doesn't randomize
}

Vector2f JitteredSampler::getSamplePosition(int n)
{
	// YOUR CODE HERE (R9)
	// Return a randomly generated sample through Nth subpixel.
	int row = n / sqrt_n_;
	int col = n % sqrt_n_;
	
	Vector2f random_offset = random_Vector2f();
	
	float x = (col + random_offset.x()) / sqrt_n_;
	float y = (row + random_offset.y()) / sqrt_n_;
	return Vector2f(x, y);
}

