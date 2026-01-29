
#include <Eigen/Dense>              // Linear algebra
using namespace Eigen;
using namespace std;

#include "app.h"
#include "particle_system.h"
#include "integrators.h"

// This function uses the specified integrator to advance the system
// from its current state to the next.
void stepSystem(ParticleSystem& ps, integrator_t integrator, float dt)
{
	VectorXf new_state = integrator(ps, dt);
	ps.set_state(new_state);
}


VectorXf eulerStep(const ParticleSystem& ps, float dt)
{
	// YOUR CODE HERE (R1)
	// Implement an Euler integrator.
	// Use ps.state() to access the current state and
	// ps.evalF(...) to compute the derivative dX/dt.
	// Return the new state after the Euler step.
	const auto& x0 = ps.state();
	auto f0 = ps.evalF(x0);
	VectorXf x1 = x0 + dt * f0;
	return x1;
};

VectorXf trapezoidStep(const ParticleSystem& ps, float dt)
{
	// YOUR CODE HERE (R3)
	// Implement a trapezoid integrator.
	const auto& x0 = ps.state();
	auto f0 = ps.evalF(x0);
	VectorXf x_pred = x0 + dt * f0;
	auto f_pred = ps.evalF(x_pred);
	VectorXf x1 = x0 + dt * 0.5f * (f0 + f_pred);
	return x1;
}

VectorXf midpointStep(const ParticleSystem& ps, float dt)
{
	const auto& x0 = ps.state();
	auto f0 = ps.evalF(x0);
	VectorXf xm = x0 + 0.5f * dt * f0;
	auto fm = ps.evalF(xm);
	VectorXf x1 = x0 + dt * fm;
	return x1;
}

VectorXf rk4Step(const ParticleSystem& ps, float dt)
{
	// EXTRA: Implement the RK4 Runge-Kutta integrator.
	const auto& x0 = ps.state();
	
	// k1 = f(x0)
	auto k1 = ps.evalF(x0);
	
	// k2 = f(x0 + dt/2 * k1)
	VectorXf x_k2 = x0 + 0.5f * dt * k1;
	auto k2 = ps.evalF(x_k2);
	
	// k3 = f(x0 + dt/2 * k2)
	VectorXf x_k3 = x0 + 0.5f * dt * k2;
	auto k3 = ps.evalF(x_k3);
	
	// k4 = f(x0 + dt * k3)
	VectorXf x_k4 = x0 + dt * k3;
	auto k4 = ps.evalF(x_k4);
	
	// x1 = x0 + dt/6 * (k1 + 2*k2 + 2*k3 + k4)
	VectorXf x1 = x0 + (dt / 6.0f) * (k1 + 2.0f * k2 + 2.0f * k3 + k4);
	return x1;
}
