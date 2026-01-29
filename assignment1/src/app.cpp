
#include "app.h"
#include <fstream>
#include <filesystem>
#include <iostream>
#include <regex>
#include <fmt/core.h>

//------------------------------------------------------------------------

using namespace std;

// Vertex data for a quadrilateral reference plane at y = -1, with normals pointing up.
const App::Vertex reference_plane_data[] = {
    { Vector3f(-1, -1, -1), Vector3f(0, 1, 0) },
    { Vector3f(1, -1, -1), Vector3f(0, 1, 0) },
    { Vector3f(1, -1,  1), Vector3f(0, 1, 0) },
    { Vector3f(-1, -1, -1), Vector3f(0, 1, 0) },
    { Vector3f(1, -1,  1), Vector3f(0, 1, 0) },
    { Vector3f(-1, -1,  1), Vector3f(0, 1, 0) }
};

//------------------------------------------------------------------------

App::App(void)
{
    if (static_instance != 0)
        fail("Attempting to create a second instance of App!");

    static_instance = this;

    static_assert(is_standard_layout<Vertex>::value, "struct Vertex must be standard layout to use offsetof");
}

//------------------------------------------------------------------------

App::~App()
{
    static_instance = 0;
}

//------------------------------------------------------------------------

void App::run(const filesystem::path savePNGAndTerminate)
{
#ifndef SOLUTION
    // Warn about cwd problems
    filesystem::path cwd = filesystem::current_path();
    cerr << "Current working directory is " << cwd << endl;
    if (!filesystem::is_directory(cwd / "assets")) {
        cerr << fmt::format("Current working directory \"{}\" does not contain an \"assets\" folder.\n", cwd.string())
            << "Make sure the executable gets run relative to the project root.\n";
    }
#endif

    // Initialize GLFW
    if (!glfwInit()) {
        fail("glfwInit() failed");
    }

    glfwSetErrorCallback(error_callback);

    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 3);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 3);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_REFRESH_RATE, 0);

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
    m_window = glfwCreateWindow(window_width, window_height, "Aalto CS-C3100 Computer Graphics, Fall 2025, Assignment 1", NULL, NULL);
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
    m_io->IniFilename = nullptr;                                 // Disable generation of imgui.ini for consistent behavior

    ImGui::StyleColorsDark();

    ImGui_ImplGlfw_InitForOpenGL(m_window, true);
    ImGui_ImplOpenGL3_Init("#version 330");

    // Keep track of previous callbacks for chaining
    default_key_callback = glfwSetKeyCallback(m_window, App::key_callback);
    default_mouse_button_callback = glfwSetMouseButtonCallback(m_window, App::mousebutton_callback);
    default_cursor_pos_callback = glfwSetCursorPosCallback(m_window, App::cursorpos_callback);
    default_drop_callback = glfwSetDropCallback(m_window, App::drop_callback);

    // generate vertex buffer objects, load shaders, etc.
    initRendering();

    // also loads corresponding font
    setUIScale(1.5f);

    vector<string> vecStatusMessages;

    unsigned int uFrameNumber = 0;

    // MAIN LOOP
    while (!glfwWindowShouldClose(m_window))
    {
        // This vector holds the strings that are printed out.
        // It's also passed to render(...) so you can output
        // your own debug information from there if you like.
        vecStatusMessages.clear();
        vecStatusMessages.push_back("Use arrow keys, PgUp/PgDn to move the model (R1), Home/End to rotate camera.");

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
        ImGui::Begin("Controls");
        // Model switching UI buttons
        if (ImGui::Button("Load Triangle Model"))
            m_state.scene_mode = "triangle";
        ImGui::SameLine(m_ui_scale * 150.f);
        if (ImGui::Button("Load Indexed Model"))
            m_state.scene_mode = "tetrahedron";
        if (ImGui::Button("Load Generated Cone"))
            m_state.scene_mode = "cone";
        ImGui::SameLine(m_ui_scale * 150.f);
        if (ImGui::Button("Load OBJ model (L)"))
            showObjLoadDialog();
        if (ImGui::Button("Load PLY model"))
            showPlyLoadDialog();
        if (ImGui::Button("Reload shaders"))
            initRendering();
        if (ImGui::Button("Take screenshot"))
        {
            auto tmp = takeScreenShot();
            auto png_path = filesystem::current_path() / "debug.png";
            tmp->exportPNG(png_path);
            cerr << "Wrote screenshot to " << png_path << endl;
        }
        ImGui::Checkbox("Shading mode (S)", &(bool&)m_state.shading_toggle);
        ImGui::Checkbox("Rotation (R)", &(bool&)m_state.is_rotating);
        ImGui::Checkbox("Virtual trackball (T)", &(bool&)m_state.trackball_toggle);
        ImGui::SliderFloat("Horizontal FOV", &(float&)m_state.fov_x_degree, 30.0f, 120.0f);


        ImGui::Text("Use function keys F1..F12 to load pre-saved states,");
        ImGui::Text("    Shift-F1..F12 for saving state snapshots, and");
        ImGui::Text("    Ctrl-F1..F12 for loading reference states.");
        ImGui::Text("    A/D to scale in x axix");
        ImGui::Text("    Q/E to rotate around y axis");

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

        // make sure keyboard input goes to the main window at startup
        if (uFrameNumber == 0)
            ImGui::SetWindowFocus(nullptr);

        ++uFrameNumber;
    }

    // Cleanup
    m_shader_program.reset(nullptr);

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();

    glfwDestroyWindow(m_window);
    glfwTerminate();
}

//------------------------------------------------------------------------

void App::render(const AppState& state, int window_width, int window_height, vector<string>& vecStatusMessages) const
{
    // handle scene change
    if (m_current_scene_mode != state.scene_mode)
    {
        if (state.scene_mode == "triangle")
            uploadGeometryToGPU(generateSingleTriangleMesh());
        else if (state.scene_mode == "tetrahedron")
            uploadGeometryToGPU(generateIndexedTetrahedronMesh());
        else if (state.scene_mode == "cone")
            uploadGeometryToGPU(generateConeMesh());
        else if (state.scene_mode.substr(0, 4) == "obj(")
        {
            string filename = state.scene_mode.substr(4, state.scene_mode.length() - 5);
            uploadGeometryToGPU(loadObjFile(filename));
        }
        else if (state.scene_mode.substr(0, 4) == "ply(")
        {
            string filename = state.scene_mode.substr(4, state.scene_mode.length() - 5);
            uploadGeometryToGPU(loadPlyFile(filename));
        }
        m_current_scene_mode = state.scene_mode;
    }

    vecStatusMessages.push_back(fmt::format("Current scene: {}", m_current_scene_mode));

    // Clear screen.
    glClearColor(0.3f, 0.3f, 0.3f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

    // Enable depth testing.
    glEnable(GL_DEPTH_TEST);

    // Tell OpenGL the size of the buffer we're rendering into.
    glViewport(0, 0, window_width, window_height);

    // Set up a matrix to transform from world space to clip space.
    // Clip space is a [-1, 1]^3 space where OpenGL expects things to be
    // when it starts drawing them.
    // We piece the transformation together by first constructing
    // a mapping from the camera to world space, inverting it to get
    // a world-to-camera mapping and following that by the camera-to-clip projection.

    // Our camera is aimed at origin, and orbits around origin at fixed distance.
    static const float camera_distance = 2.1f;
    Matrix4f camera_to_world(Matrix4f::Identity());
    Matrix3f camera_orientation = Matrix3f(AngleAxis<float>(-state.camera_rotation_angle, Vector3f(0, 1, 0)));
    camera_orientation = state.trackball_current_rotation * state.y_current_rotation * camera_orientation;

    camera_to_world.block(0, 0, 3, 3) = camera_orientation.inverse();
    camera_to_world.block(0, 3, 3, 1) = camera_orientation.inverse() * Vector3f { 0.0f, 0.0f, -camera_distance };;

    // Simple perspective.
    float aspect = float(window_width) / float(window_height);
    static const float fnear = 0.1f, ffar = 4.0f;

    // Construct projection matrix (mapping from camera to clip space).
    Matrix4f camera_to_clip(Matrix4f::Identity());

    // Sx -> 1 / tan(fov_x/2)
    // Sy -> 1 / tan(fov_y/2)
    // Sy = Sx / aspect

    float fov_x_rad = state.fov_x_degree * EIGEN_PI / 180.0f;
    float fov_y_rad = 2.0f * atanf(tanf(0.5f * fov_x_rad) * aspect);

    float Sx = 1.0f / tan(0.5f * fov_x_rad) / aspect;
    float Sy = Sx * aspect;

    //float Sy_check = 1.0f / tan(0.5f * fov_y_rad);
    //float Sx_check = Sy_check / aspect;


    camera_to_clip(0, 0) = Sx;
    camera_to_clip(1, 1) = Sy;


    //camera_to_clip(0, 0) = min(1.f / aspect, 1.0f);
    //camera_to_clip(1, 1) = min(aspect, 1.0f);
    camera_to_clip.col(2) = Vector4f(0, 0, (ffar + fnear) / (ffar - fnear), 1);
    camera_to_clip.col(3) = Vector4f(0, 0, -2 * ffar * fnear / (ffar - fnear), 0);

    Matrix4f world_to_clip = camera_to_clip * camera_to_world.inverse();

    // Set active shader program.
    m_shader_program->use();
    //glUniform1i(m_gl.shading_toggle_uniform, shading_toggle_);
    m_shader_program->setUniform("bShading", state.shading_toggle ? 1 : 0);
    //glUniformMatrix4fv(m_gl.view_to_clip_uniform, 1, GL_FALSE, world_to_clip.data());
    m_shader_program->setUniform("uWorldToClip", world_to_clip);

    // Draw the reference plane. It is already in world coordinates.
    Matrix4f identity = Matrix4f::Identity();
    //glUniformMatrix4fv(m_gl.world_to_view_uniform, 1, GL_FALSE, identity.data());
    m_shader_program->setUniform("uModelToWorld", identity);
    Matrix3f identity3 = Matrix3f::Identity();
    m_shader_program->setUniform("uNormalMatrix", identity3);

    glBindVertexArray(m_gl.static_vao);
    glDrawArrays(GL_TRIANGLES, 0, SIZEOF_ARRAY(reference_plane_data));

    if (state.is_rotating) {
        const float rotation_speed = 0.05f * EIGEN_PI;
        float delta_time = const_cast<Timer&>(m_timer).getElapsed();
        const_cast<Timer&>(m_timer).start();
        const_cast<AppState&>(state).model_rotation_y += rotation_speed * delta_time;
    }
    else {
        const_cast<Timer&>(m_timer).unstart();
    }


    // YOUR CODE HERE (R1)
    // Set the model space -> world space transform to translate the model according to user input.
    Matrix4f modelToWorld = Matrix4f::Identity();
    //modelToWorld.block<3, 1>(0, 3) = state.model_translation;

    auto T = Affine3f(Translation3f(state.model_translation));
    auto R = Affine3f(AngleAxisf(state.model_rotation_y, Vector3f(0, 1, 0)));
    auto S = Affine3f(Scaling(state.model_scale));

    modelToWorld = (T * R * S).matrix();

    Matrix3f normalMatrix = modelToWorld.block<3, 3>(0, 0).inverse().transpose();
    m_shader_program->setUniform("uNormalMatrix", normalMatrix);

    // Draw the model with your model-to-world transformation.
    //glUniformMatrix4fv(m_gl.world_to_view_uniform, 1, GL_FALSE, modelToWorld.data());
    m_shader_program->setUniform("uModelToWorld", modelToWorld);
    glBindVertexArray(m_gl.dynamic_vao);
    glDrawArrays(GL_TRIANGLES, 0, (GLsizei)m_vertex_count);

    // Undo our bindings.
    glBindVertexArray(0);
    glUseProgram(0);

    // Show status messages. You may find it useful to show some debug information in a message.
    Vector3f camPos = camera_to_world.block(0, 3, 3, 1);
    vecStatusMessages.push_back(fmt::format("Camera is at ({:.2f} {:.2f} {:.2f}) looking towards origin.",
        camPos(0), camPos(1), camPos(2)));
}

//------------------------------------------------------------------------

void App::handleKeypress(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (action == GLFW_PRESS || action == GLFW_REPEAT)
    {
        // YOUR CODE HERE (R1)
        // React to user input and move the model.
        // See https://www.glfw.org/docs/3.4/group__keys.html for more key codes.
        // Visual Studio tip: you can right-click an identifier like GLFW_KEY_HOME
        // and "Go to definition" to jump directly to where the identifier is defined.

        if (key == GLFW_KEY_UP)
            m_state.model_translation += Vector3f(0, 0.03, 0);
        else if (key == GLFW_KEY_DOWN)
            m_state.model_translation += Vector3f(0, -0.03, 0);
        else if (key == GLFW_KEY_LEFT)
            m_state.model_translation += Vector3f(-0.03, 0, 0);
        else if (key == GLFW_KEY_RIGHT)
            m_state.model_translation += Vector3f(0.03, 0, 0);
        else if (key == GLFW_KEY_PAGE_UP)
            m_state.model_translation += Vector3f(0, 0, 0.03);
        else if (key == GLFW_KEY_PAGE_DOWN)
            m_state.model_translation += Vector3f(0, 0, -0.03);

        else if (key == GLFW_KEY_Q)
            m_state.model_rotation_y -= 0.05 * EIGEN_PI;
        else if (key == GLFW_KEY_E)
            m_state.model_rotation_y += 0.05 * EIGEN_PI;
        else if (key == GLFW_KEY_A)
            m_state.model_scale.x() = std::max(0.01f, m_state.model_scale.x() - 0.03f);
        else if (key == GLFW_KEY_D)
            m_state.model_scale.x() += 0.03f;

        else if (key == GLFW_KEY_R)
            m_state.is_rotating = !m_state.is_rotating;
        else if (key == GLFW_KEY_T)
            m_state.trackball_toggle = !m_state.trackball_toggle;

        else if (key == GLFW_KEY_O)
            decreaseUIScale();
        else if (key == GLFW_KEY_P)
            increaseUIScale();
        else if (key == GLFW_KEY_HOME)
            m_state.camera_rotation_angle -= 0.05 * EIGEN_PI;
        else if (key == GLFW_KEY_END)
            m_state.camera_rotation_angle += 0.05 * EIGEN_PI;
        else if (key == GLFW_KEY_SPACE)
            cout << nlohmann::json(m_state).dump(4) << "\n";
        else if (key == GLFW_KEY_L)
            showObjLoadDialog();
        else if (key == GLFW_KEY_S)
            m_state.shading_toggle = !m_state.shading_toggle;
        else if (key == GLFW_KEY_EQUAL)
            m_state.model_translation = Vector3f::Zero();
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
}

//------------------------------------------------------------------------

void App::handleMouseButton(GLFWwindow* window, int button, int action, int mods)
{
    // EXTRA: you can put your mouse controls here.
    // See GLFW Input documentation for details.
    if (action == GLFW_PRESS && button == GLFW_MOUSE_BUTTON_LEFT) {
        if (m_state.trackball_toggle) {
            m_state.trackball_active = true;
        }
        else {
            m_state.press_active = true;
        }

    }
    else if (action == GLFW_RELEASE && button == GLFW_MOUSE_BUTTON_LEFT) {
        if (m_state.trackball_toggle) {
            m_state.trackball_active = false;
        }
        else {
            m_state.press_active = false;
        }
    }
}

void App::handleMouseMovement(GLFWwindow* window, double xpos, double ypos)
{
    double xpos_prev = m_state.last_mouse_position.x();
    double ypos_prev = m_state.last_mouse_position.y();
    m_state.last_mouse_position = Vector2d(xpos, ypos);

    if (m_state.trackball_toggle && m_state.trackball_active) {
        int width, height;
        glfwGetFramebufferSize(m_window, &width, &height);
        double x_norm, y_norm, z_norm;
        x_norm = (2.0f * xpos / width) - 1.0f;
        y_norm = 1.0f - (2.0f * ypos / height);

        double x_prev_norm, y_prev_norm, z_prev_norm;
        x_prev_norm = (2.0f * xpos_prev / width) - 1.0f;
        y_prev_norm = 1.0f - (2.0f * ypos_prev / height);

        if (x_norm * x_norm + y_norm * y_norm > 1.0) {
            double length = sqrt(x_norm * x_norm + y_norm * y_norm);
            x_norm /= length;
            y_norm /= length;
            z_norm = 0.0f;
        }
        else {
            z_norm = sqrt(1.0f - x_norm * x_norm - y_norm * y_norm);
        }

        if (x_prev_norm * x_prev_norm + y_prev_norm * y_prev_norm > 1.0) {
            double length = sqrt(x_prev_norm * x_prev_norm + y_prev_norm * y_prev_norm);
            x_prev_norm /= length;
            y_prev_norm /= length;
            z_prev_norm = 0.0f;
        }
        else {
            z_prev_norm = sqrt(1.0f - x_prev_norm * x_prev_norm - y_prev_norm * y_prev_norm);
        }

        Vector3f v_curr = Vector3f(x_norm, y_norm, z_norm);
        Vector3f v_prev = Vector3f(x_prev_norm, y_prev_norm, z_prev_norm);
        Vector3f axis = v_prev.cross(v_curr);
        axis.normalize();

        float angle = acos(v_prev.dot(v_curr));

        m_state.trackball_current_rotation = AngleAxisf(-angle, axis).toRotationMatrix() * m_state.trackball_current_rotation;

    }
    else {
        if (m_state.press_active) {
            int width, height;
            glfwGetFramebufferSize(m_window, &width, &height);
            m_state.y_current_rotation = 
                AngleAxisf(-0.5f * EIGEN_PI * ((xpos - xpos_prev) / height),
                Vector3f(0, 1, 0)).toRotationMatrix() * m_state.y_current_rotation;
        }
        else {
            return;
        }
    }
}

//------------------------------------------------------------------------

void App::handleDrop(GLFWwindow* window, int count, const char** paths)
{
    // only look at the last thing to be dropped
    if (strlen(paths[count - 1]) > 0)
    {
        string f(paths[count - 1]);
        for (unsigned int i = 0; i < f.length(); ++i)
            f[i] = tolower(f[i]);

        if (filesystem::path(f).extension() == ".obj")
            m_state.scene_mode = fmt::format("obj({})", absoluteToCwdRelativePath(filesystem::path(paths[count - 1])).generic_string());
        if (filesystem::path(f).extension() == ".ply")
            m_state.scene_mode = fmt::format("ply({})", absoluteToCwdRelativePath(filesystem::path(paths[count - 1])).generic_string());
    }
}

void App::handleScroll(GLFWwindow* window, double xoffset, double yoffset)
{
    return;
    // EXTRA: you can put your mouse wheel controls here.
    // See GLFW Input documentation for details.
    if (yoffset > 0)
        m_state.model_scale += Vector3f(0.03f, 0.03f, 0.03f);
    else if (yoffset < 0)
        m_state.model_scale = (m_state.model_scale - Vector3f(0.03f, 0.03f, 0.03f)).cwiseMax(Vector3f(0.01f, 0.01f, 0.01f));
}

//------------------------------------------------------------------------

void App::showObjLoadDialog()
{
    string filename = fileOpenDialog("OBJ model file", "obj");
    if (filename != "")
        m_state.scene_mode = fmt::format("obj({})", absoluteToCwdRelativePath(filesystem::path(filename)).generic_string());
}

void App::showPlyLoadDialog() {
    string filename = fileOpenDialog("PLY model file", "ply");
    if (filename != "")
        m_state.scene_mode = fmt::format("ply({})", absoluteToCwdRelativePath(filesystem::path(filename)).generic_string());
}

vector<App::Vertex> App::generateSingleTriangleMesh()
{
    static const Vertex triangle_data[] = {
        { Vector3f(0.0f,  0.5f, 0), Vector3f(0.0f, 0.0f, -1.0f) },
        { Vector3f(-0.5f, -0.5f, 0), Vector3f(0.0f, 0.0f, -1.0f) },
        { Vector3f(0.5f, -0.5f, 0), Vector3f(0.0f, 0.0f, -1.0f) }
    };
    vector<Vertex> vertices;
    for (auto const& v : triangle_data)
        vertices.push_back(v);
    return vertices;
}

vector<App::Vertex> App::unpackIndexedData(
    const vector<Vector3f>& positions,
    const vector<Vector3f>& normals,
    const vector<array<unsigned, 6>>& faces)
{
    vector<Vertex> vertices;

    // This is a 'range-for' loop which goes through all objects in the container 'faces'.
    // '&' gives us a reference to the object inside the container; if we omitted '&',
    // 'f' would be a copy of the object instead.
    // The compiler already knows the type of objects inside the container, so we can
    // just write 'auto' instead of having to spell out 'array<unsigned, 6>'.
    for (auto& f : faces) {

        // YOUR CODE HERE (R3)
        // Unpack the indexed data into a vertex array. For every face, you have to
        // create three vertices and add them to the vector 'vertices'.

        // f[0] is the index of the position of the first vertex
        // f[1] is the index of the normal of the first vertex
        // f[2] is the index of the position of the second vertex
        // ...
        Vertex v0, v1, v2;
        v0.position = positions[f[0]];
        v0.normal = normals[f[1]];
        v1.position = positions[f[2]];
        v1.normal = normals[f[3]];
        v2.position = positions[f[4]];
        v2.normal = normals[f[5]];
        vertices.push_back(v0);
        vertices.push_back(v1);
        vertices.push_back(v2);
    }

    return vertices;
};

// This is for testing your unpackIndexedData implementation.
// You should get a tetrahedron like in example.exe.
vector<App::Vertex> App::generateIndexedTetrahedronMesh() {
    static const Vector3f point_data[] = {
        Vector3f(0.0f, 0.407f, 0.0f),
        Vector3f(0.0f, -0.3f, -0.5f),
        Vector3f(0.433f, -0.3f, 0.25f),
        Vector3f(-0.433f, -0.3f, 0.25f),
    };
    static const Vector3f normal_data[] = {
        Vector3f(0.8165f, 0.3334f, -0.4714f),
        Vector3f(0.0f, 0.3334f, 0.9428f),
        Vector3f(-0.8165f, 0.3334f, -0.4714f),
        Vector3f(0.0f, -1.0f, 0.0f)
    };
    static const unsigned face_data[][6] = {
        {0, 0, 1, 0, 2, 0},
        {0, 2, 3, 2, 1, 2},
        {0, 1, 2, 1, 3, 1},
        {1, 3, 3, 3, 2, 3}
    };
    vector<Vector3f> points(point_data, point_data + SIZEOF_ARRAY(point_data));
    vector<Vector3f> normals(normal_data, normal_data + SIZEOF_ARRAY(normal_data));
    vector<array<unsigned, 6>> faces;
    for (auto arr : face_data) {
        array<unsigned, 6> f;
        copy(arr, arr + 6, f.begin());
        faces.push_back(f);
    }
    return unpackIndexedData(points, normals, faces);
}

// Generate an upright cone with tip at (0, 0, 0), a radius of 0.25 and a height of 1.0.
// You can leave the base of the cone open, like it is in example.exe.
vector<App::Vertex> App::generateConeMesh()
{
    static const float radius = 0.25f;
    static const float height = 1.0f;
    static const unsigned faces = 40;
    static const float angle_increment = 2 * EIGEN_PI / faces;

    // Empty array of Vertex structs; every three vertices = one triangle
    vector<Vertex> vertices;

    Vertex v0(Vertex::Zero());
    Vertex v1(Vertex::Zero());
    Vertex v2(Vertex::Zero());

    // Generate one face at a time
    for (auto i = 0u; i < faces; ++i) {
        // YOUR CODE HERE (R2)
        // Figure out the correct positions of the three vertices of this face.
        // v0.position = ...
        // Calculate the normal of the face from the positions and use it for all vertices.
        // v0.normal = v1.normal = v2.normal = ...;
        //
        // Some hints:
        // - Try just making a triangle in fixed coordinates at first.
        // - "FW::cos(angle_increment * i) * radius" gives you the X-coordinate
        //    of the ith vertex at the base of the cone. Z-coordinate is very similar.
        // - For the normal calculation, you'll want to use the cross() function for
        //   cross product, and Vector3f's .normalized() or .normalize() methods.

        v0.position = Vector3f(0, 0, 0);
        v1.position = Vector3f(cos(angle_increment * i) * radius, -height, sin(angle_increment * i) * radius);
        v2.position = Vector3f(cos(angle_increment * (i + 1)) * radius, -height, sin(angle_increment * (i + 1)) * radius);

        v0.normal = v1.normal = v2.normal = (-(v1.position - v0.position).cross(v2.position - v0.position)).normalized();

        // Then we add the vertices to the array.
        // .push_back() grows the size of the vector by one, copies its argument,
        // and places the copy at the back of the vector.
        vertices.push_back(v0); vertices.push_back(v1); vertices.push_back(v2);
    }
    return vertices;
}

void App::uploadGeometryToGPU(const std::vector<Vertex>& vertices) const {
    // Load the vertex buffer to GPU.
    glBindBuffer(GL_ARRAY_BUFFER, m_gl.dynamic_vertex_buffer);
    glBufferData(GL_ARRAY_BUFFER, sizeof(Vertex) * vertices.size(), vertices.data(), GL_STATIC_DRAW);
    m_vertex_count = vertices.size();
    glBindBuffer(GL_ARRAY_BUFFER, 0);
}


void App::initRendering()
{
    // are we doing this for the first time at program startup?
    // if yes, errors are fatal. Otherwise try to fail gracefully without crashing.
    bool bFirstTime = m_gl.dynamic_vao == 0;

    // Compile and link the shader program.
    // This shader program will be used to draw everything except the user interface.
    // It consists of one vertex shader and one fragment shader.
    string vertex_shader, pixel_shader;
    try
    {
        vertex_shader = loadTextFile("src/vertex_shader.glsl");
        pixel_shader = loadTextFile("src/pixel_shader.glsl");
    }
    catch (std::runtime_error& e)
    {
        if (bFirstTime)
            fail(e.what());
        else
        {
            cerr << "Error loading shaders: " << e.what() << endl;
            return;
        }
    }
    vector<string> vecErrors;
    auto tentative_shader = compileAndLinkShaders(vertex_shader, pixel_shader, vecErrors, m_vertex_input_mapping);
    if (!tentative_shader) {
        string err = "Shader compilation failed:\n";
        for (auto& s : vecErrors)
            err += s + "\n";
        if (bFirstTime)
            fail(err.c_str());
        else
        {
            cerr << "Error compiling or linking shaders:" << endl << err << endl;
            return;
        }
    }

    // take ownership of newly compiled shader
    m_shader_program.swap(tentative_shader);
    // force reload of scene on next render if shader was changed, just in case vertex formatting has changed
    m_current_scene_mode = "";

    if (m_gl.static_vao != 0)
    {
        assert(m_gl.dynamic_vao != 0);
        assert(m_gl.static_vertex_buffer != 0);
        assert(m_gl.dynamic_vertex_buffer != 0);

        glDeleteVertexArrays(1, &m_gl.static_vao);
        glDeleteVertexArrays(1, &m_gl.dynamic_vao);
        glDeleteBuffers(1, &m_gl.static_vertex_buffer);
        glDeleteBuffers(1, &m_gl.dynamic_vertex_buffer);
    }

    // Create vertex attribute objects and buffers for vertex data.
    glGenVertexArrays(1, &m_gl.static_vao);
    glGenVertexArrays(1, &m_gl.dynamic_vao);
    glGenBuffers(1, &m_gl.static_vertex_buffer);
    glGenBuffers(1, &m_gl.dynamic_vertex_buffer);

    // Set up vertex attribute object for static data.
    glBindVertexArray(m_gl.static_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_gl.static_vertex_buffer);
    glEnableVertexAttribArray(m_vertex_input_mapping["aPosition"]);
    glVertexAttribPointer(m_vertex_input_mapping["aPosition"], 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)0);
    glEnableVertexAttribArray(m_vertex_input_mapping["aNormal"]);
    glVertexAttribPointer(m_vertex_input_mapping["aNormal"], 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)offsetof(Vertex, normal));

    // Load the static data to the GPU; needs to be done only once.
    glBufferData(GL_ARRAY_BUFFER, sizeof(Vertex) * SIZEOF_ARRAY(reference_plane_data), reference_plane_data, GL_STATIC_DRAW);

    // Set up vertex attribute object for dynamic data. We'll load the actual data later, whenever the model changes.
    glBindVertexArray(m_gl.dynamic_vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_gl.dynamic_vertex_buffer);
    glEnableVertexAttribArray(m_vertex_input_mapping["aPosition"]);
    glVertexAttribPointer(m_vertex_input_mapping["aPosition"], 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)0);
    glEnableVertexAttribArray(m_vertex_input_mapping["aNormal"]);
    glVertexAttribPointer(m_vertex_input_mapping["aNormal"], 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (GLvoid*)offsetof(Vertex, normal));
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}

//------------------------------------------------------------------------

vector<App::Vertex> App::loadObjFile(const filesystem::path& filename) {
    vector<Vector3f> positions, normals;
    vector<array<unsigned, 6>> faces;

    // Open input file stream for reading.
    ifstream input(filename, ios::in);

    if (!input.is_open())
    {
        cerr << "Error opening " << filename << "!" << endl;
        return vector<App::Vertex>();
    }

    // Read the file line by line.
    string line;
    while (getline(input, line)) {
        // Replace any '/' characters with spaces ' ' so that all of the
        // values we wish to read are separated with whitespace.
        for (auto& c : line)
            if (c == '/')
                c = ' ';

        // Temporary objects to read data into.
        array<unsigned, 6>  f; // Face index array
        Vector3f               v;
        string              s;

        // Create a stream from the string to pick out one value at a time.
        istringstream        iss(line);

        // Read the first token from the line into string 's'.
        // It identifies the type of object (vertex or normal or ...)
        iss >> s;

        if (s == "v") { // vertex position
            // YOUR CODE HERE (R4)
            // Read the three vertex coordinates (x, y, z) into 'v'.
            // Store a copy of 'v' in 'positions'.
            // See std::vector documentation for push_back.
            iss >> v(0) >> v(1) >> v(2);
            positions.push_back(v);
        }
        else if (s == "vn") { // normal
            // YOUR CODE HERE (R4)
            // Similar to above.
            iss >> v(0) >> v(1) >> v(2);
            normals.push_back(v);
        }
        else if (s == "f") { // face
            // YOUR CODE HERE (R4)
            // Read the indices representing a face and store it in 'faces'.
            // The data in the file is in the format
            // f v1/vt1/vn1 v2/vt2/vn2 ...
            // where vi = vertex index, vti = texture index, vni = normal index.
            //
            // Remember we already replaced the '/' characters with whitespaces.
            //
            // Since we are not using textures in this exercise, you can ignore
            // the texture indices by reading them into a temporary variable.

            unsigned sink; // Temporary variable for reading the unused texture indices.

            iss >> f[0] >> sink >> f[1]
                >> f[2] >> sink >> f[3]
                >> f[4] >> sink >> f[5];

            // Note that in C++ we index things starting from 0, but face indices in OBJ format start from 1.
            // If you don't adjust for that, you'll index past the range of your vectors and get a crash.

            for (auto& index : f)
                --index;

            faces.push_back(f);

            // It might be a good idea to print the indices to see that they were read correctly.
            // cerr << f[0] << " " << f[1] << " " << f[2] << " " << f[3] << " " << f[4] << " " << f[5] << endl;
        }
    }
    //common_ctrl_.message(("Loaded mesh from " + filename).c_str());
    return unpackIndexedData(positions, normals, faces);
}


vector<App::Vertex> App::loadPlyFile(const filesystem::path& filename)
{
    enum class PlyFormat {
        ASCII,
        BINARY_LITTLE_ENDIAN,
        //BINARY_BIG_ENDIAN
    };

    PlyFormat ply_format = PlyFormat::ASCII;

    vector<Vector3f> positions, normals;
    vector<array<unsigned, 6>> faces;

    ifstream input(filename, ios::in | ios::binary);
    if (!input.is_open()) {
        cerr << "Error opening " << filename << "!" << endl;
        return vector<App::Vertex>();
    }

    string line;
    int vertices_num = 0, faces_num = 0;
    int vertex_stride = 0;
    int pos_offset = -1, norm_offset = -1;
    bool in_vertex = false, in_face = false;
    while (getline(input, line)) {
        if (line == "end_header")
            break;

        istringstream iss(line);
        string token;
        iss >> token;

        if (token == "format") {
            string format;
            iss >> format;
            if (format == "ascii")
                ;
            else if (format == "binary_little_endian")
                ply_format = PlyFormat::BINARY_LITTLE_ENDIAN;
            else {
                cerr << "Unsupported PLY format: " << format << endl;
                return vector<App::Vertex>();
            }
        }
        else if (token == "element") {
            string element_type;
            iss >> element_type;
            if (element_type == "vertex") {
                iss >> vertices_num;
                in_vertex = true;
            }
            else if (element_type == "face") {
                iss >> faces_num;
                in_vertex = false;
            }
        }
        else if (token == "property") {
            if (in_vertex) {
                string type, name;
                iss >> type >> name;
                if (name == "x") pos_offset = vertex_stride;
                if (name == "nx") norm_offset = vertex_stride;

                if (type == "float" || type == "float32") vertex_stride += 4;
                else if (type == "double" || type == "float64") vertex_stride += 8;
                else if (type == "int" || type == "int32") vertex_stride += 4;
                else if (type == "uint" || type == "uint32") vertex_stride += 4;
                else if (type == "short" || type == "int16") vertex_stride += 2;
                else if (type == "ushort" || type == "uint16") vertex_stride += 2;
                else if (type == "char" || type == "int8") vertex_stride += 1;
                else if (type == "uchar" || type == "uint8") vertex_stride += 1;
            }
            else if (in_face) {
                // ignore this for now
                // assume "property list uchar int vertex_indices"
            }
        }

    }

    if (ply_format == PlyFormat::ASCII) {
        for (int i = 0; i < vertices_num; ++i) {
            getline(input, line);
            istringstream iss(line);
            Vector3f p(0, 0, 0), n(0, 0, 0);
            iss >> p(0) >> p(1) >> p(2);
            positions.push_back(p);
            if (norm_offset >= 0) {
                iss >> n(0) >> n(1) >> n(2);
            }
            normals.push_back(n);
        }
        for (int i = 0; i < faces_num; ++i) {
            getline(input, line);
            istringstream iss(line);
            int num;
            iss >> num;
            if (num == 3) {
                array<unsigned, 6> f;
                unsigned idx0, idx1, idx2;
                iss >> idx0 >> idx1 >> idx2;
                f[0] = idx0; f[1] = idx0;
                f[2] = idx1; f[3] = idx1;
                f[4] = idx2; f[5] = idx2;
                faces.push_back(f);
            }
        }
    }
    else if (ply_format == PlyFormat::BINARY_LITTLE_ENDIAN) {
        vector<char> buffer(vertex_stride);
        for (long i = 0; i < vertices_num; ++i) {
            input.read(buffer.data(), vertex_stride);
            Vector3f p(0, 0, 0), n(0, 0, 0);

            if (pos_offset != -1) {
                p = *reinterpret_cast<Vector3f*>(buffer.data() + pos_offset);
            }
            if (norm_offset != -1) {
                n = *reinterpret_cast<Vector3f*>(buffer.data() + norm_offset);
            }
            positions.push_back(p);
            normals.push_back(n);
        }

        for (long i = 0; i < faces_num; ++i) {
            unsigned char num;
            input.read(reinterpret_cast<char*>(&num), sizeof(unsigned char));

            if (num == 3) {
                unsigned int idx[3];
                input.read(reinterpret_cast<char*>(idx), 3 * sizeof(unsigned int));

                array<unsigned, 6> f;
                f[0] = idx[0]; f[1] = idx[0];
                f[2] = idx[1]; f[3] = idx[1];
                f[4] = idx[2]; f[5] = idx[2];
                faces.push_back(f);
            }
        }
    }


    return unpackIndexedData(positions, normals, faces);
}