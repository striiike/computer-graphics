// Include libraries
#include "glad/gl_core_33.h"                // OpenGL
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>             // Window manager
#include <imgui.h>                  // GUI Library
#include <imgui_impl_glfw.h>
#include "imgui_impl_opengl3.h"

#include "im3d.h"
#include "im3d_math.h"
#include "implot.h"

#include <Eigen/Core>              // Linear algebra
//#include <Eigen/Geometry>

using Eigen::AngleAxis, Eigen::RowVector4f;

#include <string>
#include <vector>
#include <map>
#include <memory>
#include "fmt/core.h"
#include "Utils.h"

#include "camera.h"
#include "film.h"
#include "ray_tracer.h"
#include "scene_parser.h"
#include "sampler.h"
#include "filter.h"
#include "app.h"
#include "Utils.h"

#include <cassert>
#include <cstddef>
#include <iostream>
#include <fstream>
#include <sstream>
#include <type_traits>
#include <filesystem>
#include <algorithm>

using std::find, std::min, std::max, std::array;

#ifndef CS3100_TTF_PATH
#define CS3100_TTF_PATH "roboto_mono.ttf"
#endif

//------------------------------------------------------------------------
// Defined in main.cpp

array<shared_ptr<Image4f>, 3> render(RayTracer& rt, SceneParser& scene, const AppState& state);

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
// TODO get rid of glAssert as we're now using the GL_KHR_Debug extension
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

App::~App()
{
    static_instance = nullptr;
}

void App::run()
{
    // Warn about cwd problems
    std::filesystem::path cwd = std::filesystem::current_path();
    if (!std::filesystem::is_directory(cwd / "assets")) {
        std::cout << fmt::format("Current working directory \"{}\" does not contain an \"assets\" folder.\n", cwd.string())
            << "Make sure the executable gets run relative to the project root.\n";
        return;
    }

    // Initialize GLFW
    if (!glfwInit())
        fail("glfwInit() failed");

    glfwSetErrorCallback(error_callback);

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_REFRESH_RATE, 0);

    // Create a windowed mode window and its OpenGL context
    m_window = glfwCreateWindow(1920, 1080, "CS-C3100 Computer Graphics, Assignment 5", NULL, NULL);
    if (!m_window)
    {
        glfwTerminate();
        fail("glfwCreateWindow() failed");
    }

    // Make the window's context current
    glfwMakeContextCurrent(m_window);
    gladLoadGL(glfwGetProcAddress);
    glfwSwapInterval(0);

    // Enable debug extension that traps OpenGL errors straight away
    if (glfwExtensionSupported("GL_KHR_debug")) {
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(gl_debug_callback, nullptr);
    }

    // Initialize ImGui and ImPlot
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImPlot::CreateContext();
    m_io = &ImGui::GetIO();
    m_io->ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;     // Enable Keyboard Controls
    m_io->ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;      // Enable Gamepad Controls

    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(m_window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Keep track of previous callbacks for chaining
    default_key_callback = glfwSetKeyCallback(m_window, App::key_callback);
    default_mouse_button_callback = glfwSetMouseButtonCallback(m_window, App::mousebutton_callback);
    default_cursor_pos_callback = glfwSetCursorPosCallback(m_window, App::cursorpos_callback);
    default_drop_callback = glfwSetDropCallback(m_window, App::drop_callback);
    default_scroll_callback = glfwSetScrollCallback(m_window, App::scroll_callback);

    if (!Im3d_Init())
        fail("Error initializing Im3d!");

    initRendering();

    loadSceneDialog();
    if (m_state.scene_path.empty())
        fail("Must load scene at startup!");

    setUIScale(1.5f);

    vector<string> vecStatusMessages;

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

        // Handle camera WASD translation
        {
            Vector3f camera_velocity = Vector3f::Zero();
            bool w = glfwGetKey(m_window, GLFW_KEY_W) == GLFW_PRESS;
            bool a = glfwGetKey(m_window, GLFW_KEY_A) == GLFW_PRESS;
            bool s = glfwGetKey(m_window, GLFW_KEY_S) == GLFW_PRESS;
            bool d = glfwGetKey(m_window, GLFW_KEY_D) == GLFW_PRESS;
            if (w)
                camera_velocity(2) = 1.0f;
            if (s)
                camera_velocity(2) -= 1.0f;
            if (a)
                camera_velocity(0) = -1.0f;
            if (d)
                camera_velocity(0) += 1.0f;
            camera_velocity *= m_state.camera_speed;
            camera_velocity = m_state.camera_to_world.block(0, 0, 3, 3) * camera_velocity;
            m_state.camera_to_world.col(3).head(3) += camera_velocity;
            updateSceneCamera();
        }

        // Start ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // For MacOS's weird display scaling
        auto s = m_io->DisplayFramebufferScale;
        float xscale = s.x;
        float yscale = s.y;

        int width, height;
        glfwGetFramebufferSize(m_window, &width, &height);
        int render_width = width - m_state.gui_width*xscale;

        // update the renderer with current window size
        m_state.ropt_width = int(float(render_width) / m_state.downscale_factor);
        m_state.ropt_height = int(float(height) / m_state.downscale_factor);

        ImGui::SetNextWindowPos(ImVec2(m_state.gui_width, 0));
        ImGui::SetNextWindowSize(ImVec2(render_width, height));
        ImGui::SetNextWindowBgAlpha(0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("Render surface", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs);

        // Set render area window
        glViewport(m_state.gui_width*xscale, 0, render_width, height);

        // Clear screen.
        glClearColor(0.3f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        if (m_result_display_mode != 0)
            ImGui::Image((ImTextureID)(intptr_t)m_gl_textures[m_result_display_mode - 1], ImVec2(render_width / xscale, height / yscale));
        else
            render(render_width, height, vecStatusMessages);

        ImGui::End();

        ImGui::PopStyleVar();

        // Begin GUI window
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(m_state.gui_width, height));
        ImGui::SetNextWindowBgAlpha(1.0f);
        if (ImGui::Begin("Controls", 0, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
        {
            if (ImGui::Button("Ray trace (ENTER)"))
                rayTraceImage();

            static array<const char*, 4> displayModes{ "Interactive", "Color image", "Depth image", "Normal image" };
            ImGui::Combo("Display mode (SPACE)", &m_result_display_mode, displayModes.data(), displayModes.size());

            if (ImGui::TreeNodeEx("Render options", ImGuiTreeNodeFlags_DefaultOpen))
            {
                int start_x = 100;
                int width = 250;

                // render resolution
                int resolution_factor_log2 = std::roundl(-log2(m_state.downscale_factor));
                string factor = fmt::format("1/{}x", 1 << (-resolution_factor_log2));
                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::SliderInt("Resolution", &resolution_factor_log2, -5, 0, factor.c_str());
                m_state.downscale_factor = 1 << (-resolution_factor_log2);

                // Samples per pixel. Only allow perfect squares (1, 4, 9, 16, 25, ...) etc.
                // in order not to break the uniform and jittered samplers.
                int sqrt_samples_per_pixel = std::roundl(sqrtf(m_state.ropt_samples_per_pixel));
                string spp = fmt::format("{}", sqrt_samples_per_pixel * sqrt_samples_per_pixel);
                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::SliderInt("Samples/pixel", &sqrt_samples_per_pixel, 1, 16, spp.c_str());
                m_state.ropt_samples_per_pixel = sqrt_samples_per_pixel * sqrt_samples_per_pixel;

                // filter
                int selected_filter = find(Filter::filter_names.begin(), Filter::filter_names.end(), m_state.ropt_pixel_filter) - Filter::filter_names.begin();    // dirty
                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                if (ImGui::Combo("Filter", &selected_filter, Filter::filter_names.data(), Filter::filter_names.size()))
                {
                    m_state.ropt_pixel_filter = Filter::filter_names[selected_filter];
                    if ( m_state.ropt_pixel_filter == "box")
                        m_state.ropt_filter_radius = 0.5f;
                    else if (m_state.ropt_pixel_filter == "tent")
                        m_state.ropt_filter_radius = 1.0f;
                    else if (m_state.ropt_pixel_filter == "gaussian")
                        m_state.ropt_filter_radius = 0.5f;
                }

                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::SliderFloat("Filter radius (pixels)", &m_state.ropt_filter_radius, 1e-6f, 10.0f);


                // sample pattern
                int selected_pattern = find(Sampler::sampler_names.begin(), Sampler::sampler_names.end(), m_state.ropt_sampling_pattern) - Sampler::sampler_names.begin();    // dirty
                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                if (ImGui::Combo("Sample pattern", &selected_pattern, Sampler::sampler_names.data(), Sampler::sampler_names.size()))
                    m_state.ropt_sampling_pattern = Sampler::sampler_names[selected_pattern];

                if (ImGui::Button("<"))
                    m_state.ropt_random_seed = max(0, m_state.ropt_random_seed - 1);
                ImGui::SameLine(50);
                if (ImGui::Button(">"))
                    m_state.ropt_random_seed = min(255, m_state.ropt_random_seed + 1);
                ImGui::SameLine(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::SliderInt("Random seed", &m_state.ropt_random_seed, 0, 256);

                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::SliderInt("Bounces", &m_state.ropt_bounces, 0, 10);

                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::SliderFloat("Depth vis. minimum", &m_state.ropt_depth_min, 0.0f, 20.0f);

                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                m_state.ropt_depth_max = max(m_state.ropt_depth_max, m_state.ropt_depth_min + 0.01f);
                ImGui::SliderFloat("Depth vis. maximum", &m_state.ropt_depth_max, 0.0f, 20.01f);

                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::Checkbox("Parallelize rendering", &m_state.ropt_parallelize);

                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::Checkbox("Shadows", &m_state.ropt_shadows);

                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::Checkbox("Transparent shadows", &m_state.ropt_transparent_shadows);

                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::Checkbox("Shade backfaces", &m_state.ropt_shade_back);

                ImGui::SetCursorPosX(start_x);
                ImGui::SetNextItemWidth(width);
                ImGui::Checkbox("Show UV", &m_state.ropt_display_uv);

                ImGui::TreePop();
            }

            // Draw the status messages in the current list
            // Note that you can add them from inside render(...)
            vecStatusMessages.push_back(fmt::format("Application average {:.3f} ms/frame ({:.1f} FPS)", 1000.0f / m_io->Framerate, m_io->Framerate));
            //vecStatusMessages.push_back("Home/End and mouse drag rotate camera");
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

    m_scene.reset(new SceneParser());
}

void App::loadSceneDialog()
{
    string filename = fileOpenDialog("Scene description/Saved state/glTF", "txt,json,gltf");
    
    if (filename.empty())
        return;

    string extension = filesystem::path(toLower(filename)).extension().generic_string();
    assert(extension == ".txt" || extension == ".json" || extension == ".gltf");

    if (extension == ".json")
    {
        string current_scene = m_state.scene_path;
        m_state.load(filename);
        if (m_state.scene_path != current_scene)
            m_scene.reset(new SceneParser(m_state.scene_path));
        // don't overwrite image files on disk when running in GUI
        m_state.ropt_output_image_path = "";
    }
    else
    {
        m_scene.reset(new SceneParser(filename));
    }

    // place the interactive camera where the scene camera is
    Matrix4f c2w = Matrix4f::Identity();
    c2w.col(3).head(3) = m_scene->getCamera()->getCenter();
    c2w.block(0, 0, 3, 3) = m_scene->getCamera()->getOrientation();
    m_state.camera_to_world = c2w;

    m_result_display_mode = 0;
}

Matrix4f App::getViewMatrix()
{
    return m_state.camera_to_world.inverse();
}

void App::updateSceneCamera()
{
    m_scene->getCamera()->setOrientation(m_state.camera_to_world.block(0, 0, 3, 3));
    m_scene->getCamera()->setCenter(m_state.camera_to_world.col(3).head(3));
}

//Args App::get_args()
//{	
//    Args args(args_);
//
//    int w, h;
//    glfwGetWindowSize(m_window, &w, &h);
//
//    args.width =  (w - m_state.gui_width) / m_state.downscale_factor;
//    args.height = h / m_state.downscale_factor;
//    args.output_file = "debug.png";
//    args.show_progress = true;
//
//    return args;
//}

void App::initRendering()
{
    glGenTextures(3, m_gl_textures);
    // Setup filtering parameters for display
    for (int i = 0; i < 3; ++i)
    {
        glBindTexture(GL_TEXTURE_2D, m_gl_textures[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    }
}

void App::rayTraceImage()
{
    updateSceneCamera();

    auto tr = RayTracer(*m_scene, m_state);

    // If there is no scene, just display the UV coords
    if (!m_scene->getGroup())
        m_state.ropt_display_uv = true;

    m_result_images = ::render(tr, *m_scene, m_state);

    for ( int i = 0; i < 3; ++i )
    {
        shared_ptr<Image4u8> u8img = m_result_images[i]->to_uint8();
        Vector2i wh = u8img->getSize();
        glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
        glBindTexture(GL_TEXTURE_2D, m_gl_textures[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, wh(0), wh(1), 0, GL_RGBA, GL_UNSIGNED_BYTE, u8img->data());
        glBindTexture(GL_TEXTURE_2D, 0);
    }
}

void App::fireDebugRay(float x, float y)
{
    int width, height;
    glfwGetWindowSize(m_window, &width, &height);
    float fAspect = float(width - m_state.gui_width) / height;
    Vector2f ray_xy = Camera::normalizedImageCoordinateFromPixelCoordinate(Vector2f(x - m_state.gui_width, y), Vector2i(width - m_state.gui_width, height));
    Ray r = m_scene->getCamera()->generateRay(ray_xy, fAspect);
    Hit hit;
    float tmin = m_scene->getCamera()->getTMin();
    auto tr = RayTracer(*m_scene, m_state);
    Vector3f sample_color = tr.traceRay(r, tmin, m_state.ropt_bounces, 1.0f, hit, Vector3f{ 1.0f, 1.0f, 1.0f }, true);
    m_debug_rays = tr.debug_rays;
    m_result_display_mode = 0;
}

void App::render(int width, int height, vector<string>& vecStatusMessages)
{
    // Enable depth testing.
    glEnable(GL_DEPTH_TEST);

    // Our camera orbits around origin at a fixed distance.

    auto C = getViewMatrix();

    float fAspect = float(width) / height;

    Matrix4f P = Matrix4f::Identity();
    const float fNear = 0.02f, fFar = 80.0f;
    Vector2i window_size(width, height);
    if (m_scene->getCamera()->getType() == "perspective")
    {
        const PerspectiveCamera* pPC = (const PerspectiveCamera*)m_scene->getCamera().get();
        // Simple perspective.
        const float near_width = 1.0f / tan(pPC->getFov() / 2.0f);
        P << RowVector4f{ near_width / fAspect,       0.0f,                            0.0f,                               0.0f },
             RowVector4f{                 0.0f, near_width,                            0.0f,                               0.0f },
             RowVector4f{                 0.0f,       0.0f, (fFar + fNear) / (fFar - fNear), -2 * fFar * fNear / (fFar - fNear) },
             RowVector4f{                 0.0f,       0.0f,                            1.0f,                               0.0f };
    }
    else if (m_scene->getCamera()->getType() == "orthographic")
    {
        const OrthographicCamera* pOC = (const OrthographicCamera*)m_scene->getCamera().get();
        P.col(0) = Vector4f(2.0f/ pOC->getSize()/fAspect, 0, 0, 0);
        P.col(1) = Vector4f(0, 2.0f/ pOC->getSize(), 0, 0);
        P.col(2) = Vector4f(0, 0, 2.0f / (fFar - fNear), .0f);
        P.col(3) = Vector4f(0, 0, -(fFar + fNear) / (fFar - fNear), 1);
    }

    double mousex, mousey;
    glfwGetCursorPos(m_window, &mousex, &mousey);
    Im3d_NewFrame(m_window, width, height, C, P, 0.01f, mousex, mousey);

    if (m_scene != nullptr)
    {
        shared_ptr<GroupObject> group = m_scene->getGroup();
        if(group != nullptr)
            group->preview_render(Matrix4f::Identity());
    }

    glUseProgram(0);

    Im3d::BeginLines();
    for (const auto& r : m_debug_rays)
    {
        Im3d::SetColor(r.color(0), r.color(1), r.color(2), 0.8f);
        Im3d::Vertex(r.origin);
        Im3d::Vertex(Vector3f(r.origin + r.offset));
        Im3d::SetColor(0.0f, 0.0f, 1.0f, 0.8f);
        Im3d::Vertex(Vector3f(r.origin + r.offset));
        Im3d::Vertex(Vector3f(r.origin + r.offset + r.normal_at_offset * 0.1f));
    }
    Im3d::End();

    Im3d_EndFrame();
}


void App::handleDrop(GLFWwindow* window, int count, const char** paths) {}
void App::handleKeypress(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (action == GLFW_PRESS)
    {
        if (key == GLFW_KEY_ENTER)
            rayTraceImage();
        else if (key == GLFW_KEY_SPACE)
        {
            // if the mode is interactive, turn to color image
            if (m_result_display_mode == 0)
                m_result_display_mode = 1;
            else
                m_result_display_mode = 0;
        }
        else if (key == GLFW_KEY_E)
        {
            double x, y;
            glfwGetCursorPos(m_window, &x, &y);
            fireDebugRay(x, y);
        }
        else if (key == GLFW_KEY_L)
            loadSceneDialog();    
    }
    else if (action == GLFW_RELEASE)
    {
    }
}

void App::handleMouseButton(GLFWwindow* window, int button, int action, int mods)
{
    if (action == GLFW_PRESS && button == GLFW_MOUSE_BUTTON_1)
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

    if (glfwGetMouseButton(window, GLFW_MOUSE_BUTTON_LEFT) == GLFW_PRESS)
    {
        float dx = (xpos - m_mouse_pos_x);
        float dy = (ypos - m_mouse_pos_y);
        // Construct rotation matrix in camera-local coordinates
        Matrix3f Rx(AngleAxis<float>(0.001f * dy, Vector3f(1.0f, 0.0f, 0.0f)));
        Matrix3f Ry(AngleAxis<float>(0.001f * dx, Vector3f(0.0f, 1.0f, 0.0f)));

        Matrix3f orient = m_state.camera_to_world.block(0, 0, 3, 3);
        // Combine rotations and transform to scene's coordinate system
        Matrix3f rot = Rx * Ry;
        orient = orient * rot;
        m_state.camera_to_world.block(0, 0, 3, 3) = orient;
        updateSceneCamera();
    }

    m_mouse_pos_x = xpos;
    m_mouse_pos_y = ypos;
}

void App::handleScroll(GLFWwindow* window, double xoffset, double yoffset)
{
    if ( yoffset > 0 )
        m_state.camera_speed *= 1.2f * yoffset;
    if (yoffset < 0)
        m_state.camera_speed /= 1.2f * -yoffset;
}
