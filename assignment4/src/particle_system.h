#pragma once

using Eigen::VectorXf, Eigen::Map, Eigen::Vector2f, Eigen::Vector2i;

// Structure that represents a spring between points i1 and i2
// k is spring constant
// rlen is rest length
struct Spring
{
    Spring() {}
    Spring(unsigned index1, unsigned index2, float rest_length) :
        i1(index1), i2(index2), rlen(rest_length) {}
    unsigned i1, i2;
    float rlen;
};

// Base class for all particle systems
class ParticleSystem
{
public:
    virtual					~ParticleSystem() {};
    virtual VectorXf		evalF(const VectorXf& X) const = 0;

    // Get/set current state
    const VectorXf&			state() const { return m_current_state; }
    void					set_state(const VectorXf& s) { m_current_state = s; }

    // Render system as points and lines using Im3d.
    virtual void			render(const VectorXf& X) const = 0;

    // Use ImGui to enable user to change relevant parameters of the system.
    // Does not have to be overloaded; default implementation here does nothing.
    virtual void			imgui_interface(AppState& state) {}

    // This is a helper for debugging and creating visualizations of the phase space.
    // Takes an index into the state vector and returns a human-readable name for it.
    // Has been implemented already for you. See the subclasses for details.
    virtual string			dimension_name(unsigned) const = 0;

protected:
    VectorXf				m_current_state;
};


// ----------------------------------------------------------------------------
// The first simple 2D system that moves a point along a circle
class SimpleSystem : public ParticleSystem
{
public:
    VectorXf				evalF(const VectorXf& X) const override;

    void					reset();
    void					render(const VectorXf& X) const override;
    string					dimension_name(unsigned d) const override;

private:
    float					m_radius = 0.5f;
};

// ----------------------------------------------------------------------------
class SpringSystem : public ParticleSystem
{
public:
    VectorXf				evalF(const VectorXf&) const override;

    // Helper functions to read and write the 2D positions and velocities in state vectors.
    // The Map that is returned acts pretty much like a Vector2f, but its contents are stored in a particular
    // location in the longer state vector. See Eigen's documentation for details.
    static auto				position(VectorXf& X, int idx)				{ return Map<Vector2f>(&X(idx * 4)); }
    static auto				position(const VectorXf& X, int idx)		{ return Map<const Vector2f>(&X(idx * 4)); }
    static auto				velocity(VectorXf& X, int idx)				{ return Map<Vector2f>(&X(idx * 4 + 2)); }
    static auto				velocity(const VectorXf& X, int idx)		{ return Map<const Vector2f>(&X(idx * 4 + 2)); }

    void					reset(float spring_k, float drag);
    void					render(const VectorXf& X) const override;
    string					dimension_name(unsigned d) const override;

    void					imgui_interface(AppState& state) override;

private:
    Spring					m_spring;
    float					m_spring_k;
    float                   m_drag_k;
};

// ----------------------------------------------------------------------------
class MultiPendulumSystem : public ParticleSystem
{
public:

    VectorXf				evalF(const VectorXf&) const override;

    // Helper functions to access the 2D positions and velocities in state vectors.
    static auto				position(VectorXf& X, int idx)          { return Map<Vector2f>(&X(idx * 4)); }
    static auto				position(const VectorXf& X, int idx)    { return Map<const Vector2f>(&X(idx * 4)); }
    static auto				velocity(VectorXf& X, int idx)          { return Map<Vector2f>(&X(idx * 4 + 2)); }
    static auto				velocity(const VectorXf& X, int idx)    { return Map<const Vector2f>(&X(idx * 4 + 2)); }

    void					reset(unsigned n, float spring_k, float drag);
    void					render(const VectorXf& X) const override;
    string					dimension_name(unsigned d) const override;
    void					imgui_interface(AppState& state) override;

private:
    unsigned				m_segments;
    vector<Spring>			m_springs;
    float					m_spring_k;
    float					m_drag_k;
};

// ----------------------------------------------------------------------------
class ClothSystem : public ParticleSystem
{
public:

    VectorXf                evalF(const VectorXf&) const override;

    // Helper functions to access the 3D positions and velocities in state vectors.
    static auto             position(VectorXf& X, int idx)          { return Map<Vector3f>(&X(idx * 6)); }
    static auto             position(const VectorXf& X, int idx)    { return Map<const Vector3f>(&X(idx * 6)); }
    static auto             velocity(VectorXf& X, int idx)          { return Map<Vector3f>(&X(idx * 6 + 3)); }
    static auto             velocity(const VectorXf& X, int idx)    { return Map<const Vector3f>(&X(idx * 6 + 3)); }

    void					reset(unsigned size_x, unsigned size_y, float spring_k, float drag);
    void					render(const VectorXf& X) const override;
    string					dimension_name(unsigned d) const override;
    void					imgui_interface(AppState& state) override;

private:
    unsigned				m_width, m_height;
    vector<Spring>			m_springs;
    float					m_spring_k;
    float					m_drag_k;
};

// ----------------------------------------------------------------------------
// EXTRA: Spray/waterfall particle system
class SpraySystem : public ParticleSystem
{
public:
    VectorXf                evalF(const VectorXf&) const override;

    // Helper functions to access the 3D positions, velocities, and lifetimes
    static auto             position(VectorXf& X, int idx)          { return Map<Vector3f>(&X(idx * 7)); }
    static auto             position(const VectorXf& X, int idx)    { return Map<const Vector3f>(&X(idx * 7)); }
    static auto             velocity(VectorXf& X, int idx)          { return Map<Vector3f>(&X(idx * 7 + 3)); }
    static auto             velocity(const VectorXf& X, int idx)    { return Map<const Vector3f>(&X(idx * 7 + 3)); }
    static float&           lifetime(VectorXf& X, int idx)          { return X(idx * 7 + 6); }
    static float            lifetime(const VectorXf& X, int idx)    { return X(idx * 7 + 6); }

    void					reset(unsigned max_particles);
    void					render(const VectorXf& X) const override;
    string					dimension_name(unsigned d) const override;
    void					imgui_interface(AppState& state) override;
    
    void                    update_particles(float dt);
    void                    handle_collisions();

private:
    unsigned				m_max_particles;
    float                   m_spawn_rate = 50.0f;  // particles per second
    float                   m_spawn_accumulator = 0.0f;
    float                   m_particle_lifetime = 3.0f;
    Vector3f                m_spray_origin = Vector3f(0, 0.2f, 0);
    Vector3f                m_spray_direction = Vector3f(0, 1.0f, 0);
    float                   m_spray_speed = 2.0f;
    float                   m_spray_spread = 0.3f;
    Vector3f                m_plane_normal = Vector3f(0, 1.0f, 0);
    float                   m_plane_d = -0.5f;  // plane equation: dot(normal, p) + d = 0, plane at y=0.5
    float                   m_bounce_damping = 0.7f;
};
