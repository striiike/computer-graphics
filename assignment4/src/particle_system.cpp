#include <Eigen/Dense>
using namespace Eigen;

#include "im3d.h"
#include "imgui.h"
#include "fmt/core.h"

#include <algorithm>
#include <cassert>
#include <iostream>
#include <numeric>

using namespace std;

#include "app.h"
#include "particle_system.h"

#define POINT_SIZE 10.0f
#define LINE_WIDTH 2.0f

// ----------------------------------------------------------------------------
// Helpers.

inline Vector2f fGravity2(float mass)
{
    return Vector2f(0, -9.8f * mass);
}

inline Vector3f fGravity3(float mass)
{
    return Vector3f(0, -9.8f * mass, 0);
}

// Force acting on particle at pos1 due to spring attached to pos2 at the other end.
// This complicated template thing is just to be able to use the same code for both Vector2f and Vector3f inputs,
// as well as the Map<...> objects returned by the convenience accessors position() and velocity()
// in the appropriate subclasses of ParticleSystem.
// Use it like Vector2f force = fSpring(position(X, s.i1), position(X, s.i2), k, rl) for a 2D system;
// if the system is 3D, then the return type will be Vector3f.
template <typename Derived>
typename Eigen::MatrixBase<Derived>::PlainObject fSpring(const Eigen::MatrixBase<Derived>& pos1,
                                                         const Eigen::MatrixBase<Derived>& pos2,
                                                         float k,
                                                         float rest_length)
{
    auto spring = pos2 - pos1;
    auto length = spring.norm();
    return (k * (length - rest_length) / length) * spring;
}

// Similar story here.
template<typename Derived>
inline typename Eigen::MatrixBase<Derived>::PlainObject fDrag(const Eigen::MatrixBase<Derived>& v, float k)
{
    return -k*v;
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------
// Simple system

// initialize the system state to (0, radius)
void SimpleSystem::reset()
{
    m_current_state.setZero(2);
    m_current_state << 0, m_radius;
}

// the derivative at state (x,y) is (-y, x)
VectorXf SimpleSystem::evalF(const VectorXf& X) const
{
    VectorXf f(2);
    f << -X[1], X[0];
    return f;
}

// draw the state X, as well as lines that mark the path of the actual solution
void SimpleSystem::render(const VectorXf& X) const
{
    Im3d::BeginPoints();
    Im3d::SetSize(POINT_SIZE);
    Im3d::Vertex(X[0], X[1], 0.0f);
    Im3d::End();

    Im3d::BeginLineLoop();
    Im3d::SetSize(LINE_WIDTH);
    static const auto n_lines = 50u;
    for (auto i = 0u; i < n_lines; ++i)
    {
        float x = m_radius * sinf(i * 2.0f * EIGEN_PI / n_lines);
        float y = m_radius * cosf(i * 2.0f * EIGEN_PI / n_lines);
        Im3d::Vertex(x, y, 0.0f);
    }
    Im3d::End();
}

string SimpleSystem::dimension_name(unsigned d) const
{
    static array<string, 2> names = { "x", "y" };
    return names[d];
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------
// Spring system

void SpringSystem::reset(float spring_k, float drag)
{

    m_spring_k = spring_k;
    m_drag_k = drag;

    const auto start_pos = Vector2f(0.1f, -0.5f);
    const auto rest_length = 0.5f;

    m_current_state.setZero(2 * 4);	// 2 points that have 4 variables each (2 pos + 2 velocity)
    position(m_current_state, 0) = Vector2f::Zero();  // position of point #0
    velocity(m_current_state, 0) = Vector2f::Zero();  // velocity of point #0
    // YOUR CODE HERE (R2)
    // Set the initial state for a particle system with one particle fixed
    // at origin and another particle hanging off the first one with a spring.
    // Place the second particle initially at start_pos.
    position(m_current_state, 1) = start_pos;
    velocity(m_current_state, 1) = Vector2f::Zero();

    m_spring = Spring(0, 1, rest_length);
}

void SpringSystem::imgui_interface(AppState& state)
{
    if (ImGui::TreeNodeEx("System parameters", ImGuiTreeNodeFlags_Leaf))
    {
        float k_log2 = log2(state.spring_k + 1.0f);
        if (ImGui::SliderFloat("Spring constant", &k_log2, 0.0f, 14.0f, fmt::format("{:.1f}", powf(2.0f, k_log2) - 1.0f).c_str()))
            state.spring_k = powf(2.0f, k_log2) - 1.0f;
        ImGui::SliderFloat("Drag coefficient", &state.spring_drag_k, 0.0f, 5.0f);
        m_spring_k = state.spring_k;
        m_drag_k = state.spring_drag_k;
        ImGui::TreePop();
    }
}

VectorXf SpringSystem::evalF(const VectorXf& X) const
{
    const auto mass = 1.0f;
    VectorXf f(0*X);	// initialize f into 0*X
    position(f, 0) = Vector2f::Zero();
    velocity(f, 0) = Vector2f::Zero();
    // YOUR CODE HERE (R2)
    // Return a derivative for the system as if it was in state "X".
    // You can use the fGravity, fDrag and fSpring helper functions for the forces.
    Vector2f force = fGravity2(mass) + fDrag(velocity(X, 1), m_drag_k) + fSpring(position(X, 1), position(X, 0), m_spring_k, m_spring.rlen);
    position(f, 1) = velocity(X, 1);
    velocity(f, 1) = force / mass;
    return f;
}

string SpringSystem::dimension_name(unsigned d) const
{
    unsigned idx = d >> 2;
    string r = d & 0x02 ? fmt::format("velocity{}", idx) : fmt::format("position{}", idx);
    r += d & 0x01 ? ".y" : ".x";
    return r;
}

void SpringSystem::render(const VectorXf& state) const
{
    Im3d::BeginPoints();
    Im3d::SetSize(POINT_SIZE);
    Vector2f p0 = position(state, 0);
    Vector2f p1 = position(state, 1);
    Im3d::Vertex(p0(0), p0(1), 0.0f);
    Im3d::Vertex(p1(0), p1(1), 0.0f);
    Im3d::End();

    Im3d::BeginLines();
    Im3d::SetSize(LINE_WIDTH);
    Im3d::Vertex(p0(0), p0(1), 0.0f);
    Im3d::Vertex(p1(0), p1(1), 0.0f);
    Im3d::End();
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------
// Multiple pendulum system

void MultiPendulumSystem::reset(unsigned n, float spring_k, float drag)
{
    m_segments = n;
    m_spring_k = spring_k;
    m_drag_k = drag;

    const auto start_point = Vector2f(0.0f, 1.0f);
    Vector2f end_point = start_point + Vector2f(1.5f, 0.1f);
    m_current_state.setZero(4 * m_segments);
    // YOUR CODE HERE (R4)
    // Set the initial state for a pendulum system with n_ particles
    // connected with springs into a chain from start_point to end_point with uniform intervals.
    // The rest length of each spring is its length in this initial configuration.
    position(m_current_state, 0) = start_point;
    velocity(m_current_state, 0) = Vector2f::Zero();

    for (auto i = 1u; i < m_segments; ++i)
    {
        float t = static_cast<float>(i) / (m_segments - 1);
        Vector2f pos = (1 - t) * start_point + t * end_point;
        position(m_current_state, i) = pos;
        velocity(m_current_state, i) = Vector2f::Zero();

        float rest_length = (position(m_current_state, i) - position(m_current_state, i - 1)).norm();
        m_springs.emplace_back(i - 1, i, rest_length);
    }
}

void MultiPendulumSystem::imgui_interface(AppState& state)
{
    if (ImGui::TreeNodeEx("System parameters", ImGuiTreeNodeFlags_Leaf))
    {
        int segments = m_segments - 1;
        if (ImGui::SliderInt("Segments", &segments, 1, 20)) {
            reset(segments + 1, m_spring_k, m_drag_k);
            state.pendulum_length = segments + 1;
        }

        if(ImGui::SliderFloat("Spring constant", &m_spring_k, 0.0f, 40000.0f))
            state.pendulum_spring_k = m_spring_k;
        if(ImGui::SliderFloat("Drag coefficient", &m_drag_k, 0.0f, 5.0f))
            state.pendulum_drag_k = m_drag_k;

        ImGui::TreePop();
    }
}

VectorXf MultiPendulumSystem::evalF(const VectorXf& X) const
{
    const auto mass = 0.5f;
    VectorXf dXdt(0 * X);	// initialize with 0*X
    // YOUR CODE HERE (R4)
    // As in R2, return a derivative of the system state specified by the input vector X.
    for (auto i = 1u; i < m_segments; ++i)
    {
        Vector2f force = fGravity2(mass) + fDrag(velocity(X, i), m_drag_k);
        for (const auto& s : m_springs)
        {
            if (s.i1 == i)
                force += fSpring(position(X, i), position(X, s.i2), m_spring_k, s.rlen);
            else if (s.i2 == i)
                force += fSpring(position(X, i), position(X, s.i1), m_spring_k, s.rlen);
        }
        position(dXdt, i) = velocity(X, i);
        velocity(dXdt, i) = force / mass;
    }
    return dXdt;
}

string MultiPendulumSystem::dimension_name(unsigned d) const
{
    unsigned idx = d >> 2;
    string r = d & 0x02 ? fmt::format("velocity{}", idx) : fmt::format("position{}", idx);
    r += d & 0x01 ? ".y" : ".x";
    return r;
}

void MultiPendulumSystem::render(const VectorXf& X) const
{
    Im3d::BeginPoints();
    Im3d::SetSize(POINT_SIZE);
    for (auto i = 0u; i < m_segments; ++i)
    {
        Vector2f p = position(X, i);
        Im3d::Vertex(p(0), p(1), 0.0f);
    }
    Im3d::End();
    Im3d::BeginLines();
    Im3d::SetSize(LINE_WIDTH);
    for (const auto& s : m_springs)
    {
        Vector2f p1 = position(X, s.i1);
        Vector2f p2 = position(X, s.i2);
        Im3d::Vertex(p1(0), p1(1), 0.0f);
        Im3d::Vertex(p2(0), p2(1), 0.0f);
    }
    Im3d::End();
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------
// Cloth system

void ClothSystem::reset(unsigned size_x, unsigned size_y, float spring_k, float drag)
{
    m_width = size_x; m_height = size_y;
    m_spring_k = spring_k;
    m_drag_k = drag;

    const auto width = 1.5f, height = 1.5f; // width and height of the whole grid
    m_current_state.setZero(6 * m_width * m_height); // 3+3 floats per point
    m_springs.clear();
    // YOUR CODE HERE (R5)
    // Construct a particle system with a m_width * y_ grid of particles,
    // connected with a variety of springs as described in the handout:
    // structural springs, shear springs and flex springs.


    // points
    float width_u = width / (m_width - 1.0f);
    float height_u = height / (m_height - 1.0f);
    float cross_u = sqrtf(width_u * width_u + height_u * height_u);
    
    for (auto i = 0u; i < m_height; ++i)
    {
        for (auto j = 0u; j < m_width; ++j)
        {
            unsigned idx = i * m_width + j;
            float x = width_u * j - width / 2.0f;
            float z = -height_u * i;
            Vector3f pos(x, 1.0f, z);
            position(m_current_state, idx) = pos;
            velocity(m_current_state, idx) = Vector3f::Zero();
        }
    }

    // structural springs
    for (auto i = 0u; i < m_height; ++i)
    {
        for (auto j = 0u; j < m_width; ++j)
        {
            unsigned idx = i * m_width + j;
            // right
            if (j + 1 < m_width)
            {
                unsigned right_idx = i * m_width + (j + 1);
                m_springs.emplace_back(idx, right_idx, width_u);
            }
            // down
            if (i + 1 < m_height)
            {
                unsigned down_idx = (i + 1) * m_width + j;
                m_springs.emplace_back(idx, down_idx, height_u);
            }
            // shear springs
            if (i + 1 < m_height && j + 1 < m_width)
            {
                unsigned diag1_idx = (i + 1) * m_width + (j + 1);
                m_springs.emplace_back(idx, diag1_idx, cross_u);
            }
            if (i + 1 < m_height && j >= 1)
            {
                unsigned diag2_idx = (i + 1) * m_width + (j - 1);
                m_springs.emplace_back(idx, diag2_idx, cross_u);
            }
            // flex springs
            if (j + 2 < m_width)
            {
                unsigned right2_idx = i * m_width + (j + 2);
                m_springs.emplace_back(idx, right2_idx, 2 * width_u);
            }
            if (i + 2 < m_height)
            {
                unsigned down2_idx = (i + 2) * m_width + j;
                m_springs.emplace_back(idx, down2_idx, 2 * height_u);
            }
        }
    }


}

void ClothSystem::imgui_interface(AppState& state)
{
    if (ImGui::TreeNodeEx("System parameters", ImGuiTreeNodeFlags_Leaf))
    {
        if (ImGui::SliderFloat("Spring constant", &m_spring_k, 0.0f, 2000.0f))
            state.cloth_spring_k = m_spring_k;

        if (ImGui::SliderFloat("Drag coefficient", &m_drag_k, 0.0f, 5.0f))
            state.cloth_drag_k = m_drag_k;

        ImGui::TreePop();
    }
}

VectorXf ClothSystem::evalF(const VectorXf& X) const
{
    const auto n = m_width * m_height;
    static const auto mass = 0.025f;
    auto dXdt = VectorXf(0*X);
    // YOUR CODE HERE (R5)
    // This will be much like in R2 and R4.

    const auto width = 1.5f;
    
    for (auto idx = 0u; idx < n; ++idx)
    {
        position(dXdt, idx) = velocity(X, idx);
    }
    
    for (auto i = 0u; i < m_height; ++i)
    {
        for (auto j = 0u; j < m_width; ++j)
        {
            unsigned idx = i * m_width + j;
            
            // Only the two top corners are stationary: (±width/2, 1, 0)
            if (i == 0 && (j == 0 || j == m_width - 1))
            {
                velocity(dXdt, idx) = Vector3f::Zero();
            }
            else
            {
                Vector3f force = fGravity3(mass) + fDrag(velocity(X, idx), m_drag_k);
                velocity(dXdt, idx) = force / mass;
            }
        }
    }
    
    for (const auto& s : m_springs)
    {
        Vector3f springForce = fSpring(position(X, s.i1), position(X, s.i2), m_spring_k, s.rlen);
        
        unsigned i1 = s.i1 / m_width;
        unsigned i2 = s.i2 / m_width;
        
        if (!(i1 == 0 && (s.i1 == 0 || s.i1 == m_width - 1)))
            velocity(dXdt, s.i1) += springForce / mass;
        if (!(i2 == 0 && (s.i2 == 0 || s.i2 == m_width - 1)))
            velocity(dXdt, s.i2) -= springForce / mass;
    }
    return dXdt;
}

string ClothSystem::dimension_name(unsigned d) const
{
    unsigned idx = d / 6;
    unsigned local = d % 6;
    string r = local >= 3 ? fmt::format("velocity{}", idx) : fmt::format("position{}", idx);
    switch (d % 3)
    {
    case 0:
        r += ".x";
        break;
    case 1:
        r += ".y";
        break;
    case 2:
        r += ".z";
        break;
    }
    return r;
}

void ClothSystem::render(const VectorXf& X) const
{
    auto n = m_width * m_height;
    Im3d::BeginPoints();
    Im3d::SetSize(POINT_SIZE);
    for (auto i = 0u; i < n; ++i)
    {
        auto p = position(X, i);
        Im3d::Vertex(p(0), p(1), p(2));
    }
    Im3d::End();
    Im3d::BeginLines();
    Im3d::SetSize(LINE_WIDTH);
    for (const auto& s : m_springs)
    {
        auto p1 = position(X, s.i1);
        auto p2 = position(X, s.i2);
        Im3d::Vertex(p1(0), p1(1), p1(2));
        Im3d::Vertex(p2(0), p2(1), p2(2));
    }
    Im3d::End();
}

// ----------------------------------------------------------------------------
// ----------------------------------------------------------------------------
// Spray system (EXTRA)

void SpraySystem::reset(unsigned max_particles)
{
    m_max_particles = max_particles;
    m_current_state.setZero(7 * m_max_particles);
    m_spawn_accumulator = 0.0f;
    
    for (auto i = 0u; i < m_max_particles; ++i)
    {
        lifetime(m_current_state, i) = -1.0f;
    }
    
    for (auto i = 0u; i < 20; ++i)
    {
        float angle = i * 2.0f * EIGEN_PI / 20.0f;
        position(m_current_state, i) = Vector3f(cosf(angle) * 0.3f, 0.0f, sinf(angle) * 0.3f);
        velocity(m_current_state, i) = Vector3f(0, 1.0f, 0);
        lifetime(m_current_state, i) = m_particle_lifetime;
    }
}

void SpraySystem::update_particles(float dt)
{
    m_spawn_accumulator += dt * m_spawn_rate;
    
    while (m_spawn_accumulator >= 1.0f)
    {
        m_spawn_accumulator -= 1.0f;
        
        for (auto i = 0u; i < m_max_particles; ++i)
        {
            if (lifetime(m_current_state, i) < 0.0f)
            {
                position(m_current_state, i) = m_spray_origin;
                
                float angle1 = ((rand() % 1000) / 1000.0f) * 2.0f * EIGEN_PI;
                float angle2 = ((rand() % 1000) / 1000.0f - 0.5f) * m_spray_spread;
                
                Vector3f vel = m_spray_direction * m_spray_speed;
                vel.x() += cosf(angle1) * sinf(angle2) * m_spray_speed;
                vel.z() += sinf(angle1) * sinf(angle2) * m_spray_speed;
                
                velocity(m_current_state, i) = vel;
                lifetime(m_current_state, i) = m_particle_lifetime;
                break;
            }
        }
    }
}

VectorXf SpraySystem::evalF(const VectorXf& X) const
{
    const auto mass = 0.01f;
    auto dXdt = VectorXf(7 * m_max_particles);
    dXdt.setZero();
    
    for (auto i = 0u; i < m_max_particles; ++i)
    {
        if (lifetime(X, i) < 0.0f)
        {
            continue;
        }
        
        position(dXdt, i) = velocity(X, i);
        
        Vector3f force = fGravity3(mass) + fDrag(velocity(X, i), 0.1f);
        velocity(dXdt, i) = force / mass;
        
        lifetime(dXdt, i) = -1.0f;
    }
    
    return dXdt;
}

void SpraySystem::handle_collisions()
{
    for (auto i = 0u; i < m_max_particles; ++i)
    {
        if (lifetime(m_current_state, i) < 0.0f)
            continue;
        
        Vector3f pos = position(m_current_state, i);
        float dist = m_plane_normal.dot(pos) + m_plane_d;
        
        if (dist < 0.0f)
        {
            position(m_current_state, i) = pos - 2.0f * dist * m_plane_normal;
            
            Vector3f vel = velocity(m_current_state, i);
            float vel_normal = m_plane_normal.dot(vel);
            if (vel_normal < 0.0f)
            {
                velocity(m_current_state, i) = vel - (1.0f + m_bounce_damping) * vel_normal * m_plane_normal;
            }
        }
    }
}

void SpraySystem::imgui_interface(AppState& state)
{
    if (ImGui::TreeNodeEx("Spray Parameters", ImGuiTreeNodeFlags_Leaf))
    {
        ImGui::SliderFloat("Spawn Rate", &m_spawn_rate, 1.0f, 200.0f);
        ImGui::SliderFloat("Particle Lifetime", &m_particle_lifetime, 0.5f, 10.0f);
        ImGui::SliderFloat("Spray Speed", &m_spray_speed, 0.5f, 5.0f);
        ImGui::SliderFloat("Spray Spread", &m_spray_spread, 0.0f, 1.5f);
        ImGui::SliderFloat("Bounce Damping", &m_bounce_damping, 0.1f, 1.0f);
        ImGui::TreePop();
    }
}

string SpraySystem::dimension_name(unsigned d) const
{
    unsigned idx = d / 7;
    unsigned local = d % 7;
    
    if (local == 6)
        return fmt::format("lifetime{}", idx);
    
    string r = local >= 3 ? fmt::format("velocity{}", idx) : fmt::format("position{}", idx);
    switch (local % 3)
    {
    case 0: r += ".x"; break;
    case 1: r += ".y"; break;
    case 2: r += ".z"; break;
    }
    return r;
}

void SpraySystem::render(const VectorXf& X) const
{
    Im3d::PushDrawState();
    Im3d::SetColor(1.0f, 1.0f, 1.0f);
    
    Im3d::BeginPoints();
    Im3d::SetSize(POINT_SIZE * 0.5f);
    
    for (auto i = 0u; i < m_max_particles; ++i)
    {
        if (lifetime(X, i) > 0.0f)
        {
            auto p = position(X, i);
            
            float dist = m_plane_normal.dot(p) + m_plane_d;
            if (dist < 0.0f)
            {
                Vector3f p_reflected = p - 2.0f * dist * m_plane_normal;
                Im3d::Vertex(p_reflected.x(), p_reflected.y(), p_reflected.z());
            }
            else
            {
                Im3d::Vertex(p.x(), p.y(), p.z());
            }
        }
    }
    
    Im3d::End();
    
    Im3d::BeginLines();
    Im3d::SetSize(LINE_WIDTH);
    Im3d::SetColor(0.3f, 0.3f, 0.3f);
    float plane_y = -m_plane_d;
    float size = 3.0f;
    for (int i = -5; i <= 5; ++i)
    {
        float offset = i * 0.5f;
        Im3d::Vertex(-size, plane_y, offset);
        Im3d::Vertex(size, plane_y, offset);
        Im3d::Vertex(offset, plane_y, -size);
        Im3d::Vertex(offset, plane_y, size);
    }
    Im3d::End();
    
    Im3d::PopDrawState();
}

