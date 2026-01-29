#include "app.h"

#include <fmt/core.h>

#include <fstream>
#include <sstream>
#include <iostream>
#include <filesystem>
#include <numeric>
#include <map>
#include "im3d.h"
#include "im3d_math.h"
#include "implot.h"

#include "integrators.h"

#ifndef CS3100_TTF_PATH
#define CS3100_TTF_PATH "roboto_mono.ttf"
#endif

//------------------------------------------------------------------------

// defined in im3d_opengl33.cpp
bool Im3d_Init();
void Im3d_NewFrame(GLFWwindow* window,
    int width,
    int height,
    const Matrix4f& world_to_view,
    const Matrix4f& view_to_clip,
    float dt,
    float mousex,
    float mousey);
void Im3d_EndFrame();
namespace Im3d
{
    inline void Vertex(const Vector3f& v) { Im3d::Vertex(v(0), v(1), v(2)); }
    inline void Vertex(const Vector4f& v) { Im3d::Vertex(v(0), v(1), v(2), v(3)); }
    const char* GetGlEnumString(GLenum _enum);
}
#define glAssert(call) \
        do { \
            (call); \
            GLenum err = glGetError(); \
            if (err != GL_NO_ERROR) { \
                fail(fmt::format("glAssert failed: {}, {}, {}, {}", #call, __FILE__, __LINE__, Im3d::GetGlEnumString(err))); \
            } \
        } while (0)

//------------------------------------------------------------------------


namespace {

    enum VertexShaderAttributeLocations
    {
        ATTRIB_POSITION = 0,
        ATTRIB_NORMAL = 1
    };

} // namespace

App::App(void)
{
    if (static_instance != nullptr)
        fail("Attempting to create a second instance of App!");

    static_instance = this;
}
App::~App()
{
    static_instance = nullptr;
}

void App::run(const filesystem::path savePNGAndTerminate)
{
    // Warn about cwd problems
    std::filesystem::path cwd = std::filesystem::current_path();
    if (!std::filesystem::is_directory(cwd / "assets")) {
        std::cout << fmt::format("Current working directory \"{}\" does not contain an \"assets\" folder.\n", cwd.string())
            << "Make sure the executable gets run relative to the project root.\n";
        return;
    }

    static_assert(std::is_standard_layout<Vertex>::value, "struct Vertex must be standard layout to use offsetof");

    // Initialize GLFW
    if (!glfwInit()) {
        fail("glfwInit() failed");
    }

    glfwSetErrorCallback(error_callback);

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_REFRESH_RATE, 0);
    if (!savePNGAndTerminate.empty())
        glfwWindowHint(GLFW_VISIBLE, 0);

    // Create a windowed mode window and its OpenGL context
    m_window = glfwCreateWindow(1920, 1080, "CS-C3100 Computer Graphics, Assignment 4", NULL, NULL);
    if (!m_window) {
        glfwTerminate();
        fail("glfwCreateWindow() failed");
    }

    // Make the window's context current
    glfwMakeContextCurrent(m_window);
    gladLoadGL(glfwGetProcAddress);
    glfwSwapInterval(0);

    // Initialize ImGui and ImPlot
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    m_io = &ImGui::GetIO();
    //m_io->ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
    //m_io->ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls
    m_io->IniFilename = nullptr;                                // Disable generation of imgui.ini for consistent behavior

    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(m_window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Keep track of previous callbacks for chaining
    default_key_callback = glfwSetKeyCallback(m_window, AppBase::key_callback);
    default_mouse_button_callback = glfwSetMouseButtonCallback(m_window, AppBase::mousebutton_callback);
    default_cursor_pos_callback = glfwSetCursorPosCallback(m_window, AppBase::cursorpos_callback);
    default_drop_callback = glfwSetDropCallback(m_window, AppBase::drop_callback);

    if (!Im3d_Init())
        fail("Error initializing Im3d!");

    initRendering();

    setUIScale(1.5f);

    vector<string> vecStatusMessages;

    const std::array<const char*, 4> integrator_ui_list = { "EULER (Z)", "TRAPEZOID (X)", "MIDPOINT (C)", "RK4 (V)" };
    const std::array<const char*, 4> integrator_names = { "euler", "trapezoid", "midpoint", "rk4" };
    const std::array<const char*, 5> system_ui_list = { "Simple (1)", "Spring (2)", "Multi-pendulum (3)", "Cloth (4)", "Spray (5)" };
    const std::array<const char*, 5> system_names = { "simple", "spring", "pendulum", "cloth", "spray" };
    resetSystem(m_state);

    // MAIN LOOP
    while (!glfwWindowShouldClose(m_window))
    {
        vecStatusMessages.clear();

        glfwPollEvents();

        // Rebuild font atlas if necessary
        if (m_font_atlas_dirty)
        {
            m_io->Fonts->Build();
            ImGui_ImplOpenGL3_DestroyFontsTexture();
            ImGui_ImplOpenGL3_CreateFontsTexture();
            m_font_atlas_dirty = false;
        }

        // Start ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();


        step(m_state);

        int width, height;
        glfwGetFramebufferSize(m_window, &width, &height);
        render(m_state, width, height, vecStatusMessages);

        if(!m_paused)
            m_state.target_step += m_steps_per_update;

        // check if we are to grab the pixels to a file and terminate
        if (!savePNGAndTerminate.empty())
        {
            auto tmp = takeScreenShot();
            tmp->exportPNG(savePNGAndTerminate);
            break;
        }


        // Begin GUI window
        if (ImGui::Begin("Controls", 0, ImGuiWindowFlags_AlwaysAutoResize))
        {
            int selected_system = std::distance(begin(system_names), std::find(begin(system_names), end(system_names), m_state.particle_system));
            if (ImGui::Combo("System", &selected_system, system_ui_list.data(), system_ui_list.size()))
            {
                m_state.particle_system = system_names[selected_system];
                m_state.target_step = 0;
                resetSystem(m_state);
            }

            // add the current particle system's UI elements
            getSystem()->imgui_interface(m_state);

            if (m_state.particle_system == "cloth")
                ImGui::Checkbox("Shading", &m_state.shading);

            int selected_integrator = std::distance(begin(integrator_names), std::find(begin(integrator_names), end(integrator_names), m_state.integrator));
            if (ImGui::Combo("Integrator", &selected_integrator, integrator_ui_list.data(), integrator_ui_list.size()))
                m_state.integrator = integrator_names[selected_integrator];
            
            int stepsize_log10 = std::roundl(log10(double(m_state.step_size)));
            if (ImGui::SliderInt("Step size (dt)", &stepsize_log10, -10, 0, fmt::format("{:.1e}", pow(10.0, stepsize_log10)).c_str()))
                m_state.step_size = float(pow(10.0, stepsize_log10));

            int steps_per_update_log2 = std::roundl(log2(double(m_steps_per_update)));
            if (ImGui::SliderInt("Steps per update", &steps_per_update_log2, 0, 8, fmt::format("{}", 1 << steps_per_update_log2).c_str()))
                m_steps_per_update = 1 << steps_per_update_log2;


            ImGui::Checkbox("Pause simulation (Space)", &m_paused);

            if (ImGui::Button("Reset system (R)")) {
                m_state.target_step = 0;
                resetSystem(m_state);
            }

            // This is for interactive visualization of the dimensions in the phase space.
            // Experimental and not fully thought through.
            if (ImGui::TreeNodeEx("Phase portrait"))
            {
                ParticleSystem* ps = getSystem();
                size_t n = ps->state().size();

                // make sure the plot dimensions are legal
                int dims[2] = { 0, 1 };
                if (dims[0] > n || dims[1] > n)
                {
                    dims[0] = 0;
                    dims[1] = 1;
                }

                // allow the user to change the dimensions
                ImGui::SliderInt2("Dimensions", dims, 0, n);

                if (ImPlot::BeginPlot("Phase portrait", ImVec2(-1,0), ImPlotFlags_Equal))
                {
                    const int num_states = 4096;
                    static vector<VectorXf> past_states;
                    static size_t current_entry = 0;
                    if (past_states.size() == 0 || past_states[0].size() != ps->state().size())
                        past_states.assign(num_states, VectorXf(ps->state()));
                    past_states[current_entry] = ps->state();
                    auto newest_entry = current_entry;
                    current_entry = (current_entry + 1) % past_states.size();

                    static std::array<float, num_states> x, y;
                    for (size_t i = 0; i < num_states; ++i)
                    {
                        x[i] = past_states[i](dims[0]);
                        y[i] = past_states[i](dims[1]);
                    }
                    ImPlot::SetupAxes(ps->dimension_name(dims[0]).c_str(), ps->dimension_name(dims[1]).c_str());
                    if (current_entry > newest_entry)
                        ImPlot::PlotLine("Orbit", &x[current_entry], &y[current_entry], num_states - current_entry);
                    ImPlot::PlotLine("Orbit", x.data(), y.data(), current_entry);
                    ImPlot::PlotScatter("Current", &x[newest_entry], &y[newest_entry], 1);
                    ImPlot::EndPlot();
                }
                vecStatusMessages.push_back("Use mouse drag & wheel to navigate plot");
                ImGui::TreePop();
            }

            // Draw the status messages in the current list
            // Note that you can add them from inside render(...)
            vecStatusMessages.push_back(fmt::format("Application average {:.3f} ms/frame ({:.1f} FPS)", 1000.0f / m_io->Framerate, m_io->Framerate));
            vecStatusMessages.push_back("Home/End and mouse drag rotate camera");
            for (const string& msg : vecStatusMessages)
                ImGui::Text("%s", msg.c_str());
        } // Begin("Controls")

        // end the GUI window (note: End() is always supposed to be called, regardless of what Begin(...) returned!)
        ImGui::End();

        // This creates the command buffer that is rendered below after our own drawing stuff
        ImGui::Render();

        // ..and this actually draws it using OpenGL
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        // This shows the image that was just rendered in the window.
        glfwSwapBuffers(m_window);
    }

    // Cleanup
    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImPlot::DestroyContext();
    ImGui::DestroyContext();

    glfwDestroyWindow(m_window);
    glfwTerminate();
}

void App::step(const AppState& state) const
{
    while(m_current_step < state.target_step) {
        // For spray system, update particle spawning
        if (m_state.particle_system == "spray")
            m_systems.spray.update_particles(m_state.step_size);
        
        if(m_state.integrator == "euler")
            stepSystem(*getSystem(), eulerStep, m_state.step_size);
        else if(m_state.integrator == "trapezoid")
            stepSystem(*getSystem(), trapezoidStep, m_state.step_size);
        else if(m_state.integrator == "midpoint")
            stepSystem(*getSystem(), midpointStep, m_state.step_size);
        else if(m_state.integrator == "rk4")
            stepSystem(*getSystem(), rk4Step, m_state.step_size);
        else
            assert(false && " invalid integrator type");
        
        // For spray system, handle collisions after integration
        if (m_state.particle_system == "spray")
            m_systems.spray.handle_collisions();
        
        m_current_step ++;
    }
}

void App::initRendering()
{
    glGenBuffers(1, &m_gl.vertex_buffer);
    glBindBuffer(GL_ARRAY_BUFFER, m_gl.vertex_buffer);

    // Mesh rendering setup
    glGenVertexArrays(1, &m_gl.mesh_vao);
    glBindVertexArray(m_gl.mesh_vao);
    glEnableVertexAttribArray(ATTRIB_POSITION);
    glVertexAttribPointer(ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)0);
    glEnableVertexAttribArray(ATTRIB_NORMAL);
    glVertexAttribPointer(ATTRIB_NORMAL, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)offsetof(Vertex, normal));

    // Point and line rendering setup
    glGenVertexArrays(1, &m_gl.point_vao);
    glBindVertexArray(m_gl.point_vao);
    glEnableVertexAttribArray(ATTRIB_POSITION);
    glVertexAttribPointer(ATTRIB_POSITION, 3, GL_FLOAT, GL_FALSE, sizeof(Vector3f), (GLvoid*)0);
    glBindVertexArray(0);

    auto shader_program = new ShaderProgram(
        "#version 330\n"
        FW_GL_SHADER_SOURCE(
            layout(location = 0) in vec4 aPosition;
    layout(location = 1) in vec3 aNormal;

    out vec4 vColor;

    uniform mat4 uWorldToClip;

    const vec3 directionToLight = normalize(vec3(0.5, 0.3, 0.6));

    void main()
    {
        float clampedCosine = clamp(dot(aNormal, directionToLight), 0.0, 1.0);
        vec3 litColor = vec3(clampedCosine);
        gl_Position = uWorldToClip * aPosition;
        vColor = vec4(litColor, 1);
    }
    ),
        "#version 330\n"
        FW_GL_SHADER_SOURCE(
            in vec4 vColor;
    out vec4 fColor;
    void main()
    {
        fColor = vColor;
    }
    ));

    // Get the IDs of the shader program and its uniform input locations from OpenGL.
    m_gl.shader_program = shader_program->getHandle();
    m_gl.world_to_clip_uniform = glGetUniformLocation(m_gl.shader_program, "uWorldToClip");
}

void App::render(const AppState& state, int window_width, int window_height, vector<string>& vecStatusMessages) const
{

    // Clear screen.
    glClearColor(0.3f, 0.3f, 0.3f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Tell OpenGL the size of the draw surface.
    glViewport(0, 0, window_width, window_height);

    // Enable depth testing.
    glEnable(GL_DEPTH_TEST);

    // Our camera orbits around origin at a fixed distance.
    static const float cameraDistance = 2.1f;
    Matrix4f C = Matrix4f::Identity();
    Matrix3f rot = Matrix3f(AngleAxis<float>(-state.camera_angle, Vector3f(0, 1, 0)));
    C.block(0, 0, 3, 3) = rot;
    C.col(3) = Vector4f(0, 0, cameraDistance, 1);

    // Simple perspective.
    static const float fNear = 0.1f, fFar = 4.0f;
    float fAspect = float(window_width) / window_height;
    Matrix4f P{
        { 1.0f,    0.0f,                            0.0f,                               0.0f },
        { 0.0f, fAspect,                            0.0f,                               0.0f },
        { 0.0f,    0.0f, (fFar + fNear) / (fFar - fNear), -2 * fFar * fNear / (fFar - fNear) },
        { 0.0f,    0.0f,                            1.0f,                               0.0f }
    };

    Matrix4f worldToClip = P * C;

    double mousex, mousey;
    glfwGetCursorPos(m_window, &mousex, &mousey);
    Im3d_NewFrame(m_window, window_width, window_height, C, P, 0.01f, mousex, mousey);

    if (state.particle_system != "cloth" || !state.shading)
        getSystem()->render(getSystem()->state());

    if (state.particle_system == "cloth" && state.shading) {
        // EXTRA: Render cloth surface.

    }

    // Undo our bindings.
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
    glUseProgram(0);

    Im3d_EndFrame();
}

void App::handleDrop(GLFWwindow* window, int count, const char** paths) {}
void App::handleKeypress(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (action == GLFW_PRESS || action == GLFW_REPEAT)
    {
        static const float rot_incr = 1.5;

        if (key == GLFW_KEY_HOME)
            m_state.camera_angle -= 0.05 * EIGEN_PI;
        else if (key == GLFW_KEY_END)
            m_state.camera_angle += 0.05 * EIGEN_PI;
        else if (key == GLFW_KEY_R) {
            m_state.target_step = 0;
            resetSystem(m_state);
        }
        else if (key == GLFW_KEY_SPACE)
            m_paused = !m_paused;
        else if (key == GLFW_KEY_1)
        {
            AppState state;
            state.particle_system = "simple";
            resetSystem(state);
        }
        else if (key == GLFW_KEY_2)
        {
            AppState state;
            state.particle_system = "spring";
            resetSystem(state);
        }
        else if (key == GLFW_KEY_3)
        {
            AppState state;
            state.particle_system = "pendulum";
            resetSystem(state);
        }
        else if (key == GLFW_KEY_4)
        {
            AppState state;
            state.particle_system = "cloth";
            resetSystem(state);
        }
        else if (key == GLFW_KEY_5)
        {
            AppState state;
            state.particle_system = "spray";
            resetSystem(state);
        }
        else if (key == GLFW_KEY_Z)
            m_state.integrator = "euler";
        else if (key == GLFW_KEY_X)
            m_state.integrator = "trapezoid";
        else if (key == GLFW_KEY_C)
            m_state.integrator = "midpoint";
        else if (key == GLFW_KEY_V)
            m_state.integrator = "rk4";

        else if (key == GLFW_KEY_O)
            decreaseUIScale();
        else if (key == GLFW_KEY_P)
            increaseUIScale();

        else if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12)
        {
            bool bShift = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
            bool bCtrl = glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS;
            bool bAlt = glfwGetKey(window, GLFW_KEY_LEFT_ALT) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS;
            unsigned int slot = key - GLFW_KEY_F1 + 1;
            filesystem::path state_path = filesystem::path("saved_states");
            if (!bShift && !bCtrl && !bAlt) {        // no modifiers -> load
                m_state.load(state_path / fmt::format("state_{:02d}.json", slot));
                resetSystem(m_state);
                m_paused = true;
            }
            else if (bShift && !bCtrl && !bAlt)     // just shift -> save
                m_state.save(state_path / fmt::format("state_{:02d}.json", slot));
            else if (!bShift && bCtrl && !bAlt) {    // just ctrl -> load reference
                m_state.load(state_path / fmt::format("reference_state_{:02d}.json", slot));
                resetSystem(m_state);
                m_paused = true;
            }

        }
    }
}

void App::handleMouseButton(GLFWwindow* window, int button, int action, int mods)
{
    if (action == GLFW_PRESS)
    {
    }
    else if (action == GLFW_RELEASE)
    {
    }
}

void App::handleMouseMovement(GLFWwindow* window, double xpos, double ypos)
{
    // if the user is interacting with an Im3d gizmo, don't do anything else
    if (Im3d::GetContext().m_activeId != 0)
        return;

    static double old_x_pos = 0.0, old_y_pos = 0.0;

    if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS)
        m_state.camera_angle += 0.01f * (xpos - old_x_pos);

    old_x_pos = xpos;
    old_y_pos = ypos;
}

ParticleSystem* App::getSystem() const {
    if(m_state.particle_system == "simple")
        return &m_systems.simple;
    else if (m_state.particle_system == "spring")
        return &m_systems.spring;
    else if (m_state.particle_system == "pendulum")
        return &m_systems.pendulum;
    else if (m_state.particle_system == "cloth")
        return &m_systems.cloth;
    else if (m_state.particle_system == "spray")
        return &m_systems.spray;
    else {
        assert(false && "invalid system type");
        return nullptr;
    }
}

void App::resetSystem(AppState state) {
    m_current_step = 0;
    m_state = state;
    if (m_state.particle_system == "simple")
        m_systems.simple.reset();
    else if (m_state.particle_system == "spring")
        m_systems.spring.reset(m_state.spring_k, m_state.spring_drag_k);
    else if (m_state.particle_system == "pendulum")
        m_systems.pendulum.reset(m_state.pendulum_length, m_state.pendulum_spring_k, m_state.pendulum_drag_k);
    else if (m_state.particle_system == "cloth")
        m_systems.cloth.reset(m_state.cloth_width, m_state.cloth_height, m_state.cloth_spring_k, m_state.cloth_drag_k);
    else if (m_state.particle_system == "spray")
        m_systems.spray.reset(500);
    else
        assert(false && "invalid system type");
}
