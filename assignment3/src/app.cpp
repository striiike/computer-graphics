#include "app.h"
#include "Utils.h"

#include <fmt/core.h>

#include <fstream>
#include <sstream>
#include <iostream>
#include <filesystem>
#include <numeric>
#include <map>
#include <array>
#include <regex>

using namespace std::filesystem; 
using std::cerr, std::cout, std::map, std::array;

#include "im3d.h"
#include "im3d_math.h"

#ifndef CS3100_TTF_PATH
#define CS3100_TTF_PATH "roboto_mono.ttf"
#endif



//------------------------------------------------------------------------
// Static data members

// Note: static_instance is now inherited from AppBase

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

App::App(void)
{
    if (static_instance != nullptr)
        fail("Attempting to create a second instance of App!");

    static_instance = this;
}

//------------------------------------------------------------------------

App::~App()
{
    static_instance = nullptr;
}

//------------------------------------------------------------------------

void App::run(const filesystem::path savePNGAndTerminate)
{
    // Warn about cwd problems
    std::filesystem::path cwd = std::filesystem::current_path();
    if (!std::filesystem::is_directory(cwd / "assets")) {
        std::cout << fmt::format("Current working directory \"{}\" does not contain an \"assets\" folder.\n", cwd.string())
            << "Make sure the executable gets run relative to the project root.\n";
        return;
    }

    static_assert(std::is_standard_layout<VertexPNC>::value, "Vertex must be standard layout to use offsetof");
    static_assert(std::is_standard_layout<WeightedVertex>::value, "WeightedVertex must be standard layout to use offsetof");

    // Initialize GLFW
    if (!glfwInit()) {
        fail("glfwInit() failed");
    }

    glfwSetErrorCallback(AppBase::error_callback);

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_REFRESH_RATE, 0);
    if (!savePNGAndTerminate.empty())
        glfwWindowHint(GLFW_VISIBLE, 0);

    int window_width = 1920;
    int window_height = 1080;

#ifdef __APPLE__
    // On macOS, adjust for monitor content scale to handle Retina displays properly
    // when we're saving the screenshot. Otherwise our frame buffer will not actually be 1920x1080.
    if (!savePNGAndTerminate.empty()) {
        GLFWmonitor* primary_monitor = glfwGetPrimaryMonitor();
        if (primary_monitor) {
            float xscale, yscale;
            glfwGetMonitorContentScale(primary_monitor, &xscale, &yscale);
            window_width = int(window_width / xscale);
            window_height = int(window_height / yscale);
        }
    }
#endif

    // Create a windowed mode window and its OpenGL context
    m_window = glfwCreateWindow(window_width, window_height, "CS-C3100 Computer Graphics, Assignment 3", NULL, NULL);
    if (!m_window) {
        glfwTerminate();
        fail("glfwCreateWindow() failed");
    }

    // Make the window's context current
    glfwMakeContextCurrent(m_window);
    gladLoadGL(glfwGetProcAddress);
    glfwSwapInterval(0);

    if (glfwExtensionSupported("GL_KHR_debug")) {
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(gl_debug_callback, nullptr);
    }

    // Initialize ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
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

    {
        static const Vector3f distinct_colors[6] = {
            Vector3f(0, 0, 1), Vector3f(0, 1, 0), Vector3f(0, 1, 1),
            Vector3f(1, 0, 0), Vector3f(1, 0, 1), Vector3f(1, 1, 0) };
        for (auto i = 0u; i < 100; ++i)
            m_joint_colors.push_back(distinct_colors[i % 6]);
    }

    int current_model = 0;
    // If you want to include other BVH files, you can insert their paths here.
    // REMEMBER to include them in your assets/ directory in your submission if
    // you plan to show them to us!
    static std::array<const char*, 2> model_list = { "assets/characters/mocapguy.bvh",
                                                     "assets/characters/lafan1/dance1_subject1.bvh" };

    // generate vertex buffer objects, load shaders, etc.
    initRendering();

    // also loads corresponding font
    setUIScale(1.5f);

    vector<string> vecStatusMessages;

    // MAIN LOOP
    while (!glfwWindowShouldClose(m_window))
    {
        // This vector holds the strings that are printed out.
        // It's also passed to render(...) so you can output
        // your own debug information from there if you like.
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

        // First, render our own 3D scene using OpenGL
        int width, height;
        glfwGetFramebufferSize(m_window, &width, &height);
        render(m_state, width, height, vecStatusMessages);

        // check if we are to grab the pixels to a file and terminate
        if (!savePNGAndTerminate.empty())
        {
            auto tmp = takeScreenShot();
            tmp->exportPNG(savePNGAndTerminate);
            break;
        }

        // Begin GUI window
        ImGui::Begin("Controls", 0, ImGuiWindowFlags_AlwaysAutoResize);

        if (ImGui::Combo("Model", &current_model, model_list.data(), model_list.size())) {
            m_state.character_filename = model_list[current_model];
            m_state.animation_current_time = .0;
        }

        ImGui::Separator();
        ImGui::Text("Draw mode");
        if (ImGui::RadioButton("Skeleton (1)", m_state.draw_mode == "skeleton"))
            m_state.draw_mode = "skeleton";
        if (ImGui::RadioButton("Skeleton, only R1 (2)", m_state.draw_mode == "skeleton_r1"))
            m_state.draw_mode = "skeleton_r1";
        if (ImGui::RadioButton("Skeleton, only R1 & R2 (3)", m_state.draw_mode == "skeleton_r2"))
            m_state.draw_mode = "skeleton_r2";
        if (ImGui::RadioButton("CPU SSD (4)", m_state.draw_mode == "ssd_cpu") && m_weighted_vertices.size() > 0)
            m_state.draw_mode = "ssd_cpu";
        if (ImGui::RadioButton("GPU SSD (5)", m_state.draw_mode == "ssd_gpu") && m_weighted_vertices.size() > 0)
            m_state.draw_mode = "ssd_gpu";
        ImGui::Separator();

        if (m_state.draw_mode.rfind("skeleton", 0) == 0)
            ImGui::Checkbox("Draw joint frames", &m_state.draw_joint_frames);
        else
        {
            ImGui::Checkbox("Shading (S)", &m_state.shading_toggle);
            ImGui::Checkbox("Inverse Transpose Normals (N)", &m_state.inverse_transpose_normals);
        }

        ImGui::Checkbox("Animate (SPACE)", &m_state.animation_mode);

        // check if we need to update the joint angles & update animation time if running
        if (ImGui::SliderFloat("Animation time",
            &m_state.animation_current_time,
            0.0f,
            (m_skel.getNumAnimationFrames()-1) * m_skel.getAnimationFrameTime())
            || m_state.animation_mode)
        {
            if (m_state.animation_mode)
            {
                m_state.animation_current_time += m_io->DeltaTime * powf(2.0f, m_state.animation_speed_exponent);
                m_state.animation_current_time = fmod(m_state.animation_current_time, (m_skel.getNumAnimationFrames() - 1) * m_skel.getAnimationFrameTime());
            }
        }

        {
            string pbs_format;
            if (m_state.animation_speed_exponent >= 0)
                pbs_format = fmt::format("{}x", int(pow(2.0, m_state.animation_speed_exponent)));
            else
                pbs_format = fmt::format("1/{}x", int(pow(2.0, -m_state.animation_speed_exponent)));

            ImGui::SliderInt("Playback speed", &m_state.animation_speed_exponent, -4, 4, pbs_format.c_str());
        }

        if (ImGui::Button("Reload shaders"))
            initRendering();
            
        if (ImGui::Button("Take screenshot")
           )
        {
            auto tmp = takeScreenShot();
            auto png_path = filesystem::current_path() / "debug.png";
            tmp->exportPNG(png_path);
            std::cerr << "Wrote screenshot to " << png_path << "\n";
        }

        ImGui::Text("Use function keys F1..F12 to load pre-saved states,");
        ImGui::Text("    Shift-F1..F12 for saving state snapshots, and");
        ImGui::Text("    Ctrl-F1..F12 for loading reference states.");
        ImGui::Text("Use F5 or Shift-R to hot-reload shaders for live editing.");

        // IK Controls
        ImGui::Separator();
        ImGui::Text("Inverse Kinematics (IK)");
        ImGui::Checkbox("IK Mode (Ctrl+I)", &m_state.ik_mode);
        if (m_state.ik_mode) {
            ImGui::SliderFloat("Damping", &m_state.ik_damping, 0.001f, 1.0f, "%.3f", ImGuiSliderFlags_Logarithmic);
            ImGui::SliderInt("Max Iterations", &m_state.ik_max_iterations, 1, 100);
            if (m_ik_active_joint >= 0) {
                ImGui::Text("Active Joint: %d", m_ik_active_joint);
                ImGui::Text("Target: (%.2f, %.2f, %.2f)", m_ik_target.x(), m_ik_target.y(), m_ik_target.z());
            } else {
                ImGui::Text("Click on a joint to select");
            }
            ImGui::Text("Right-click drag: XY plane");
            ImGui::Text("Middle-click drag: Z axis");
        }

        // Custom Animation Controls
        ImGui::Separator();
        ImGui::Text("Custom Animation (Keyframes)");
        ImGui::Checkbox("Play Custom Animation", &m_state.custom_animation_mode);
        
            if (ImGui::SliderFloat("Custom Time", &m_state.custom_animation_time, 0.0f, 10.0f)) {
                if (m_state.custom_animation_mode) {
                    applyCustomAnimation(m_state.custom_animation_time);
                }
            }
            // Advance custom animation time if playing
            if (m_state.custom_animation_mode && m_custom_keyframes.size() > 1) {
                float max_time = m_custom_keyframes.back().time;
                m_state.custom_animation_time += m_io->DeltaTime * powf(2.0f, m_state.animation_speed_exponent);
                if (m_state.custom_animation_time > max_time) {
                    m_state.custom_animation_time = 0.0f;
                }
                applyCustomAnimation(m_state.custom_animation_time);
            }
        
        if (ImGui::Button("Capture Keyframe")) {
            captureKeyframe();
        }
        ImGui::SameLine();
        if (ImGui::Button("Clear All")) {
            clearKeyframes();
        }
        
        // Show keyframe list
        ImGui::Text("Keyframes: %d", (int)m_custom_keyframes.size());
        if (m_custom_keyframes.size() > 0) {
            ImGui::BeginChild("KeyframeList", ImVec2(0, 100), true);
            for (int i = 0; i < (int)m_custom_keyframes.size(); ++i) {
                ImGui::PushID(i);
                ImGui::Text("%.2fs", m_custom_keyframes[i].time);
                ImGui::SameLine();
                if (ImGui::SmallButton("Delete")) {
                    deleteKeyframe(i);
                }
                ImGui::SameLine();
                if (ImGui::SmallButton("Go")) {
                    m_state.custom_animation_time = m_custom_keyframes[i].time;
                    applyCustomAnimation(m_state.custom_animation_time);
                }
                ImGui::PopID();
            }
            ImGui::EndChild();
        }

        // Draw the status messages in the current list
        // Note that you can add them from inside render(...)
        vecStatusMessages.push_back(fmt::format("Application average {:.3f} ms/frame ({:.1f} FPS)", 1000.0f / m_io->Framerate, m_io->Framerate));
        for (const string& msg : vecStatusMessages)
            ImGui::Text("%s", msg.c_str());

        // end the GUI window
        ImGui::End();

        // This creates the command buffer that is rendered below after our own drawing stuff
        ImGui::Render();

        // ..and this actually draws it using OpenGL
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        // This shows the image that was just rendered in the window.
        glfwSwapBuffers(m_window);
    }

    // Cleanup

    m_simple_shader_program.reset();
    m_ssd_shader_program.reset();

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(m_window);
    glfwTerminate();
}

//------------------------------------------------------------------------

void App::initRendering()
{
    // are we doing this for the first time at program startup?
    // if yes, errors are fatal. Otherwise try to fail gracefully without crashing.
    bool bFirstTime = m_gl.simple_vao == 0;
    
    if (bFirstTime) {
        // Create vertex attribute objects and buffers for vertex data.
        glAssert(glGenVertexArrays(1, &m_gl.simple_vao));
        glAssert(glGenVertexArrays(1, &m_gl.ssd_vao));
        glAssert(glGenBuffers(1, &m_gl.simple_vertex_buffer));
        glAssert(glGenBuffers(1, &m_gl.ssd_vertex_buffer));
    }
    
    // Load shaders using assignment1-style infrastructure with graceful hot-reload
    if (!loadShaders(bFirstTime)) {
        return;  // Failed to reload shaders, keep using old ones
    }
    
    // Set up vertex attribute objects using dynamic binding (assignment1-style)
    setupSimpleVAO();
    setupSSDVAO();
    
    cout << "Shader reload successful!" << endl;
}

//------------------------------------------------------------------------

bool App::loadShaders(bool bFirstTime)
{
    // Load simple shader program for CPU SSD and skeleton rendering
    string simple_vertex_shader, simple_fragment_shader;
    try
    {
        simple_vertex_shader = loadTextFile("src/simple_vertex_shader.glsl");
        simple_fragment_shader = loadTextFile("src/simple_fragment_shader.glsl");
    }
    catch (std::runtime_error& e)
    {
        if (bFirstTime)
            fail(("Error loading simple shaders: " + string(e.what())).c_str());
        else
        {
            cerr << "Error loading simple shaders: " << e.what() << endl;
            return false;
        }
    }
    
    vector<string> vecErrors;
    auto tentative_simple_shader = compileAndLinkShaders(simple_vertex_shader, simple_fragment_shader, vecErrors, m_simple_vertex_input_mapping);
    if (!tentative_simple_shader) {
        string err = "Simple shader compilation failed:\n";
        for (auto& s : vecErrors)
            err += s + "\n";
        if (bFirstTime)
            fail(err.c_str());
        else
        {
            cerr << "Error compiling or linking simple shaders:" << endl << err << endl;
            return false;
        }
    }

    // Take ownership of newly compiled shader
    m_simple_shader_program.swap(tentative_simple_shader);
    
    vecErrors.clear();

    // YOUR CODE HERE (Extra for GPU skinning)
    // The starter code does not load or compile the GPU skinning shaders,
    // just makes a copy of the simple shader below.
    string ssd_vertex_shader = loadTextFile("src/ssd_vertex_shader_gpu.glsl");

    vector<string> preproc;
    preproc.push_back(string("#version 330 core"));
    preproc.push_back(string("#define WEIGHTS_PER_VERTEX ") + std::to_string(WEIGHTS_PER_VERTEX));

    auto tentative_ssd_shader = compileAndLinkShaders(ssd_vertex_shader, simple_fragment_shader, vecErrors, m_ssd_vertex_input_mapping, preproc);
    m_ssd_shader_program.swap(tentative_ssd_shader);

    return true;
}

//------------------------------------------------------------------------

void App::setupSimpleVAO()
{
    // Set up vertex attribute object for doing SSD on the CPU and skeleton rendering
    // Uses dynamic attribute binding from shader reflection (assignment1-style)
    glBindVertexArray(m_gl.simple_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_gl.simple_vertex_buffer);
    
    // Bind attributes dynamically using vertex input mapping
    if (m_simple_vertex_input_mapping.find("aPosition") != m_simple_vertex_input_mapping.end()) {
        GLuint pos_attrib = m_simple_vertex_input_mapping.at("aPosition");
        glEnableVertexAttribArray(pos_attrib);
        glVertexAttribPointer(pos_attrib, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNC), (GLvoid*) 0);
    }
    
    if (m_simple_vertex_input_mapping.find("aNormal") != m_simple_vertex_input_mapping.end()) {
        GLuint normal_attrib = m_simple_vertex_input_mapping.at("aNormal");
        glEnableVertexAttribArray(normal_attrib);
        glVertexAttribPointer(normal_attrib, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNC), (GLvoid*) offsetof(VertexPNC, normal));
    }
    
    if (m_simple_vertex_input_mapping.find("aColor") != m_simple_vertex_input_mapping.end()) {
        GLuint color_attrib = m_simple_vertex_input_mapping.at("aColor");
        glEnableVertexAttribArray(color_attrib);
        glVertexAttribPointer(color_attrib, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNC), (GLvoid*) offsetof(VertexPNC, color));
    }
    
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}

//------------------------------------------------------------------------

void App::setupSSDVAO()
{
    // Set up vertex attribute object for doing SSD on the GPU
    // Uses dynamic attribute binding from shader reflection
    glBindVertexArray(m_gl.ssd_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_gl.ssd_vertex_buffer);
    
    // Bind basic attributes (position, normal, color)
    if (m_ssd_vertex_input_mapping.find("aPosition") != m_ssd_vertex_input_mapping.end()) {
        GLuint pos_attrib = m_ssd_vertex_input_mapping.at("aPosition");
        glEnableVertexAttribArray(pos_attrib);
        glVertexAttribPointer(pos_attrib, 3, GL_FLOAT, GL_FALSE, sizeof(WeightedVertex), (GLvoid*) 0);
    }
    
    if (m_ssd_vertex_input_mapping.find("aNormal") != m_ssd_vertex_input_mapping.end()) {
        GLuint normal_attrib = m_ssd_vertex_input_mapping.at("aNormal");
        glEnableVertexAttribArray(normal_attrib);
        glVertexAttribPointer(normal_attrib, 3, GL_FLOAT, GL_FALSE, sizeof(WeightedVertex), (GLvoid*) offsetof(WeightedVertex, normal));
    }

    if (m_ssd_vertex_input_mapping.find("aColor") != m_ssd_vertex_input_mapping.end()) {
        GLuint color_attrib = m_ssd_vertex_input_mapping.at("aColor");
        glEnableVertexAttribArray(color_attrib);
        glVertexAttribPointer(color_attrib, 3, GL_FLOAT, GL_FALSE, sizeof(WeightedVertex), (GLvoid*) offsetof(WeightedVertex, color));
    }
    
    // YOUR CODE HERE (Extra for GPU skinning)
    // The starter code does not bind the vertices' joint index and weight attributes.
    // You need to add them here, just like above for the simple attributes.
    // Note that joints are integer attributes and need to be bound using glVertexAttribIPointer!
    int groups = (WEIGHTS_PER_VERTEX + 3) / 4; // ceil division
    for (int g = 0; g < groups; ++g) {
        std::string joints_name = std::string("aJoints[") + std::to_string(g) + "]";
        std::string weights_name = std::string("aWeights[") + std::to_string(g) + "]";

        int remaining = WEIGHTS_PER_VERTEX - g * 4;
        int compCount = remaining >= 4 ? 4 : remaining;

        // Bind joint indices (integer attributes)
        auto itj = m_ssd_vertex_input_mapping.find(joints_name);
        if (itj != m_ssd_vertex_input_mapping.end()) {
            GLuint joint_attrib = itj->second;
            glEnableVertexAttribArray(joint_attrib);
            // Offset in ints: g * 4 * sizeof(int)
            ptrdiff_t byteOffset = offsetof(WeightedVertex, joints) + (size_t)g * 4 * sizeof(int);
            glVertexAttribIPointer(joint_attrib, compCount, GL_INT, sizeof(WeightedVertex), (GLvoid*) byteOffset);
        }

        // Bind weights (floating-point attributes)
        auto itw = m_ssd_vertex_input_mapping.find(weights_name);
        if (itw != m_ssd_vertex_input_mapping.end()) {
            GLuint weight_attrib = itw->second;
            glEnableVertexAttribArray(weight_attrib);
            ptrdiff_t byteOffset = offsetof(WeightedVertex, weights) + (size_t)g * 4 * sizeof(float);
            glVertexAttribPointer(weight_attrib, compCount, GL_FLOAT, GL_FALSE, sizeof(WeightedVertex), (GLvoid*) byteOffset);
        }
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}

static float rayPointDistance(const Vector3f& ray_origin, const Vector3f& ray_dir, const Vector3f& point) {
    Vector3f v = point - ray_origin;
    float t = v.dot(ray_dir);
    t = std::max(0.0f, t);
    Vector3f closest = ray_origin + t * ray_dir;
    return (closest - point).norm();
}

static int pickJoint(const Skeleton& skeleton, const Vector3f& ray_origin, const Vector3f& ray_dir, float max_distance = 0.2f) {
    int closest_joint = -1;
    float min_distance = max_distance;
    
    for (unsigned int i = 0; i < skeleton.getNumJoints(); ++i) {
        Vector3f joint_pos = skeleton.getToWorldTransform(i).block<3, 1>(0, 3);
        float dist = rayPointDistance(ray_origin, ray_dir, joint_pos);
        if (dist < min_distance) {
            min_distance = dist;
            closest_joint = i;
        }
    }
    
    return closest_joint;
}

static void screenToRay(double screen_x, double screen_y, int window_width, int window_height,
                       const Matrix4f& view_to_world, const Matrix4f& clip_to_view,
                       Vector3f& ray_origin, Vector3f& ray_dir) {
    float ndc_x = (2.0f * screen_x) / window_width - 1.0f;
    float ndc_y = 1.0f - (2.0f * screen_y) / window_height;  // Flip Y
    
    Vector4f near_clip(ndc_x, ndc_y, -1.0f, 1.0f);
    Vector4f far_clip(ndc_x, ndc_y, 1.0f, 1.0f);
    
    Vector4f near_view = clip_to_view * near_clip;
    Vector4f far_view = clip_to_view * far_clip;
    near_view /= near_view.w();
    far_view /= far_view.w();
    
    Vector4f near_world = view_to_world * near_view;
    Vector4f far_world = view_to_world * far_view;
    
    ray_origin = near_world.head<3>();
    ray_dir = (far_world.head<3>() - near_world.head<3>()).normalized();
}


void App::render(const AppState& state, int window_width, int window_height, vector<string>& vecStatusMessages) const
{
    // TODO This block is dirty; no const correctness. Need a better design.
    {
        // Always update the skeleton transformations to clear any inconsistencies with
        // the debug flags.
        const_cast<Skeleton*>(&m_skel)->debugSetSkipR2(state.draw_mode == "skeleton_r1");
        if (m_skel.getNumJoints() > 0)
            const_cast<Skeleton*>(&m_skel)->updateToWorldTransforms();

        // Before rendering, we check if any cached objects need to be reloaded/recomputed.
        const_cast<App*>(this)->update_render_cache(state);
    }

    // The cached values are now up to date, and we can render the frame.
    auto& cache = m_rendererCache;

    // Clear screen
    glClearColor(0.3f, 0.3f, 0.3f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Enable depth testing
    glEnable(GL_DEPTH_TEST);

    // consider clockwise vertex ordering to be the "front"
    glFrontFace(GL_CW);

    // tell OpenGL the size of the surface we're drawing into
    glViewport(0, 0, window_width, window_height);

    // Set up transform matrices.
    // They will be fed to the shader program via uniform variables.

    // World space -> clip space transform: simple projection and camera.

    // Our camera orbits around (0, state.camera_height, 0) at state.camera_distance.
    Matrix4f C = Matrix4f::Identity();
    Matrix3f rot = Matrix3f(AngleAxis<float>(-state.camera_rotation, Vector3f(0, 1, 0)));
    C.block(0, 0, 3, 3) = rot;
    C.block(0, 3, 3, 1) = Vector3f(0, 0, state.camera_distance);
    Matrix4f T = Matrix4f::Identity();
    T.block(0, 3, 3, 1) = Vector3f(0.0f, -state.camera_height, 0.0f);
    float xangle = atan2f(state.camera_height - 1.0f, state.camera_distance);
    Matrix4f xrot;
    xrot << Matrix3f(AngleAxis<float>(-xangle, Vector3f(1, 0, 0))), Vector3f::Zero(), Eigen::RowVector4f(0, 0, 0, 1);
    C = xrot * C * T;

    static const float fNear = 0.1f, fFar = 15.0f;
    float fAspect = float(window_width) / window_height;
    Matrix4f P{
        { 1.0f,    0.0f,                            0.0f,                               0.0f },
        { 0.0f, fAspect,                            0.0f,                               0.0f },
        { 0.0f,    0.0f, (fFar + fNear) / (fFar - fNear), -2 * fFar * fNear / (fFar - fNear) },
        { 0.0f,    0.0f,                            1.0f,                               0.0f }
    };
    Matrix4f world_to_clip = P * C;

    // Cache camera matrices for IK mouse picking
    const_cast<App*>(this)->m_view_to_world = C.inverse();
    const_cast<App*>(this)->m_clip_to_view = P.inverse();
    const_cast<App*>(this)->m_last_window_width = window_width;
    const_cast<App*>(this)->m_last_window_height = window_height;

    double mousex, mousey;
    glfwGetCursorPos(m_window, &mousex, &mousey);
    Im3d_NewFrame(m_window, window_width, window_height, C, P, 0.01f, mousex, mousey);

    if (state.draw_mode.rfind("skeleton", 0) == 0)
    {
        // Draw the skeleton as a set of joint positions, connecting lines,
        // and local coordinate systems at each joint using Im3d's immediate
        // mode API for drawing lines, points, and other primitives.
        glUseProgram(0);
        renderSkeleton(state, vecStatusMessages);
    }
    else if (state.draw_mode == "ssd_cpu")
    {
        // Use cached skinned vertices (computed in update_render_cache when needed)
        const auto& skinned_vertices = cache.cached_skinned_vertices;

        glBindBuffer(GL_ARRAY_BUFFER, m_gl.simple_vertex_buffer);
        glBufferData(GL_ARRAY_BUFFER, sizeof(VertexPNC) * skinned_vertices.size(), skinned_vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);

        m_simple_shader_program->use();
        m_simple_shader_program->setUniform("uWorldToClip", world_to_clip);
        m_simple_shader_program->setUniform("uShadingMix", state.shading_toggle ? 1.0f : 0.0f);
        glBindVertexArray(m_gl.simple_vao);
        glDrawArrays(GL_TRIANGLES, 0, (int)skinned_vertices.size());
        glBindVertexArray(0);
        glUseProgram(0);
    }
    else if (state.draw_mode == "ssd_gpu")
    {
        // Use cached SSD transforms (computed in update_render_cache when needed)
        const auto& ssd_transforms = cache.cached_ssd_transforms;

        // When working on GPU skinning extra, REMOVE THIS and just pass
        // in world_to_clip.data() in the 1st setUniform() call.
        // This is because your bone transforms will already include the
        // model-to-world transform, so we don't need to apply it again.
        // Matrix4f gpu_ssd_object_to_clip = world_to_clip * m_skel.getObjectToWorldTransform();

        m_ssd_shader_program->use();
        m_ssd_shader_program->setUniform("uWorldToClip", world_to_clip);
        m_ssd_shader_program->setUniform("uShadingMix", state.shading_toggle ? 1.0f : 0.0f);
        m_ssd_shader_program->setUniform("uInverseTransposeNormals", state.inverse_transpose_normals ? 1 : 0);
        m_ssd_shader_program->setUniformArray("uJoints", ssd_transforms.size(), ssd_transforms.data());
        
        glBindVertexArray(m_gl.ssd_vao);
        glDrawArrays(GL_TRIANGLES, 0, (int)m_weighted_vertices.size());
        glBindVertexArray(0);
        glUseProgram(0);
    }
    
    // Show status messages.
    vecStatusMessages.push_back("Use Q/W to change selected bone\n    Arrow keys and PgUp/Dn to rotate selected bone\n    R to reset current bone euler_angles\n    Left mouse button + drag rotates\n    Right mouse + drag move fwd/back\n    Middle mouse + drag move up/down");
    Vector3f joint_rot = m_skel.getJointRotation(state.selected_joint);
    Vector3f joint_pos = m_skel.getToWorldTransform(state.selected_joint).block(0, 3, 3, 1);

    vecStatusMessages.push_back(fmt::format("Joint \"{}\" selected\n  euler_angles {:.2f} {:.2f} {:.2f}\n  world pos {:.2f} {:.2f} {:.2f}",
                        m_skel.getJointName(state.selected_joint).c_str(),
                        joint_rot(0), joint_rot(1), joint_rot(2),
                        joint_pos(0), joint_pos(1), joint_pos(2)));

    // Draw grid on y = 0 plane
    Im3d::BeginLines();
    Im3d::SetSize(2.0f);
    Im3d::SetColor(0.6f, 0.6f, 0.6f);
    const int grid_size = 17;
    const float grid_cell = 0.25f;
    const float grid_y = 0.0f;
    for ( int i = -grid_size; i <= grid_size; ++i )
        for (int j = -grid_size; j <= grid_size; ++j)
        {
            // x = const. line
            Im3d::Vertex(i * grid_cell, grid_y, -grid_size * grid_cell);
            Im3d::Vertex(i * grid_cell, grid_y,  grid_size * grid_cell);
            // z = const. line
            Im3d::Vertex(-grid_size * grid_cell, grid_y, j * grid_cell);
            Im3d::Vertex( grid_size * grid_cell, grid_y, j * grid_cell);
        }
    Im3d::End();

    // this draws the accumulated line and point buffers
    Im3d_EndFrame();
}

void App::update_render_cache(const AppState& state)
{
    auto& cache = m_rendererCache;

    // this is the general pattern: we check if a value has changed and is valid, and then set the cached value to match.
    // this way we act on the frame following the change, and loading/computation only has to happen once instead of every frame.
    bool file_changed = (cache.cached_character_filename != state.character_filename) && (state.character_filename.size() > 0);
    cache.cached_character_filename = state.character_filename;

    // check if draw mode changed
    bool draw_mode_changed = (cache.cached_draw_mode != state.draw_mode);
    cache.cached_draw_mode = state.draw_mode;

    // check if animation time changed (affects skeletal transforms)
    bool animation_changed = (cache.last_animation_time != state.animation_current_time);
    cache.last_animation_time = state.animation_current_time;

    // did we switch normal transformation modes?
    bool inverse_transpose_changed = (cache.inverse_transpose_normals != state.inverse_transpose_normals);
    cache.inverse_transpose_normals = state.inverse_transpose_normals;

    // Load character file if it changed
    if (file_changed)
    {
        loadCharacter(state.character_filename);
        animation_changed = true; // force update of animation frame below
        m_skel.updateToWorldTransforms();
    }

    if (animation_changed)
        m_skel.setAnimationFrame(m_state.animation_current_time / m_skel.getAnimationFrameTime());

    // Apply custom animation if enabled (overrides BVH animation)
    if (m_state.custom_animation_mode && m_custom_keyframes.size() > 0) {
        const_cast<App*>(this)->applyCustomAnimation(m_state.custom_animation_time);
        animation_changed = true;  // Force transform update
    }

    // Update skeletal transforms if animation time changed or file was loaded
    if (animation_changed || file_changed)
        m_skel.getSSDTransforms(cache.cached_ssd_transforms);

    // Update skinned vertices for CPU rendering if needed
    if (state.draw_mode == "ssd_cpu" && (animation_changed || draw_mode_changed || file_changed || inverse_transpose_changed))
    {
        if (m_weighted_vertices.size() > 0)
        {
            // Recompute skinned vertices for CPU rendering
            computeSSD(m_weighted_vertices, cache.inverse_transpose_normals, cache.cached_skinned_vertices);
        }
    }
}

void App::renderSkeleton(const AppState& state, vector<string>& vecStatusMessages) const
{
    // Let's fetch the transforms you generated in Skeleton::updateToWorldTransforms().
    // You need them in R1 and R3.
    static vector<Matrix4f> joint_to_world_transforms;
    m_skel.getToWorldTransforms(joint_to_world_transforms);

    // And loop through all the joints.
    for (auto i = 0u; i < joint_to_world_transforms.size(); ++i) {
        // YOUR CODE HERE (R1)
        // Use the transforms to obtain the position of the joint in world space.
        // This should be a one-liner that replaces the zero initialization below.
        Vector3f joint_world_pos = joint_to_world_transforms[i].block(0, 3, 3, 1);
        Im3d::BeginPoints();
        if (i == (int)state.selected_joint)
        {
            Im3d::SetSize(32.0f);
            Im3d::SetColor(1.0f, 0.2f, 0.2f);
        }
        else
        {
            Im3d::SetSize(16.0f);
            Im3d::SetColor(1.0f, 1.0f, 1.0f);
        }
        Im3d::Vertex(joint_world_pos);
        Im3d::End();

        Im3d::SetSize(4.0f);

        // Only do this if we're aiming for all of R1-R3
        // (the latter check excludes "skeleton_r1" and "skeleton_r2")
        if (state.draw_joint_frames && state.draw_mode == "skeleton")
        {
            // YOUR CODE HERE (R3)
            // Use the transforms to obtain the joint's orientation.
            // (If you understand transformation matrices correctly, you can directly
            // read the these vectors off of the matrices.)
            Vector3f right = joint_to_world_transforms[i].block(0, 0, 3, 1);
            Vector3f up = joint_to_world_transforms[i].block(0, 1, 3, 1); 
            Vector3f ahead = joint_to_world_transforms[i].block(0, 2, 3, 1);

            // Then let's draw some lines to show the joint coordinate system.
            // Draw a small coloured line segment from the joint's world position towards
            // each of its local coordinate axes (the line length should be determined by "scale").
            // The colors for each axis are already set for you below.
            float scale = i == state.selected_joint ? 10.0f : 2.5f;	// length for the coordinate system axes.
            Im3d::BeginLines();

            // draw the x axis... ("right")
            Im3d::SetColor(1.0, 0.0f, 0.0f);
            // Each line segment is drawn using two calls to Im3d::Vertex(...).
            Im3d::Vertex(joint_world_pos(0), joint_world_pos(1), joint_world_pos(2));
            Vector3f end_right = joint_world_pos + right * scale;
            Im3d::Vertex(end_right(0), end_right(1), end_right(2));

            // ..and the y axis.. ("up")
            Im3d::SetColor(0, 1, 0); // green
            Im3d::Vertex(joint_world_pos(0), joint_world_pos(1), joint_world_pos(2));
            Vector3f end_up = joint_world_pos + up * scale;
            Im3d::Vertex(end_up(0), end_up(1), end_up(2));

            // ..and the z axis ("ahead").
            Im3d::SetColor(0, 0, 1); // blue
            Im3d::Vertex(joint_world_pos(0), joint_world_pos(1), joint_world_pos(2));
            Vector3f end_ahead = joint_world_pos + ahead * scale;
            Im3d::Vertex(end_ahead(0), end_ahead(1), end_ahead(2));
            Im3d::End();  // done with frame lines
        }

        // Finally, draw a line segment from the world position of this joint to the world
        // position of the parent joint. Make sure to account for the root node 0 correctly.
        // This is only to be done if we're not stopping at R1 or R2
        // (hence the check for full "skeleton").
        if (state.draw_mode == "skeleton")
        {
            Im3d::SetColor(1, 1, 1); // white
            Im3d::BeginLines();
            
            int parent_index = m_skel.getJointParent(i);
            if (parent_index >= 0) {
                Vector3f parent_world_pos = joint_to_world_transforms[parent_index].block(0, 3, 3, 1);
                Im3d::Vertex(joint_world_pos(0), joint_world_pos(1), joint_world_pos(2));
                Im3d::Vertex(parent_world_pos(0), parent_world_pos(1), parent_world_pos(2));
            }
            
            Im3d::End(); // we're done drawing lines	
        }
    }

    // IK visualization
    if (state.ik_mode && m_ik_active_joint >= 0) {
        // Highlight the selected joint chain
        auto chain = IKSolver::getChain(m_skel, m_ik_active_joint);
        for (unsigned int joint_id : chain) {
            Vector3f joint_pos = joint_to_world_transforms[joint_id].block<3, 1>(0, 3);
            Im3d::BeginPoints();
            Im3d::SetSize(20.0f);
            Im3d::SetColor(1.0f, 1.0f, 0.0f);  // Yellow for IK chain
            Im3d::Vertex(joint_pos);
            Im3d::End();
        }
        
        // Draw IK target as a sphere
        Im3d::BeginPoints();
        Im3d::SetSize(24.0f);
        Im3d::SetColor(1.0f, 0.0f, 1.0f);
        Im3d::Vertex(m_ik_target);
        Im3d::End();
        
        // Draw line from end effector to target
        Vector3f end_pos = joint_to_world_transforms[m_ik_active_joint].block<3, 1>(0, 3);
        Im3d::BeginLines();
        Im3d::SetSize(2.0f);
        Im3d::SetColor(0.0f, 1.0f, 1.0f);
        Im3d::Vertex(end_pos);
        Im3d::Vertex(m_ik_target);
        Im3d::End();
    }
}

void App::computeSSD(const vector<WeightedVertex>& source_vertices, bool inverse_transpose_normals, vector<VertexPNC>& dest) const
{
    static vector<Matrix4f> ssd_transforms;
    m_skel.getSSDTransforms(ssd_transforms);
    dest.clear();
    dest.reserve(source_vertices.size());
    VertexPNC v;
    for (const auto& sv : source_vertices)
    {
        // YOUR CODE HERE (R4 & R5)
        // Compute the skinned position for each vertex and push it to the "dest" vector.
        // This starter code just applies the skeleton's object-to-world transformation to
        // the source vertex, so the result is not animated.
        // Replace these lines with the loop that applies the bone transforms and weights.
        // For R5, transform the normals as well.
        // NOTE that the object-to-world transformation is already baked in to the
        // joint-to-world transformations, so your solution does not have to explicitly
        // do it; you do not need the object_to_world matrix in the solution. It is
        // included here to make the unskinned bind-pose mesh reasonably sized and positioned.

        Vector4f p4;
        p4 << sv.position, 1.0f;
        v.position = Vector3f::Zero();
        v.normal = Vector3f::Zero();
        v.color = sv.color;

        Matrix3f normal_transform = Matrix3f::Zero();

        for (size_t i = 0; i < WEIGHTS_PER_VERTEX; ++i) {
            int joint_index = sv.joints[i];
            float weight = sv.weights[i];
            
            if (weight > 0.0f) {
                Vector4f p_transformed = ssd_transforms[joint_index] * p4;
                v.position += weight * p_transformed({ 0, 1, 2 });


                if (inverse_transpose_normals) {                    
                    Matrix3f rotation = ssd_transforms[joint_index].block<3,3>(0,0);
                    normal_transform += weight * rotation;
                } else {
                    Matrix3f rotation_part = ssd_transforms[joint_index].block<3,3>(0,0);
                    v.normal += weight * (rotation_part * sv.normal);
                }

            }
        }
        
        if (inverse_transpose_normals) {
            normal_transform = normal_transform.inverse().transpose();
            v.normal = normal_transform * sv.normal;
        }

        if (v.normal.norm() > 0.0f) {
            v.normal.normalize();
        }

        dest.push_back(v);
    }
}

void App::captureKeyframe() {
    // Save the current pose (all joint rotations) as a timestamped keyframe
    Keyframe kf;
    kf.time = m_state.custom_animation_time;
    kf.joint_rotations.resize(m_skel.getNumJoints());
    
    for (size_t i = 0; i < m_skel.getNumJoints(); ++i) {
        kf.joint_rotations[i] = m_skel.getJointRotation(i);
    }
    
    m_custom_keyframes.push_back(kf);
    std::sort(m_custom_keyframes.begin(), m_custom_keyframes.end(),
              [](const Keyframe& a, const Keyframe& b) { return a.time < b.time; });
}

void App::deleteKeyframe(int index) {
    // Remove the keyframe at the given index
    if (index >= 0 && index < (int)m_custom_keyframes.size()) {
        m_custom_keyframes.erase(m_custom_keyframes.begin() + index);
    }
}

void App::clearKeyframes() {
    // Clear all keyframes
    m_custom_keyframes.clear();
}

void App::applyCustomAnimation(float time) {
    // Interpolate between keyframes and apply the pose
    if (m_custom_keyframes.size() == 0) return;
    
    if (m_custom_keyframes.size() == 1) {
        // Single keyframe: just apply it
        for (size_t i = 0; i < m_skel.getNumJoints(); ++i) {
            m_skel.setJointRotation(i, m_custom_keyframes[0].joint_rotations[i]);
        }
        m_skel.updateToWorldTransforms();
        return;
    }
    
    // Find adjacent keyframes
    int idx = 0;
    while (idx < (int)m_custom_keyframes.size() - 1 && 
           m_custom_keyframes[idx + 1].time < time) {
        idx++;
    }
    
    // Clamp to valid range
    if (time <= m_custom_keyframes[0].time) {
        for (size_t i = 0; i < m_skel.getNumJoints(); ++i) {
            m_skel.setJointRotation(i, m_custom_keyframes[0].joint_rotations[i]);
        }
        m_skel.updateToWorldTransforms();
        return;
    }
    
    if (idx >= (int)m_custom_keyframes.size() - 1) {
        idx = m_custom_keyframes.size() - 2;
    }
    
    // Linear interpolation between kf1 and kf2
    const Keyframe& kf1 = m_custom_keyframes[idx];
    const Keyframe& kf2 = m_custom_keyframes[idx + 1];
    float t = (time - kf1.time) / (kf2.time - kf1.time);
    t = std::clamp(t, 0.0f, 1.0f);
    
    for (size_t i = 0; i < m_skel.getNumJoints(); ++i) {
        Vector3f interp = (1.0f - t) * kf1.joint_rotations[i] + t * kf2.joint_rotations[i];
        m_skel.setJointRotation(i, interp);
    }
    
    m_skel.updateToWorldTransforms();
}

vector<WeightedVertex> App::loadAnimatedMesh(string namefile, string mesh_file, string attachment_file)
{
    vector<WeightedVertex> vertices;
    vector<array<int, WEIGHTS_PER_VERTEX>> indices;
    vector<array<float, WEIGHTS_PER_VERTEX>> weights;
    vector<Vector3f> colors;
    
    // Load name to index conversion map
    vector<string> names;
    ifstream name_input(namefile, std::ios::in);
    string name;
    while (name_input.good())
    {
        name_input >> name;
        names.push_back(name);
    }

    // Load vertex weights
    ifstream attachment_input(attachment_file, std::ios::in);
    string line;
    while (getline(attachment_input, line)) {
        auto temp_i = std::array<int, WEIGHTS_PER_VERTEX>();
        auto temp_w = std::array<float, WEIGHTS_PER_VERTEX>();
        std::stringstream ss(line);
        int sink;
        ss >> sink;
        auto n_weights = 0u;
        while(ss.good()) {
            string word;
            ss >> word;
            int i = stoi(word.substr(0, word.find_first_of('.')));
            float weight;
            ss >> weight;
            if (weight != 0) {
                temp_w[n_weights] = weight;
                temp_i[n_weights] = m_skel.getJointIndex(names[names.size()-i-2]);
                ++n_weights;
            }
        }
        assert(n_weights <= WEIGHTS_PER_VERTEX);
        weights.push_back(temp_w);
        indices.push_back(temp_i);
        Vector3f color = Vector3f::Zero();
        for (auto i = 0u; i < WEIGHTS_PER_VERTEX; ++i)
            color += m_joint_colors[temp_i[i]] * temp_w[i];
        colors.push_back(color);
    }

    // Load vertices
    vector<Vector3f> positions, normals;
    vector<int> tmpv, tmpvn;
    ifstream mesh_input(mesh_file, std::ios::in);
    while (getline(mesh_input, line)) {
        std::stringstream ss(line);
        string s;
        ss >> s;
        if (s == "v") {
            Vector3f pos;
            ss >> pos[0] >> pos[1] >> pos[2];
            positions.push_back(pos);
        }
        else if (s == "vn") {
            Vector3f normal;
            ss >> normal[0] >> normal[1] >> normal[2];
            normals.push_back(normal);
        }
        else if (s == "f") {
            // JL 3.10.2025 updated loader code to respect vertex normals from vn lines
            // instead of computing per-face normals that results in faceted shading.
            static const std::regex re_full(
                R"(^\s*f(?:\s+(\d+)\/(\d+)\/(\d+)){3,}\s*$)",
                std::regex::ECMAScript);

            // First make sure the line is f (xx/yy/zz)*3+
            assert(std::regex_match(line, re_full));

            // Then extract all triplets
            static const std::regex re_triplet(R"((\d+)\/(\d+)\/(\d+))");
            tmpv.clear(); tmpvn.clear();
            for (std::sregex_iterator it(line.begin(), line.end(), re_triplet), end; it != end; ++it) {
                const auto& m = *it;
                tmpv.push_back(std::stoi(m[1].str()) - 1);
                tmpvn.push_back(std::stoi(m[3].str()) - 1);
            }

            // Unpack triangles by fanning Ngons
            for (unsigned int i = 1; i <= tmpv.size() - 2; ++i)
            {
                int i0 = 0;
                int i1 = i;
                int i2 = i + 1;
                WeightedVertex v0, v1, v2;
                v0.position = positions[tmpv[i0]];
                v1.position = positions[tmpv[i1]];
                v2.position = positions[tmpv[i2]];
                v0.normal = normals[tmpvn[i0]];
                v1.normal = normals[tmpvn[i1]];
                v2.normal = normals[tmpvn[i2]];
                v0.color = colors[tmpv[i0]];
                v1.color = colors[tmpv[i1]];
                v2.color = colors[tmpv[i2]];
                memcpy(v0.joints, indices[tmpv[i0]].data(), sizeof(v0.joints));
                memcpy(v1.joints, indices[tmpv[i1]].data(), sizeof(v1.joints));
                memcpy(v2.joints, indices[tmpv[i2]].data(), sizeof(v2.joints));
                memcpy(v0.weights, weights[tmpv[i0]].data(), sizeof(v0.weights));
                memcpy(v1.weights, weights[tmpv[i1]].data(), sizeof(v1.weights));
                memcpy(v2.weights, weights[tmpv[i2]].data(), sizeof(v2.weights));
                vertices.push_back(v0);
                vertices.push_back(v1);
                vertices.push_back(v2);
            }
        }
    }

    int idx = 0;
    for (const auto& v : vertices)
    {
        float sum_weights = std::accumulate(std::begin(v.weights), std::end(v.weights), 0.0f);
        (void)sum_weights; // silence warning on release build
        assert(0.99 < sum_weights && sum_weights < 1.01 && "weights do not sum up to 1");
        for (auto i = 0u; i < WEIGHTS_PER_VERTEX; ++i) {
            assert(0 <= v.joints[i] && "invalid index");
        }
        idx++;
    }
    return vertices;
}

void App::loadCharacter(const string& filename)
{
    if (!std::filesystem::exists(filename))
        fail(fmt::format("Tried to load '{}', doesn't exist!", filename));

    auto end = filename.find_last_of('.');
    string prefix = (end > 0) ? filename.substr(0, end) : filename;
    string skel_file = prefix + ".bvh";
    string mesh_file = prefix + ".bvhobj";
    string weight_file = prefix + ".weights";
    string name_file = prefix + ".names";

    bool comesWithSkin = std::filesystem::exists(mesh_file) &&
                         std::filesystem::exists(weight_file) &&
                         std::filesystem::exists(name_file);

    std::cout << "skeleton:   " << skel_file << "\n";

    m_weighted_vertices.clear();

    m_skel.loadBVH(skel_file, comesWithSkin);

    if (comesWithSkin)
    {
        std::cout << "mesh:       " << mesh_file << "\n";
        std::cout << "weight:     " << weight_file << "\n";
        std::cout << "name:       " << name_file << "\n";
        m_weighted_vertices = loadAnimatedMesh(name_file, mesh_file, weight_file);

        // upload vertex data to GPU
        glBindVertexArray(m_gl.ssd_vao);
        glBindBuffer(GL_ARRAY_BUFFER, m_gl.ssd_vertex_buffer);
        glBufferData(GL_ARRAY_BUFFER, sizeof(WeightedVertex) * m_weighted_vertices.size(), m_weighted_vertices.data(), GL_STATIC_DRAW);
        glBindBuffer(GL_ARRAY_BUFFER, 0);
        glBindVertexArray(0);
    }
}

void App::handleDrop(GLFWwindow* window, int count, const char** paths) {}
void App::handleKeypress(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (action == GLFW_PRESS || action == GLFW_REPEAT)
    {
        static const float rot_incr = 1.5;

        if (key == GLFW_KEY_HOME)
            m_state.camera_rotation -= 0.05 * EIGEN_PI;
        else if (key == GLFW_KEY_END)
            m_state.camera_rotation += 0.05 * EIGEN_PI;
        else if (key == GLFW_KEY_UP)
            m_skel.incrJointRotation(m_state.selected_joint, Vector3f(rot_incr, 0, 0));
        else if (key == GLFW_KEY_DOWN)
            m_skel.incrJointRotation(m_state.selected_joint, Vector3f(-rot_incr, 0, 0));
        else if (key == GLFW_KEY_LEFT)
            m_skel.incrJointRotation(m_state.selected_joint, Vector3f(0, rot_incr, 0));
        else if (key == GLFW_KEY_RIGHT)
            m_skel.incrJointRotation(m_state.selected_joint, Vector3f(0, -rot_incr, 0));
        else if (key == GLFW_KEY_PAGE_UP)
            m_skel.incrJointRotation(m_state.selected_joint, Vector3f(0, 0, rot_incr));
        else if (key == GLFW_KEY_PAGE_DOWN)
            m_skel.incrJointRotation(m_state.selected_joint, Vector3f(0, 0, -rot_incr));
        else if (key == GLFW_KEY_R && (mods & GLFW_MOD_SHIFT))
        {
            initRendering();
        }
        else if (key == GLFW_KEY_R)
        {
            m_skel.setJointRotation(m_state.selected_joint, Vector3f::Zero());
            m_skel.updateToWorldTransforms();
        }
        else if (key == GLFW_KEY_F5)
        {
            initRendering();
        }
        else if (key == GLFW_KEY_Q)
            m_state.selected_joint = m_state.selected_joint == 0 ? 0 : m_state.selected_joint - 1;
        else if (key == GLFW_KEY_W)
            m_state.selected_joint = std::clamp(m_state.selected_joint + 1, 0u, (unsigned)m_skel.getNumJoints() - 1u);
        else if (key == GLFW_KEY_SPACE)
            m_state.animation_mode = !m_state.animation_mode;
        else if (key == GLFW_KEY_S)
            m_state.shading_toggle = !m_state.shading_toggle;
        else if (key == GLFW_KEY_N)
            m_state.inverse_transpose_normals = !m_state.inverse_transpose_normals;
        else if (key == GLFW_KEY_I && (mods & GLFW_MOD_CONTROL)) {
            m_state.ik_mode = !m_state.ik_mode;
            if (!m_state.ik_mode) {
                m_ik_active_joint = -1;  // Deactivate IK when toggling off
            }
        }
        else if (key == GLFW_KEY_1)
            m_state.draw_mode = "skeleton";
        else if (key == GLFW_KEY_2)
            m_state.draw_mode = "skeleton_r1";
        else if (key == GLFW_KEY_3)
            m_state.draw_mode = "skeleton_r2";
        else if (key == GLFW_KEY_4 && m_weighted_vertices.size() > 0)
            m_state.draw_mode = "ssd_cpu";
        else if (key == GLFW_KEY_5 && m_weighted_vertices.size() > 0)
            m_state.draw_mode = "ssd_gpu";
        else if (key == GLFW_KEY_O)
            decreaseUIScale();
        else if (key == GLFW_KEY_P)
            increaseUIScale();
    }
    else if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12)
    {
        bool bShift = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
        bool bCtrl = glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS;
        bool bAlt = glfwGetKey(window, GLFW_KEY_LEFT_ALT) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS;
        unsigned int slot = key - GLFW_KEY_F1 + 1;
        filesystem::path state_path = filesystem::path("saved_states");
        if (!bShift && !bCtrl && !bAlt)         // no modifiers -> load
            m_state.load(state_path / fmt::format("state_{:02d}.json", slot));
        else if (bShift && !bCtrl && !bAlt)     // just shift -> save
            m_state.save(state_path / fmt::format("state_{:02d}.json", slot));
        else if (!bShift && bCtrl && !bAlt)     // just ctrl -> load reference
            m_state.load(state_path / fmt::format("reference_state_{:02d}.json", slot));

    }
}

void App::handleMouseButton(GLFWwindow* window, int button, int action, int mods)
{
    if (action == GLFW_PRESS)
    {
        // IK joint picking with left click
        if (m_state.ik_mode && button == GLFW_MOUSE_BUTTON_LEFT) {
            double mouse_x, mouse_y;
            glfwGetCursorPos(window, &mouse_x, &mouse_y);
            
            Vector3f ray_origin, ray_dir;
            screenToRay(mouse_x, mouse_y, m_last_window_width, m_last_window_height,
                       m_view_to_world, m_clip_to_view, ray_origin, ray_dir);
            
            int picked = pickJoint(m_skel, ray_origin, ray_dir, 0.2f);
            if (picked >= 0) {
                m_ik_active_joint = picked;
                // Initialize target to current joint position
                m_ik_target = m_skel.getToWorldTransform(picked).block<3, 1>(0, 3);
            }
        }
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

    // IK target dragging
    if (m_state.ik_mode && m_ik_active_joint >= 0) {
        bool right_button = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS;
        bool middle_button = glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS;
        
        if (right_button || middle_button) {
            Vector3f ray_origin, ray_dir;
            screenToRay(xpos, ypos, m_last_window_width, m_last_window_height,
                       m_view_to_world, m_clip_to_view, ray_origin, ray_dir);
            
            if (right_button) {
                // Right-click: move target in camera XY plane (perpendicular to view direction)
                Vector3f cam_forward = m_view_to_world.block<3, 3>(0, 0) * Vector3f(0, 0, -1);
                Vector3f plane_normal = cam_forward.normalized();
                
                // Intersect ray with plane through current target
                float denom = ray_dir.dot(plane_normal);
                if (std::abs(denom) > 1e-6f) {
                    float t = (m_ik_target - ray_origin).dot(plane_normal) / denom;
                    if (t > 0) {
                        m_ik_target = ray_origin + t * ray_dir;
                    }
                }
            } else if (middle_button) {
                // Middle-click: move target along camera Z axis (forward/backward)
                Vector3f cam_forward = m_view_to_world.block<3, 3>(0, 0) * Vector3f(0, 0, -1);
                cam_forward.normalize();
                float delta = (ypos - old_y_pos) * 0.01f;
                m_ik_target += cam_forward * delta;
            }
            
            // Solve IK
            IKSolver::Config config;
            config.damping = m_state.ik_damping;
            config.max_iterations = m_state.ik_max_iterations;
            config.tolerance = 0.01f;
            config.max_angle_step = 0.5f;
            
            IKSolver::solveStep(m_skel, m_ik_active_joint, m_ik_target, config);
            m_skel.updateToWorldTransforms();
        }
    }

    // Normal camera controls (only if IK is not active or not dragging)
    if (!m_state.ik_mode || m_ik_active_joint < 0 || 
        (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_RELEASE &&
         glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_RELEASE)) {
        if ( glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS )
            m_state.camera_rotation += 0.01f * (xpos - old_x_pos);
        if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_RIGHT) == GLFW_PRESS)
            m_state.camera_distance -= 0.01f * (ypos - old_y_pos);
        if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_MIDDLE) == GLFW_PRESS)
            m_state.camera_height += 0.01f * (ypos - old_y_pos);

        m_state.camera_distance = std::max(m_state.camera_distance, 1.0f);
    }

    old_x_pos = xpos;
    old_y_pos = ypos;
}

// Font and UI scaling functions are now inherited from AppBase

// Static callback functions are now inherited from AppBase
// They delegate to the virtual handle* methods below
