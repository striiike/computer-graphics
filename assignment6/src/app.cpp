
#define TINYGLTF_IMPLEMENTATION
#define STB_IMAGE_IMPLEMENTATION
#define STB_IMAGE_WRITE_IMPLEMENTATION
#include "tiny_gltf.h"

#include <filesystem>
#include <iostream>
#include <set> // std::set

#include "im3d.h"
#include "im3d_math.h"
#include "implot.h"
#include "lodepng.h"

#include "app.h"

#include "fmt/core.h"
#include "Utils.h"

#ifndef CS3100_TTF_PATH
#define CS3100_TTF_PATH "roboto_mono.ttf"
#endif

using std::cout, std::max;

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

static Matrix3f getOrientation(const Vector3f& forward, const Vector3f& up)
{
    Matrix3f r;
    r.col(2) = forward.normalized();
    r.col(0) = up.cross(r.col(2)).normalized();
    r.col(1) = r.col(2).cross(r.col(0)).normalized();
    return r;
}

App::App(void)
{
    if (static_instance != 0)
        fail("Attempting to create a second instance of App!");

    static_instance = this;
}

void App::run(const std::filesystem::path savePNGAndTerminate)
{
    // Warn about cwd problems
    std::filesystem::path cwd = std::filesystem::current_path();
    if (!std::filesystem::is_directory(cwd / "assets")) {
        cout << fmt::format("Current working directory \"{}\" does not contain an \"assets\" folder.\n", cwd.string())
             << "Make sure the executable gets run relative to the project root.\n";
        return;
    }

    static_assert(std::is_standard_layout<VertexPNTT>::value, "struct Vertex must be standard layout to use offsetof");

    // Initialize GLFW
    if (!glfwInit())
        fail("glfwInit() failed");

    glfwSetErrorCallback(error_callback);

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
    m_window = glfwCreateWindow(window_width, window_height, "CS-C3100 Computer Graphics, Assignment 6", NULL, NULL);
    if (!m_window)
    {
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
    default_key_callback = glfwSetKeyCallback(m_window, App::key_callback);
    default_mouse_button_callback = glfwSetMouseButtonCallback(m_window, App::mousebutton_callback);
    default_cursor_pos_callback = glfwSetCursorPosCallback(m_window, App::cursorpos_callback);
    default_drop_callback = glfwSetDropCallback(m_window, App::drop_callback);
    default_scroll_callback = glfwSetScrollCallback(m_window, App::scroll_callback);

    if (!Im3d_Init())
        fail("Error initializing Im3d!");

    // Initialize rendering and load initial scene through update_render_cache
    initRendering();
    m_rendererCache.shaders_compiled = true;
    
    // Initialize state with default scene
    m_state.scene_file = "assets/gltf/DamagedHelmet.glb";
    update_render_cache(m_state);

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

        // Start ImGui frame
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        // For MacOS's weird display scaling
        auto s = m_io->DisplayFramebufferScale;
        float xscale = s.x;
        float yscale = s.y;

        int width, height;
        const int gui_width = 400;
        glfwGetFramebufferSize(m_window, &width, &height);
        m_gui_offset = gui_width * xscale;
        int render_width = width - m_gui_offset;

        ImGui::SetNextWindowPos(ImVec2(gui_width, 0));
        ImGui::SetNextWindowSize(ImVec2(render_width, height));
        ImGui::SetNextWindowBgAlpha(0.0f);
        ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
        ImGui::Begin("Render surface", 0, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoInputs);

        // Set render area window
        m_viewportX = gui_width * xscale;
        m_viewportY = 0;
        m_viewportW = render_width;
        m_viewportH = height;
        glViewport(m_viewportX, m_viewportY, m_viewportW, m_viewportH);

        // Clear screen.
        glClearColor(0.3f, 0.3f, 0.3f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

        if ( m_rendererCache.shaderProgram != nullptr )
        {
            m_state.camera.SetDimensions(render_width, height);
            m_state.camera.SetViewport(0, 0, render_width, height);
            m_state.camera.SetPerspective(50);
            render(m_state, render_width, height, vecStatusMessages);
        }
        else
        {
            float h = 0.0f;
            float w = 0.0f;
            for (const string& s : m_rendererCache.shaderCompilationErrors)
            {
                ImVec2 textSize = ImGui::CalcTextSize(s.c_str());
                w = max(w, textSize.x);
                h = h + textSize.y;
            }
            float line_start = render_width / 2.0f - w / 2.0f;
            ImGui::SetCursorPos(ImVec2(line_start, height / 2.0f - h / 2.0f));
            for (const string& s : m_rendererCache.shaderCompilationErrors)
            {
                ImGui::SetCursorPosX(line_start);
                ImGui::Text("%s", s.c_str());
            }
        }

        ImGui::End();

        // check if we are to grab the pixels to a file and terminate
        if (!savePNGAndTerminate.empty())
        {
            auto tmp = takeScreenShot();
            tmp->exportPNG(savePNGAndTerminate);
            break;
        }

        ImGui::PopStyleVar();

        // Begin GUI window
        ImGui::SetNextWindowPos(ImVec2(0, 0));
        ImGui::SetNextWindowSize(ImVec2(gui_width, height));
        ImGui::SetNextWindowBgAlpha(1.0f);
        if (ImGui::Begin("Controls", 0, ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove))
        {
			int width = 256;

			ImGui::SetNextItemWidth(width);
			ImGui::Checkbox("Render wireframe", &m_state.wireframe);
			ImGui::SetNextItemWidth(width);
			ImGui::Checkbox("Use base color texture", &m_state.use_base_color_texture);
			ImGui::SetNextItemWidth(width);
			ImGui::Checkbox("Use metallic-roughness texture", &m_state.use_metallic_roughness_texture);
			ImGui::SetNextItemWidth(width);
			ImGui::Checkbox("Use normal map", &m_state.use_normal_map);
            ImGui::SetNextItemWidth(width);
            ImGui::Checkbox("Use shadow maps", &m_state.shadows);

            ImGui::SetNextItemWidth(96);
            ImGui::Checkbox("Override##roughness", &m_state.override_roughness);
            ImGui::SameLine(128);
            ImGui::SetNextItemWidth(128);
            ImGui::SliderFloat("Roughness", &m_state.roughness, 0.0f, 1.0f);
            
            ImGui::SetNextItemWidth(96);
            ImGui::Checkbox("Override##metallic", &m_state.override_metallic);
            ImGui::SameLine(128);
            ImGui::SetNextItemWidth(128);
            ImGui::SliderFloat("Metallic", &m_state.metallic, 0.0f, 1.0f);

            ImGui::SetNextItemWidth(width);
            ImGui::SliderFloat("Exposure", &m_state.exposure, 0.5f, 10.0f);
            ImGui::SetNextItemWidth(width);
            ImGui::Checkbox("PBR Neutral tone mapping", &m_state.use_tone_mapping);
            ImGui::SetNextItemWidth(width);
            ImGui::Checkbox("World space lighting", &m_state.use_world_space_lighting);

            if (ImGui::TreeNodeEx("Debug visualizations", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::SetNextItemWidth(width);
                if (ImGui::RadioButton("Mode 0 (full PBR shader)", m_state.render_mode == 0))
                    m_state.render_mode = 0;
                ImGui::SetNextItemWidth(width);
                if (ImGui::RadioButton("Mode 1 (base color) - R1", m_state.render_mode == 1))
                    m_state.render_mode = 1;
                ImGui::SetNextItemWidth(width);
                if (ImGui::RadioButton("Mode 2 (metallic) - R1", m_state.render_mode == 2))
                    m_state.render_mode = 2;
                ImGui::SetNextItemWidth(width);
                if (ImGui::RadioButton("Mode 3 (roughness) - R1", m_state.render_mode == 3))
                    m_state.render_mode = 3;
                ImGui::SetNextItemWidth(width);
                if (ImGui::RadioButton("Mode 4 (GGX distribution D) - R2", m_state.render_mode == 4))
                    m_state.render_mode = 4;
                ImGui::SetNextItemWidth(width);
                if (ImGui::RadioButton("Mode 5 (GGX geometry G) - R3", m_state.render_mode == 5))
                    m_state.render_mode = 5;
                ImGui::SetNextItemWidth(width);
                if (ImGui::RadioButton("Mode 6 (Fresnel F) - R4", m_state.render_mode == 6))
                    m_state.render_mode = 6;
                ImGui::SetNextItemWidth(width);
                if (ImGui::RadioButton("Mode 7 (normal map texture)", m_state.render_mode == 7))
                    m_state.render_mode = 7;
                ImGui::SetNextItemWidth(width);
                if (ImGui::RadioButton("Mode 8 (final normal)", m_state.render_mode == 8))
                    m_state.render_mode = 8;
                ImGui::TreePop();
            }

            if (ImGui::TreeNodeEx("Light & viewpoint control", ImGuiTreeNodeFlags_DefaultOpen))
            {
                ImGui::Text("Camera");
                ImGui::SameLine(96);
                if (ImGui::RadioButton("View", m_state.viewpoint == 0))
                    m_state.viewpoint = 0;
                for (unsigned int i = 0; i < m_rendererCache.lights.size(); ++i)
                {
                    ImGui::Text("%s", fmt::format("Light {}", i + 1).c_str());
                    ImGui::SameLine(96);
                    if (ImGui::RadioButton(fmt::format("View##{}", i).c_str(), m_state.viewpoint == i + 1))
                        m_state.viewpoint = i + 1;
                    ImGui::SameLine(96 + 96);
                    bool b = m_rendererCache.lights[i].first.isEnabled();
                    if (ImGui::Checkbox(fmt::format("Active##{}", i).c_str(), &b))
                        m_rendererCache.lights[i].first.setEnabled(b);
                }
                ImGui::Text("Sh. eps");
                ImGui::SameLine(96);
                ImGui::SliderFloat("##shadoweps", &m_state.shadow_eps, -0.02f, 0.02f);
                ImGui::TreePop();
            }

            if (ImGui::Button("Take screenshot"))
            {
                auto tmp = takeScreenShot();
                auto png_path = std::filesystem::current_path() / "debug.png";
                tmp->exportPNG(png_path);
                std::cerr << "Wrote screenshot to " << png_path << "\n";
            }

            ImGui::Text("Use function keys F1..F12 to load pre-saved states,");
            ImGui::Text("    Shift-F1..F12 for saving state snapshots, and");
            ImGui::Text("    Ctrl-F1..F12 for loading reference states.");

            // Draw the status messages in the current list
            // Note that you can add them from inside render(...)
			//Matrix4f C = m_state.camera.GetWorldToView().inverse();
			//vecStatusMessages.push_back(fmt::format("Camera at ({:.2f}, {:.2f}, {:.2f})\n looking at ({:.2f}, {:.2f}, {:.2f})",
			//	C(0, 3), C(1, 3), C(2, 3), C(0, 2), C(1, 2), C(2, 2)));
            vecStatusMessages.push_back("Mouse left + drag rotates");
            vecStatusMessages.push_back("Mouse right + drag zooms");
            vecStatusMessages.push_back("Mouse middle + drag translates");
            vecStatusMessages.push_back(fmt::format("Application average {:.3f} ms/frame ({:.1f} FPS)", 1000.0f / m_io->Framerate, m_io->Framerate));
            //vecStatusMessages.push_back("Home/End and mouse drag rotate camera");
            for (const string& msg : vecStatusMessages)
            {
                ImGui::SetNextItemWidth(width);
                ImGui::Text("%s", msg.c_str());
            }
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

//------------------------------------------------------------------------

App::~App(void)
{
}

//------------------------------------------------------------------------

void App::render(const AppState& state, int width, int height, vector<string>& vecStatusMessages) const
{
    // Update cache before rendering (const_cast needed since render() is const but cache is mutable)
    const_cast<App*>(this)->update_render_cache(state);
    
    // No mesh => skip.
    if (m_rendererCache.submeshes.empty())
    {
        vecStatusMessages.push_back("No scene loaded!");
        return;
    }

	// YOUR SHADOWS HERE: this is a good place to e.g. move the lights.
    for (auto& light : m_rendererCache.lights)
    {
        LightSource& l = light.first;
        l.setPosition(l.getStaticPosition());
        l.setOrientation(getOrientation(-l.getPosition(), Vector3f(0.0f, 1.0f, 0.0f)));
    }


	if (m_state.shadows)
	{
        glAssert(glBindVertexArray(m_rendererCache.gl.vao));
        glAssert(glBindBuffer(GL_ARRAY_BUFFER, m_rendererCache.gl.vertex_buffer));
        glAssert(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_rendererCache.gl.index_buffer));

        m_rendererCache.shadowMapShader->use();
		for (auto& lpair : m_rendererCache.lights)
		{
			auto& light = lpair.first;
			auto& shadowCtx = lpair.second;

			// Copy near and far distances from camera to light source
			light.setFar(100.0f);  // TODO
			light.setNear(0.1f);

			// Render light's shadow map
			light.renderShadowMap(m_rendererCache.submeshes, m_rendererCache.shadowMapShader.get(), shadowCtx, m_rendererCache.boundingbox_min, m_rendererCache.boundingbox_max);
		}

        glAssert(glBindBuffer(GL_ARRAY_BUFFER, 0));
        glAssert(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));
        glAssert(glBindVertexArray(0));

		// shadowmap sets its own viewport, so reset this back
		glViewport(m_viewportX, m_viewportY, m_viewportW, m_viewportH);
	}

    // Setup transformations.
    Matrix4f worldToCamera = m_state.camera.GetWorldToView();
    Matrix4f projection = m_state.camera.GetProjection();

    Matrix4f cameraToWorld = worldToCamera.inverse();
    vecStatusMessages.push_back(fmt::format("Camera at ({:.2f}, {:.2f}, {:.2f})",
        cameraToWorld(0, 3), cameraToWorld(1, 3), cameraToWorld(2, 3)));

    double mousex, mousey;
    glfwGetCursorPos(m_window, &mousex, &mousey);
    Im3d_NewFrame(m_window, width, height, worldToCamera, projection, 0.0f, mousex, mousey);

    // Initialize GL state.
    glEnable(GL_DEPTH_TEST);

    if (m_state.cull_mode == "none")
        glDisable(GL_CULL_FACE);
    else
    {
        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace((m_state.cull_mode == "cw") ? GL_CCW : GL_CW);
    }

    glPolygonMode(GL_FRONT_AND_BACK, (m_state.wireframe) ? GL_LINE : GL_FILL);

    // Render.

	renderWithShader(state, worldToCamera, projection);

    glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

	// visualize lights
	//for (const auto& l : m_rendererCache.lights)
	//	l.first.visualize();

    Im3d_EndFrame();
}

void App::loadGltf(const std::filesystem::path& gltfFile)
{
    cout << fmt::format("Loading GLTF file: {}\n", gltfFile.string());
    
    // Clear existing data
    m_rendererCache.submeshes.clear();
    m_rendererCache.vertices.clear();
    m_rendererCache.indices.clear();
    m_rendererCache.boundingbox_min = Vector3f(FLT_MAX, FLT_MAX, FLT_MAX);
    m_rendererCache.boundingbox_max = Vector3f(-FLT_MAX, -FLT_MAX, -FLT_MAX);

    // Load GLTF file
    tinygltf::Model model;
    tinygltf::TinyGLTF loader;
    string err, warn;
    
    bool ret = false;
    if (gltfFile.extension() == ".glb")
        ret = loader.LoadBinaryFromFile(&model, &err, &warn, gltfFile.string());
    else
        ret = loader.LoadASCIIFromFile(&model, &err, &warn, gltfFile.string());
    
    if (!warn.empty())
        cout << "GLTF Warning: " << warn << "\n";
    if (!err.empty())
        cout << "GLTF Error: " << err << "\n";
    if (!ret)
        fail("Failed to load GLTF file");
    
    cout << fmt::format("GLTF loaded: {} meshes, {} materials, {} textures\n",
                        model.meshes.size(), model.materials.size(), model.textures.size());
    
    // Helper lambda to get accessor data
    auto getAccessorData = [&](int accessorIdx) -> const unsigned char* {
        if (accessorIdx < 0) return nullptr;
        const auto& accessor = model.accessors[accessorIdx];
        const auto& bufferView = model.bufferViews[accessor.bufferView];
        const auto& buffer = model.buffers[bufferView.buffer];
        return buffer.data.data() + bufferView.byteOffset + accessor.byteOffset;
    };
    
    // Helper lambda to extract node transformation matrix
    auto getNodeTransform = [](const tinygltf::Node& node) -> Matrix4f {
        Matrix4f transform = Matrix4f::Identity();
        
        if (node.matrix.size() == 16) {
            // Node has a transformation matrix directly
            for (int i = 0; i < 4; ++i)
                for (int j = 0; j < 4; ++j)
                    transform(i, j) = static_cast<float>(node.matrix[j * 4 + i]);  // GLTF uses column-major
        } else {
            // Construct from translation, rotation, scale (TRS)
            Vector3f translation(0, 0, 0);
            if (node.translation.size() == 3)
                translation = Vector3f(node.translation[0], node.translation[1], node.translation[2]);
            
            Eigen::Quaternionf rotation = Eigen::Quaternionf::Identity();
            if (node.rotation.size() == 4)
                rotation = Eigen::Quaternionf(node.rotation[3], node.rotation[0], node.rotation[1], node.rotation[2]);  // w, x, y, z
            
            Vector3f scale(1, 1, 1);
            if (node.scale.size() == 3)
                scale = Vector3f(node.scale[0], node.scale[1], node.scale[2]);
            
            // Compose transformation: T * R * S
            Matrix4f T = Matrix4f::Identity();
            T.block<3, 1>(0, 3) = translation;
            
            Matrix4f R = Matrix4f::Identity();
            R.block<3, 3>(0, 0) = rotation.toRotationMatrix();
            
            Matrix4f S = Matrix4f::Identity();
            S(0, 0) = scale.x();
            S(1, 1) = scale.y();
            S(2, 2) = scale.z();
            
            transform = T * R * S;
        }
        
        return transform;
    };
    
    // Process all meshes (for now, iterate all nodes and flatten)
    // TODO: Support hierarchy in future
    const tinygltf::Scene& scene = model.scenes[model.defaultScene >= 0 ? model.defaultScene : 0];
    
    for (size_t nodeIdx : scene.nodes)
    {
        const tinygltf::Node& node = model.nodes[nodeIdx];
        if (node.mesh < 0) continue;
        
        // Extract node transformation
        Matrix4f nodeTransform = getNodeTransform(node);
        
        const tinygltf::Mesh& mesh = model.meshes[node.mesh];
        
        // Process each primitive in the mesh
        for (const auto& primitive : mesh.primitives)
        {
            SubMesh submesh;
            submesh.index_start = m_rendererCache.indices.size();
            
            // Get accessor indices for vertex attributes
            int posAccessor = primitive.attributes.count("POSITION") ? primitive.attributes.at("POSITION") : -1;
            int normAccessor = primitive.attributes.count("NORMAL") ? primitive.attributes.at("NORMAL") : -1;
            int uvAccessor = primitive.attributes.count("TEXCOORD_0") ? primitive.attributes.at("TEXCOORD_0") : -1;
            int tangentAccessor = primitive.attributes.count("TANGENT") ? primitive.attributes.at("TANGENT") : -1;
            
            if (posAccessor < 0)
                fail("GLTF primitive missing POSITION attribute");
            if (tangentAccessor < 0)
                cout << "WARNING: GLTF primitive missing TANGENT attribute! Normal mapping may not work correctly.\n";
            
            const auto& posAcc = model.accessors[posAccessor];
            size_t vertexCount = posAcc.count;
            
            // Get pointers to attribute data
            const float* positions = reinterpret_cast<const float*>(getAccessorData(posAccessor));
            const float* normals = normAccessor >= 0 ? reinterpret_cast<const float*>(getAccessorData(normAccessor)) : nullptr;
            const float* uvs = uvAccessor >= 0 ? reinterpret_cast<const float*>(getAccessorData(uvAccessor)) : nullptr;
            const float* tangents = tangentAccessor >= 0 ? reinterpret_cast<const float*>(getAccessorData(tangentAccessor)) : nullptr;
            
            // Load vertices
            size_t vertexBase = m_rendererCache.vertices.size();
            for (size_t i = 0; i < vertexCount; ++i)
            {
                VertexPNTT v;
                v.position = Vector3f(positions[i*3], positions[i*3+1], positions[i*3+2]);
                v.normal = normals ? Vector3f(normals[i*3], normals[i*3+1], normals[i*3+2]) : Vector3f(0, 1, 0);
                v.uv = uvs ? Vector2f(uvs[i*2], uvs[i*2+1]) : Vector2f(0, 0);
                v.tangent = tangents ? Vector4f(tangents[i*4], tangents[i*4+1], tangents[i*4+2], tangents[i*4+3]) : Vector4f(1, 0, 0, 1);
                
                m_rendererCache.vertices.push_back(v);
                
                // Update bounding box
                m_rendererCache.boundingbox_min = m_rendererCache.boundingbox_min.cwiseMin(v.position);
                m_rendererCache.boundingbox_max = m_rendererCache.boundingbox_max.cwiseMax(v.position);
            }
            
            // Load indices
            if (primitive.indices >= 0)
            {
                const auto& indexAcc = model.accessors[primitive.indices];
                const unsigned char* indexData = getAccessorData(primitive.indices);
                
                for (size_t i = 0; i < indexAcc.count; i += 3)
                {
                    Vector3i tri;
                    for (int j = 0; j < 3; ++j)
                    {
                        unsigned int idx = 0;
                        if (indexAcc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_SHORT)
                            idx = reinterpret_cast<const unsigned short*>(indexData)[i + j];
                        else if (indexAcc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_INT)
                            idx = reinterpret_cast<const unsigned int*>(indexData)[i + j];
                        else if (indexAcc.componentType == TINYGLTF_COMPONENT_TYPE_UNSIGNED_BYTE)
                            idx = indexData[i + j];
                        
                        tri[j] = vertexBase + idx;
                    }
                    m_rendererCache.indices.push_back(tri);
                }
                submesh.num_triangles = indexAcc.count / 3;
            }
            else
            {
                // No indices, create triangles from vertex list
                for (size_t i = 0; i < vertexCount; i += 3)
                {
                    m_rendererCache.indices.push_back(Vector3i(vertexBase + i, vertexBase + i + 1, vertexBase + i + 2));
                }
                submesh.num_triangles = vertexCount / 3;
            }
            
            // Load material
            if (primitive.material >= 0 && primitive.material < model.materials.size())
            {
                const auto& gltfMat = model.materials[primitive.material];
                const auto& pbr = gltfMat.pbrMetallicRoughness;
                
                submesh.material.baseColorFactor = Vector4f(
                    pbr.baseColorFactor[0],
                    pbr.baseColorFactor[1],
                    pbr.baseColorFactor[2],
                    pbr.baseColorFactor[3]
                );
                submesh.material.metallicFactor = pbr.metallicFactor;
                submesh.material.roughnessFactor = pbr.roughnessFactor;
                submesh.material.normalScale = gltfMat.normalTexture.scale;
                
                // Store texture indices
                submesh.material.baseColorTexture = pbr.baseColorTexture.index;
                submesh.material.metallicRoughnessTexture = pbr.metallicRoughnessTexture.index;
                submesh.material.normalTexture = gltfMat.normalTexture.index;
                submesh.material.occlusionTexture = gltfMat.occlusionTexture.index;
                submesh.material.emissiveTexture = gltfMat.emissiveTexture.index;
                
                submesh.material.emissiveFactor = Vector3f(
                    gltfMat.emissiveFactor[0],
                    gltfMat.emissiveFactor[1],
                    gltfMat.emissiveFactor[2]
                );
                
                submesh.material.alphaMode = gltfMat.alphaMode;
                submesh.material.alphaCutoff = gltfMat.alphaCutoff;
            }
            
            // Assign node transformation to this submesh
            submesh.object_to_world = nodeTransform;
            submesh.object_to_world.row(2) = -submesh.object_to_world.row(2); // Convert from right-handed to left-handed

            
            m_rendererCache.submeshes.push_back(submesh);
        }
    }
    
    cout << fmt::format("Loaded {} vertices, {} triangles, {} submeshes\n",
                        m_rendererCache.vertices.size(),
                        m_rendererCache.indices.size(),
                        m_rendererCache.submeshes.size());
    cout << fmt::format("Bounding box: ({:.2f}, {:.2f}, {:.2f}) - ({:.2f}, {:.2f}, {:.2f})\n",
                        m_rendererCache.boundingbox_min(0), m_rendererCache.boundingbox_min(1), m_rendererCache.boundingbox_min(2),
                        m_rendererCache.boundingbox_max(0), m_rendererCache.boundingbox_max(1), m_rendererCache.boundingbox_max(2));
    
    // Upload geometry to GPU
    glAssert(glBindBuffer(GL_ARRAY_BUFFER, m_rendererCache.gl.vertex_buffer));
    glAssert(glBufferData(GL_ARRAY_BUFFER, sizeof(VertexPNTT) * m_rendererCache.vertices.size(), m_rendererCache.vertices.data(), GL_STATIC_DRAW));
    glAssert(glBindBuffer(GL_ARRAY_BUFFER, 0));
    glAssert(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_rendererCache.gl.index_buffer));
    glAssert(glBufferData(GL_ELEMENT_ARRAY_BUFFER, sizeof(Vector3i) * m_rendererCache.indices.size(), m_rendererCache.indices.data(), GL_STATIC_DRAW));
    glAssert(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));
    
    // Load textures
    for (const auto& t : m_rendererCache.textures)
        glDeleteTextures(1, &t.second);
    m_rendererCache.textures.clear();
    
    // Determine which textures should be treated as sRGB vs linear
    // According to glTF spec:
    // - sRGB: baseColorTexture, emissiveTexture
    // - Linear: metallicRoughnessTexture, normalTexture, occlusionTexture
    std::set<int> srgbTextures;
    for (const auto& material : model.materials)
    {
        const auto& pbr = material.pbrMetallicRoughness;
        if (pbr.baseColorTexture.index >= 0)
            srgbTextures.insert(pbr.baseColorTexture.index);
        if (material.emissiveTexture.index >= 0)
            srgbTextures.insert(material.emissiveTexture.index);
        // metallicRoughnessTexture, normalTexture, occlusionTexture are linear (not added)
    }
    
    for (size_t i = 0; i < model.textures.size(); ++i)
    {
        const auto& texture = model.textures[i];
        if (texture.source < 0) continue;
        
        const auto& image = model.images[texture.source];
        
        GLuint texId;
        glGenTextures(1, &texId);
        glBindTexture(GL_TEXTURE_2D, texId);

        // Set texture parameters (use sampler if available, else defaults)
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);

        // Determine source format based on number of components
        GLenum sourceFormat = (image.component == 3) ? GL_RGB : GL_RGBA;
        
        // Determine internal format based on whether texture is sRGB or linear
        // sRGB textures: baseColor, emissive - need gamma correction on read
        // Linear textures: metallicRoughness, normal, occlusion - no gamma correction
        bool isSRGB = srgbTextures.count(i) > 0;
        GLenum internalFormat;
        if (isSRGB)
            internalFormat = (image.component == 3) ? GL_SRGB8 : GL_SRGB8_ALPHA8;
        else
            internalFormat = (image.component == 3) ? GL_RGB8 : GL_RGBA8;

        // CRITICAL: Set unpack alignment to 1 for tightly-packed data
        // Without this, RGB textures (3 bytes/pixel) will be misaligned
        glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

        glTexImage2D(GL_TEXTURE_2D, 0, internalFormat,
            image.width, image.height, 0,
            sourceFormat, GL_UNSIGNED_BYTE, image.image.data());
        glGenerateMipmap(GL_TEXTURE_2D);

        // Reset to default alignment (good practice)
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);

        m_rendererCache.textures[std::to_string(i)] = texId;

        cout << fmt::format("Loaded texture {}: {}x{}, {} components, {}\n", 
            i, image.width, image.height, image.component, isSRGB ? "sRGB" : "linear");
        
        //// Save texture as PNG for debugging
        //string filename = fmt::format("texture_{:02d}.png", i);
        //LodePNGColorType colorType = (image.component == 3) ? LCT_RGB : LCT_RGBA;
        //unsigned error = lodepng::encode(filename, image.image, image.width, image.height, colorType, 8);
        //if (error)
        //    cout << fmt::format("Error saving texture {}: {}\n", i, lodepng_error_text(error));
        //else
        //    cout << fmt::format("Saved texture to {}\n", filename);
    }
    
    // Set up default lights if none exist
    if (m_rendererCache.lights.empty())
    {
        cout << "No lights in GLTF, setting up default lights\n";
        
        // Add two default lights
        // From the top
        m_rendererCache.lights.push_back(std::pair<LightSource, ShadowMapContext>());
        auto& light1 = m_rendererCache.lights.back().first;
        light1.setStaticPosition(Vector3f(0.0f, 1.0f, 0.0f).normalized());
        light1.m_color = Vector3f(0.8f, 0.8f, 0.8f);
        light1.setEnabled(true);
        m_rendererCache.lights.back().second.setup(Vector2i(1024, 1024));
        
        // From the right side
        m_rendererCache.lights.push_back(std::pair<LightSource, ShadowMapContext>());
        auto& light2 = m_rendererCache.lights.back().first;
        light2.setStaticPosition(Vector3f(1.0f, 0.0f, 0.0f).normalized());
        light2.m_color = Vector3f(0.4f, 0.4f, 0.5f);
        light2.setEnabled(true);
        m_rendererCache.lights.back().second.setup(Vector2i(1024, 1024));
    }

    m_rendererCache.worldLightDirections.clear();
    m_rendererCache.worldLightDirections.reserve(m_rendererCache.lights.size());
    for (auto& lpair : m_rendererCache.lights)
    {
        Vector3f dir = lpair.first.getStaticPosition().normalized();
        m_rendererCache.worldLightDirections.push_back(dir);
    }
}

//------------------------------------------------------------------------

void App::initRendering()
{
    // Create vertex attribute objects and buffers for vertex data.
    glAssert(glGenVertexArrays(1, &m_rendererCache.gl.vao));
    glAssert(glGenBuffers(1, &m_rendererCache.gl.vertex_buffer));
    glAssert(glGenBuffers(1, &m_rendererCache.gl.index_buffer));

    compileShadowMapShader();

    // Then set up OpenGL for indexed rendering

    m_rendererCache.vertex_shader_source =
        "#version 330\n"
        FW_GL_SHADER_SOURCE(
            uniform mat4 posToClip;
            uniform mat4 posToCamera;
            uniform mat4 posToWorld;
            uniform mat3 normalToCamera;
            uniform mat3 normalToWorld;
            in vec3 positionAttrib;
            in vec3 normalAttrib;
            in vec2 texCoordAttrib;
            in vec4 tangentAttrib;  // xyz = tangent direction, w = handedness

            out vec3 positionVarying;
            out vec3 positionWorldVarying;
            out vec3 normalVarying;
            out vec3 normalWorldVarying;
            out vec3 tangentVarying;
            out vec3 tangentWorldVarying;
            out vec3 bitangentVarying;
            out vec3 bitangentWorldVarying;
            out vec2 texCoordVarying;
            out float lightDist[3];
            out vec2 shadowUV[3];

            uniform int numLights;
            uniform mat4 posToLightClip[3];
            uniform int renderFromLight;

            void main()
            {
                vec4 g = vec4(positionAttrib, 1.);
                gl_Position = posToClip * g;
                positionVarying = (posToCamera * g).xyz;
                positionWorldVarying = (posToWorld * g).xyz;
                
                // Transform normal and tangent to camera space for TBN matrix
                vec3 N = normalize(normalToCamera * normalAttrib);
                vec3 T = normalize(normalToCamera * tangentAttrib.xyz);
                // Gram-Schmidt re-orthogonalize T with respect to N
                // T = normalize(T - dot(T, N) * N);    // JL: TODO debug and fix
                // Compute bitangent using handedness
                vec3 B = cross(N, T) * tangentAttrib.w;
                
                normalVarying = N;
                tangentVarying = T;
                bitangentVarying = B;
                
                vec3 Nw = normalize(normalToWorld * normalAttrib);
                vec3 Tw = normalize(normalToWorld * tangentAttrib.xyz);
                vec3 Bw = cross(Nw, Tw) * tangentAttrib.w;
                normalWorldVarying = Nw;
                tangentWorldVarying = Tw;
                bitangentWorldVarying = Bw;
                texCoordVarying = texCoordAttrib;
                
                for (int v = 0; v < numLights; v++)
                {
                    vec4 p = posToLightClip[v] * g;
                    lightDist[v] = p.z / p.w;
                    shadowUV[v] = p.xy / p.w * .5 + .5;
                }
                if (renderFromLight > 0)
                    gl_Position = posToLightClip[renderFromLight - 1] * g;
            }
        );

    // Student mode: Load student's shader
    string pixel_shader_source = loadPixelShader();

    if ( pixel_shader_source != "" )
        loadAndCompileShaders(m_rendererCache.vertex_shader_source, pixel_shader_source);
}

string App::loadPixelShader()
{
    m_rendererCache.shaderProgram.reset();
    m_rendererCache.shaderCompilationErrors.clear();
    string shader_file = "shaders/pixel_shader.glsl";
    auto psf = std::ifstream(shader_file, std::ios::in);
    auto b = psf.is_open();
    if (!b)
    {
        m_rendererCache.shaderCompilationErrors.push_back(fmt::format("Could not open {}", shader_file));
        m_rendererCache.shaderCompilationErrors.push_back("(Is your working directory set correctly?)");
        for (const auto& err : m_rendererCache.shaderCompilationErrors)
            cout << err << "\n";
        return "";
    }
    psf.seekg(0, std::ios::end);
    auto l = psf.tellg();
    string ps(l, '\0');
    psf.seekg(0, std::ios::beg);
    psf.read(ps.data(), ps.size());
    return ps;
}

void App::loadAndCompileShaders(const string& vs, const string& ps)
{
	ShaderProgram* pProgram = nullptr;
	try
	{
        pProgram = new ShaderProgram(vs, ps);
	}
	catch ( ShaderProgram::ShaderCompilationException& e )
	{
        m_rendererCache.shaderCompilationErrors.clear();
        char* msg = const_cast<char*>(e.msg_.c_str());
        char* line = strtok(msg, "\n");;
        while(line)
        {
            m_rendererCache.shaderCompilationErrors.push_back(string(line));
            line = strtok(nullptr, "\n");
        }
        for (const auto& err : m_rendererCache.shaderCompilationErrors)
            cout << err << "\n";
        return;
	}

    m_rendererCache.shaderProgram.reset(pProgram);
    m_rendererCache.gl.shader = pProgram->getHandle();
	
	// Set up vertex attributes after shader is compiled
	setupVertexAttributes();

	// enumerate and print uniforms used by the compiled shader (for debugging)
	GLuint shader_handle = pProgram->getHandle();
	GLint numUniforms;
	glGetProgramiv(shader_handle, GL_ACTIVE_UNIFORMS, &numUniforms);
	for (GLint i = 0; i < numUniforms; ++i) {
		char name[256];
		GLsizei length;
		GLint size;
		GLenum type;
		glGetActiveUniform(shader_handle, i, sizeof(name), &length, &size, &type, name);
		string typestr = GetGLTypeString(type);
		GLint location = pProgram->getUniformLoc(name);

		// Print or process uniform information
		cout << fmt::format("Uniform #{}: name = {}, type = {} ({}), size = {}, location = {}\n", i, name, typestr, type, size, location);
	}

	// do the same for input attributes
	GLint numAttributes;
	glGetProgramiv(shader_handle, GL_ACTIVE_ATTRIBUTES, &numAttributes);
	for (GLint i = 0; i < numAttributes; ++i) {
		char name[256];
		GLsizei length;
		GLint size;
		GLenum type;
		glGetActiveAttrib(shader_handle, i, sizeof(name), &length, &size, &type, name);
		string typestr = GetGLTypeString(type);
		GLint location = pProgram->getAttribLoc(name);

		// Print or process attribute information
		cout << fmt::format("Attribute #{}: name = {}, type = {} ({}), size = {}, location = {}\n", i, name, typestr, type, size, location);
	}
}

void App::setupVertexAttributes()
{
    // Set up vertex attribute object using dynamic binding from shader reflection
    // This approach is more flexible than hardcoding locations
    if (!m_rendererCache.shaderProgram)
        return;
    
    glBindVertexArray(m_rendererCache.gl.vao);
    glBindBuffer(GL_ARRAY_BUFFER, m_rendererCache.gl.vertex_buffer);
    
    // Query attribute locations from shader and bind dynamically
    GLint pos_loc = m_rendererCache.shaderProgram->getAttribLoc("positionAttrib");
    if (pos_loc >= 0) {
        glEnableVertexAttribArray(pos_loc);
        glVertexAttribPointer(pos_loc, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNTT), (GLvoid*)0);
    }
    
    GLint normal_loc = m_rendererCache.shaderProgram->getAttribLoc("normalAttrib");
    if (normal_loc >= 0) {
        glEnableVertexAttribArray(normal_loc);
        glVertexAttribPointer(normal_loc, 3, GL_FLOAT, GL_FALSE, sizeof(VertexPNTT), 
                             (GLvoid*)offsetof(VertexPNTT, normal));
    }
    
    GLint uv_loc = m_rendererCache.shaderProgram->getAttribLoc("texCoordAttrib");
    if (uv_loc >= 0) {
        glEnableVertexAttribArray(uv_loc);
        glVertexAttribPointer(uv_loc, 2, GL_FLOAT, GL_FALSE, sizeof(VertexPNTT), 
                             (GLvoid*)offsetof(VertexPNTT, uv));
    }
    
    GLint tangent_loc = m_rendererCache.shaderProgram->getAttribLoc("tangentAttrib");
    if (tangent_loc >= 0) {
        glEnableVertexAttribArray(tangent_loc);
        glVertexAttribPointer(tangent_loc, 4, GL_FLOAT, GL_FALSE, sizeof(VertexPNTT), 
                             (GLvoid*)offsetof(VertexPNTT, tangent));
    }
    
    glBindBuffer(GL_ARRAY_BUFFER, 0);
    glBindVertexArray(0);
}

void App::compileShadowMapShader()
{
    // Get or build the shader that outputs depth values
    ShaderProgram* prog = new ShaderProgram(
            "#version 330\n"
            FW_GL_SHADER_SOURCE(
            // Have a look at the comments in the main shader in the renderShadowedScene() function in case
            // you are unfamiliar with GLSL shaders.

            // This is the shader that will render the scene from the light source's point of view, and
            // output the depth value at every pixel.

            // VERTEX SHADER

            // The posToLightClip uniform will be used to transform the world coordinate points of the scene.
            // They should end up in the clip coordinates of the light source "camera". If you look below,
            // you'll see that its value is set based on the function getWorldToLightClip(), which you'll
            // need to implement.
            uniform mat4 posToLightClip;
            uniform mat4 posToLight;
            in vec3 positionAttrib;
            out float depthVarying;

    void main()
    {
        // Here we perform the transformation from world to light clip space.
        // If the posToLightClip is set correctly (see the corresponding setUniform()
        // call below), the scene will be viewed from the light.
        vec4 pos = vec4(positionAttrib, 1.0);
        gl_Position = posToLightClip * pos;
        // YOUR SHADOWS HERE: compute the depth of this vertex and assign it to depthVarying. Note that
        // there are various alternative "depths" you can store: there is at least (A) the z-coordinate in camera
        // space, (B) z-coordinate in clip space divided by the w-coordinate.
        // All of these work, but you must use the same convention also in the main shader that actually
        // reads from the depth map. We used the option B in the example solution.

        depthVarying = gl_Position.z / gl_Position.w;
    }
        ),
        "#version 330\n"
        FW_GL_SHADER_SOURCE(
            // FRAGMENT SHADER
            in float depthVarying;
            out vec4 fragColor;
        void main()
        {
            // YOUR SHADOWS HERE
            // Just output the depth value you computed in the vertex shader. It'll go into the shadow
            // map texture.
            fragColor = vec4(depthVarying);
        }
        ));

    m_rendererCache.gl.shadowMapShader = prog->getHandle();
    m_rendererCache.shadowMapShader.reset(prog);
}

void App::renderWithShader(const AppState& state, const Matrix4f& worldToCamera, const Matrix4f& projection) const
{
	if (state.wireframe)
	{
		Im3d::BeginLines();
		Im3d::SetSize(1.0f);
		Im3d::SetColor(Im3d::Color_White);
		
		// Render each submesh with its own transformation
		for (const SubMesh& submesh : m_rendererCache.submeshes)
		{
			// Push the submesh transformation onto Im3d's matrix stack
			Im3d::PushMatrix(*(Im3d::Mat4*)submesh.object_to_world.data());
			
			// Render triangles for this submesh
			for (unsigned int tri_idx = 0; tri_idx < submesh.num_triangles; ++tri_idx)
			{
				const Vector3i& t = m_rendererCache.indices[submesh.index_start + tri_idx];
				for (unsigned int j = 0; j < 3; ++j)
				{
					Im3d::Vertex(m_rendererCache.vertices[t[j]].position);
					Im3d::Vertex(m_rendererCache.vertices[t[(j + 1) % 3]].position);
				}
			}
			
			// Pop the transformation
			Im3d::PopMatrix();
		}
		
		Im3d::End();
		return;
	}

    // Setup uniforms.

    m_rendererCache.shaderProgram->use();
    m_rendererCache.shaderProgram->setUniform("baseColorSampler", 0);
    m_rendererCache.shaderProgram->setUniform("metallicRoughnessSampler", 1);
    m_rendererCache.shaderProgram->setUniform("normalSampler", 2);
    m_rendererCache.shaderProgram->setUniform("occlusionSampler", 6);
    m_rendererCache.shaderProgram->setUniform("emissiveSampler", 7);

    Matrix4f cameraToWorld = worldToCamera.inverse();
    Vector3f cameraPositionWorld = cameraToWorld.block<3, 1>(0, 3);
    m_rendererCache.shaderProgram->setUniform("cameraPositionWorld", cameraPositionWorld);
    m_rendererCache.shaderProgram->setUniform("useWorldSpaceLighting", state.use_world_space_lighting);

    size_t lightCount = m_rendererCache.lights.size();
    vector<Vector3f> lightDir, I;
    for (auto& lpair : m_rendererCache.lights)
    {
        lightDir.push_back(worldToCamera.block(0, 0, 3, 3) * lpair.first.getPosition().normalized());
        I.push_back(lpair.first.isEnabled() ? lpair.first.m_color : Vector3f::Zero());
    }

    m_rendererCache.shaderProgram->setUniformArray("lightDirections", (int)lightCount, lightDir.data());
    m_rendererCache.shaderProgram->setUniformArray("lightIntensities", (int)lightCount, I.data());
    m_rendererCache.shaderProgram->setUniform("numLights", (int)lightCount);

    vector<Vector3f> worldDir = m_rendererCache.worldLightDirections;
    if (worldDir.size() < lightCount)
        worldDir.resize(lightCount, Vector3f(0.0f, 1.0f, 0.0f));
    if (lightCount > 0)
        m_rendererCache.shaderProgram->setUniformArray("lightDirectionsWorld", (int)lightCount, worldDir.data());

	m_rendererCache.shaderProgram->setUniform("renderMode", m_state.render_mode);
	m_rendererCache.shaderProgram->setUniform("normalMapScale", m_state.normal_map_scale);
	m_rendererCache.shaderProgram->setUniform("setDiffuseToZero", m_state.set_diffuse_to_zero);
	m_rendererCache.shaderProgram->setUniform("setSpecularToZero", m_state.set_specular_to_zero);
	m_rendererCache.shaderProgram->setUniform("shadowMaps", m_state.shadows);
	m_rendererCache.shaderProgram->setUniform("exposure", m_state.exposure);
	m_rendererCache.shaderProgram->setUniform("useToneMapping", m_state.use_tone_mapping);

	// Set sampler array elements individually (required for some OpenGL implementations)
	for (int i = 0; i < 3; ++i)
		m_rendererCache.shaderProgram->setUniform(fmt::format("shadowSampler[{}]", i).c_str(), 0);
	m_rendererCache.shaderProgram->setUniform("renderFromLight", 0);

	glBindVertexArray(m_rendererCache.gl.vao);
	glBindBuffer(GL_ARRAY_BUFFER, m_rendererCache.gl.vertex_buffer);
	glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_rendererCache.gl.index_buffer);

	// Shadow maps
	static vector<Matrix4f> lightMatrices;
	lightMatrices.clear();
    static vector<GLint> shadowSamplers;
    shadowSamplers.clear();
	for (unsigned i = 0; i < m_rendererCache.lights.size(); i++)
	{
		LightSource& ls = m_rendererCache.lights[i].first;
        Matrix4f m = ls.getPosToLightClip(m_rendererCache.boundingbox_min, m_rendererCache.boundingbox_max);
		lightMatrices.push_back(m);
        glActiveTexture(GL_TEXTURE3 + i);
        glBindTexture(GL_TEXTURE_2D, ls.getShadowTextureHandle());
        shadowSamplers.push_back(3 + i);
	}
	m_rendererCache.shaderProgram->setUniformArray("posToLightClip", 3, lightMatrices.data());
    
    // Set sampler array elements individually (required for some OpenGL implementations)
	for (size_t i = 0; i < shadowSamplers.size(); ++i)
		m_rendererCache.shaderProgram->setUniform(fmt::format("shadowSampler[{}]", i).c_str(), shadowSamplers[i]);

	m_rendererCache.shaderProgram->setUniform("renderFromLight", state.viewpoint);
    m_rendererCache.shaderProgram->setUniform("shadowMaps", state.shadows);
    m_rendererCache.shaderProgram->setUniform("shadowEps", state.shadow_eps);

	// render all meshes
	for (const auto& submesh : m_rendererCache.submeshes)
	{
		const GltfMaterial& mat = submesh.material;
        
        // Set per-submesh transformation uniforms
        Matrix4f objectToWorld = submesh.object_to_world;
        Matrix4f objectToCamera = worldToCamera * objectToWorld;
        m_rendererCache.shaderProgram->setUniform("posToClip", Matrix4f(projection * objectToCamera));
        m_rendererCache.shaderProgram->setUniform("posToCamera", objectToCamera);
        m_rendererCache.shaderProgram->setUniform("posToWorld", objectToWorld);
        Matrix3f normalToCamera = Matrix3f(Matrix3f(Matrix3f(objectToCamera.block(0, 0, 3, 3)).inverse()).transpose());
        m_rendererCache.shaderProgram->setUniform("normalToCamera", normalToCamera);
        Matrix3f normalToWorld = objectToWorld.block<3, 3>(0, 0);
        m_rendererCache.shaderProgram->setUniform("normalToWorld", normalToWorld);

        // Set material uniforms
	    m_rendererCache.shaderProgram->setUniform("baseColorFactor", mat.baseColorFactor);
        
        float metallic = mat.metallicFactor;
        if (state.override_metallic)
            metallic = state.metallic;
	    m_rendererCache.shaderProgram->setUniform("metallicFactor", metallic);
        
        float roughness = mat.roughnessFactor;
        if (state.override_roughness)
            roughness = state.roughness;
	    m_rendererCache.shaderProgram->setUniform("roughnessFactor", roughness);
        
        m_rendererCache.shaderProgram->setUniform("normalScale", mat.normalScale);

        // Set up textures
		bool hasBaseColor = mat.baseColorTexture >= 0 && m_state.use_base_color_texture && m_state.render_mode < 4;
		m_rendererCache.shaderProgram->setUniform("hasBaseColorTexture", hasBaseColor);
		if (hasBaseColor)
		{
			glActiveTexture(GL_TEXTURE0);
			glBindTexture(GL_TEXTURE_2D, m_rendererCache.textures[std::to_string(mat.baseColorTexture)]);
		}

        bool hasMetallicRoughness = mat.metallicRoughnessTexture >= 0 && m_state.use_metallic_roughness_texture;
		m_rendererCache.shaderProgram->setUniform("hasMetallicRoughnessTexture", hasMetallicRoughness);
		if (hasMetallicRoughness)
		{
			glActiveTexture(GL_TEXTURE1);
			glBindTexture(GL_TEXTURE_2D, m_rendererCache.textures[std::to_string(mat.metallicRoughnessTexture)]);
		}

		bool hasNormalMap = mat.normalTexture >= 0 && m_state.use_normal_map;
		m_rendererCache.shaderProgram->setUniform("hasNormalTexture", hasNormalMap);
		if (hasNormalMap)
		{
			glActiveTexture(GL_TEXTURE2);
			glBindTexture(GL_TEXTURE_2D, m_rendererCache.textures[std::to_string(mat.normalTexture)]);
		}

		bool hasOcclusion = mat.occlusionTexture >= 0;
		m_rendererCache.shaderProgram->setUniform("hasOcclusionTexture", hasOcclusion);
		if (hasOcclusion)
		{
			glActiveTexture(GL_TEXTURE6);
			glBindTexture(GL_TEXTURE_2D, m_rendererCache.textures[std::to_string(mat.occlusionTexture)]);
		}

		bool hasEmissive = mat.emissiveTexture >= 0;
		m_rendererCache.shaderProgram->setUniform("hasEmissiveTexture", hasEmissive);
		m_rendererCache.shaderProgram->setUniform("emissiveFactor", mat.emissiveFactor);
		if (hasEmissive)
		{
			glActiveTexture(GL_TEXTURE7);
			glBindTexture(GL_TEXTURE_2D, m_rendererCache.textures[std::to_string(mat.emissiveTexture)]);
		}

		glAssert(glDrawElements(GL_TRIANGLES, (GLsizei)3 * submesh.num_triangles, GL_UNSIGNED_INT, (void*)(3 * (int64_t)submesh.index_start)));
	}


	glAssert(glUseProgram(0));
	glAssert(glBindVertexArray(0));
	glAssert(glBindBuffer(GL_ARRAY_BUFFER, 0));
	glAssert(glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, 0));

 //   glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, m_mesh->getVBO().getGLBuffer());
 //   m_mesh->setGLAttrib(gl, posAttrib, m_shaderProgram->getAttribLoc("positionAttrib"));

 //   if (normalAttrib != -1)
 //       m_mesh->setGLAttrib(gl, normalAttrib, m_shaderProgram->getAttribLoc("normalAttrib"));
 //   else if ( m_shaderProgram->getAttribLoc("normalAttrib") != -1 )
 //       glVertexAttrib3f(m_shaderProgram->getAttribLoc("normalAttrib"), 0.0f, 0.0f, 0.0f);

 //   if (vcolorAttrib != -1)
 //       m_mesh->setGLAttrib(gl, vcolorAttrib, m_shaderProgram->getAttribLoc("vcolorAttrib"));
 //   else if ( m_shaderProgram->getAttribLoc("vcolorAttrib") != -1 )
 //       glVertexAttrib4f(m_shaderProgram->getAttribLoc("vcolorAttrib"), 1.0f, 1.0f, 1.0f, 1.0f);

 //   if (texCoordAttrib != -1)
 //       m_mesh->setGLAttrib(gl, texCoordAttrib, m_shaderProgram->getAttribLoc("texCoordAttrib"));
 //   else if ( m_shaderProgram->getAttribLoc("texCoordAttrib") != -1 )
 //       glVertexAttrib2f(m_shaderProgram->getAttribLoc("texCoordAttrib"), 0.0f, 0.0f);

 //   // Render each submesh.

	//gl->setUniform(m_shaderProgram->getUniformLoc("renderMode"), m_renderMode );
	//gl->setUniform(m_shaderProgram->getUniformLoc("normalMapScale"), m_normalMapScale );
	//gl->setUniform(m_shaderProgram->getUniformLoc("setDiffuseToZero"), m_setDiffuseToZero );
	//gl->setUniform(m_shaderProgram->getUniformLoc("setSpecularToZero"), m_setSpecularToZero );

	//// Shadow maps
	//for (unsigned i = 0; i < m_lights.size(); i++) {
	//	LightSource& ls = m_lights[i].first;
	//	// Each array item is also a single uniform in opengl
	//	String ss = "shadowSampler["; ss += ('0' + (char)i); ss += ']';
	//	String ptlc = "posToLightClip["; ptlc += ('0' + (char)i); ptlc += ']';
	//	glActiveTexture(GL_TEXTURE2 + i);
	//	glBindTexture(GL_TEXTURE_2D, ls.getShadowTextureHandle());
	//	gl->setUniform(m_shaderProgram->getUniformLoc(ss.getPtr()), int(2 + i));
	//	gl->setUniform(m_shaderProgram->getUniformLoc(ptlc.getPtr()), ls.getPosToLightClip());
	//}
	//gl->setUniform(m_shaderProgram->getUniformLoc("renderFromLight"), m_viewpoint);
	//gl->setUniform(m_shaderProgram->getUniformLoc("shadowMaps"), m_shadowMode != 0);
	//gl->setUniform(m_shaderProgram->getUniformLoc("shadowEps"), m_shadowEps);

	//for (int i = 0; i < m_mesh->numSubmeshes(); i++)
 //   {
 //       const MeshBase::Material& mat = m_mesh->material(i);
 //       gl->setUniform(m_shaderProgram->getUniformLoc("diffuseUniform"), mat.diffuse);
 //       gl->setUniform(m_shaderProgram->getUniformLoc("roughness"), sqrt(2.0f / (mat.glossiness + 2.0f)));

 //       glActiveTexture(GL_TEXTURE0);
 //       glBindTexture(GL_TEXTURE_2D, mat.textures[MeshBase::TextureType_Diffuse].getGLTexture());
 //       gl->setUniform(m_shaderProgram->getUniformLoc("useTextures"), mat.textures[MeshBase::TextureType_Diffuse].exists() && m_useDiffuseTexture && m_renderMode<4);

 //       glActiveTexture(GL_TEXTURE1);
	//	glBindTexture(GL_TEXTURE_2D, mat.textures[MeshBase::TextureType_Normal].getGLTexture());
	//	gl->setUniform(m_shaderProgram->getUniformLoc("useNormalMap"), mat.textures[MeshBase::TextureType_Normal].exists() && m_useNormalMap);

 //       glDrawElements(GL_TRIANGLES, m_mesh->vboIndexSize(i), GL_UNSIGNED_INT, (void*)(UPTR)m_mesh->vboIndexOffset(i));
 //   }

 //   gl->resetAttribs();
}

Image3f App::convertBumpToObjectSpaceNormal(const Image1f& bump, void* pMeshIn, float alpha)
{
	Vector2i s = bump.getSize();
	int W = s(0);
	int H = s(1);

	// result normal map
	Image3f nmap(s, Vector3f::Zero());

	//// convert into suitable format
	//Mesh<VertexPNT>* pMesh = new Mesh<VertexPNT>( *pMeshIn );

	//// loop over triangles, rasterize into normal map texture
	//for ( int m = 0; m < pMesh->numSubmeshes(); ++m )
	//	for ( int t = 0; t < pMesh->indices(m).getSize(); ++t )
	//	{
	//		// get vertices' UV coordinates
	//		Vec2f v[3];
	//		v[0] = pMesh->vertex(pMesh->indices(m)[t].x).t;
	//		v[1] = pMesh->vertex(pMesh->indices(m)[t].y).t;
	//		v[2] = pMesh->vertex(pMesh->indices(m)[t].z).t;
	//		v[0].x *= W; v[0].y *= H;
	//		v[1].x *= W; v[1].y *= H;
	//		v[2].x *= W; v[2].y *= H;

	//		// for getting barys from UVs, as per rasterization lecture slides
	//		Mat3f interpolation;
	//		interpolation.setCol( 0, Vec3f( v[0], 1.0f ) );
	//		interpolation.setCol( 1, Vec3f( v[1], 1.0f ) );
	//		interpolation.setCol( 2, Vec3f( v[2], 1.0f ) );
	//		interpolation.invert();

	//		Mat3f PM;
	//		PM.setCol( 0, pMesh->vertex(pMesh->indices(m)[t].x).p );
	//		PM.setCol( 1, pMesh->vertex(pMesh->indices(m)[t].y).p );
	//		PM.setCol( 2, pMesh->vertex(pMesh->indices(m)[t].z).p );
	//		Mat3f NM;
	//		NM.setCol( 0, pMesh->vertex(pMesh->indices(m)[t].x).n );
	//		NM.setCol( 1, pMesh->vertex(pMesh->indices(m)[t].y).n );
	//		NM.setCol( 2, pMesh->vertex(pMesh->indices(m)[t].z).n );

	//		Mat3f Mp = PM * interpolation;	// Mp = vertex matrix * inv(uv matrix), gives point on mesh as function of x, y
	//		Mat3f Mn = NM * interpolation;	// Mn = normal matrix * inv(uv matrix), gives normal as function of x, y

	//		// rasterize in fixed point, 8 bits of subpixel precision
	//		// first convert vertices to FP
	//		S64 v_[6];
	//		v_[0] = (S64)(v[0].x*256); v_[1] = (S64)(v[0].y*256);
	//		v_[2] = (S64)(v[1].x*256); v_[3] = (S64)(v[1].y*256);
	//		v_[4] = (S64)(v[2].x*256); v_[5] = (S64)(v[2].y*256);

	//		// compute fixed-point edge functions
	//		S64 edges[3][3];
	//		edges[0][0] = v_[3]-v_[1]; edges[0][1] = -(v_[2]-v_[0]); edges[0][2] = -(edges[0][0]*v_[0] + edges[0][1]*v_[1]);
	//		edges[1][0] = v_[5]-v_[3]; edges[1][1] = -(v_[4]-v_[2]); edges[1][2] = -(edges[1][0]*v_[2] + edges[1][1]*v_[3]);
	//		edges[2][0] = v_[1]-v_[5]; edges[2][1] = -(v_[0]-v_[4]); edges[2][2] = -(edges[2][0]*v_[4] + edges[2][1]*v_[5]);

	//		Vec2i bbmin, bbmax;
	//		// bounding box minimum: just chop off fractional part
	//		bbmin = Vec2i( int(min(v_[0], v_[2], v_[4]) >> 8), int(min(v_[1], v_[3], v_[5]) >> 8) );
	//		// maximum: have to round up
	//		bbmax = Vec2i( (max(v_[0], v_[2], v_[4]) & 0xFF) ? 1 : 0, (max(v_[1], v_[3], v_[5]) & 0xFF) ? 1 : 0 );
	//		bbmax += Vec2i( int(max(v_[0], v_[2], v_[4]) >> 8), int(max(v_[1], v_[3], v_[5]) >> 8) );

	//		for ( int y = bbmin.y; y <= bbmax.y; ++y )
	//			for ( int x = bbmin.x; x <= bbmax.x; ++x )
	//			{
	//				// center of pixel
	//				S64 px = (x << 8) + 127;
	//				S64 py = (y << 8) + 127;

	//				// evaluate edge functions
	//				S64 e[3];
	//				e[0] = px*edges[0][0] + py*edges[0][1] + edges[0][2];
	//				e[1] = px*edges[1][0] + py*edges[1][1] + edges[1][2];
	//				e[2] = px*edges[2][0] + py*edges[2][1] + edges[2][2];

	//				// test for containment
	//				if ( (e[0] >= 0 && e[1] >= 0 && e[2] >= 0) ||
	//					 (e[0] <= 0 && e[1] <= 0 && e[2] <= 0) )
	//				{
	//					// we are in, bet barys
	//					Vec3f b = interpolation * Vec3f( x+0.5f, y+0.5f, 1.0f );
	//					b = b * (1.0f / b.sum());	// should already sum to one but what the heck

	//					// interpolate normal on mesh surface, NOT normalized
	//					Vec3f N = b[0] * pMesh->vertex(pMesh->indices(m)[t].x).n +
	//						      b[1] * pMesh->vertex(pMesh->indices(m)[t].y).n +
	//							  b[2] * pMesh->vertex(pMesh->indices(m)[t].z).n;
	//					N.normalize();

	//					// compute finite difference derivative of height
	//					//float f00 = bump.getVec4f( Vec2i(x,   y )).x;
	//					float f01 = bump.getVec4f( Vec2i(x-1, y) ).x;
	//					float f02 = bump.getVec4f( Vec2i(x+1, y )).x;
	//					float f03 = bump.getVec4f( Vec2i(x,   y-1 )).x;
	//					float f04 = bump.getVec4f( Vec2i(x,   y+1 )).x;

	//					// central differencing to get dh/du, dh/dv
	//					float dhdx = (f02-f01) / 2.0f;
	//					float dhdy = (f04-f03) / 2.0f;

	//					//     P' = P(u,v) + n(u,v) + \alpha * n(u,v) * h(u,v)
	//					// =>  dP'/du = dP/du + dn/du + \alpha*[ h*dn/du + n*dh/du ]
	//					// dP/du = Mp(:,0), dP/dv = Mp(:,1) (Matlab notation)
	//					// similar for dn/du,v

	//					Vec3f dPdx = Mp.getCol(0);
	//					Vec3f dPdy = Mp.getCol(1);
	//					float l1 = dPdx.length();
	//					float l2 = dPdy.length();
	//					dPdx -= N*dot(dPdx,N);
	//					dPdy -= N*dot(dPdy,N);
	//					dPdx = dPdx.normalized()*l1;
	//					dPdy = dPdy.normalized()*l2;

	//					Vec3f dndx = Mn.getCol(0);
	//					Vec3f dndy = Mn.getCol(1);

	//					//Vec3f dndu = Mn.getCol(0) / N.length();
	//					//dndu -= dot(Mn.getCol(0), N) * (1.0f / pow(dot(N,N),1.5f));
	//					//Vec3f dndv = Mn.getCol(1) / N.length();
	//					//dndv -= dot(Mn.getCol(1), N) * (1.0f / pow(dot(N,N),1.5f));
	//					//dndu *= (1.0f / W);
	//					//dndv *= (1.0f / H);
	//					//dPdu *= (1.0f / W);
	//					//dPdv *= (1.0f / H);

	//					//Vec3f dPpdx = dPdx + alpha * (dndx*f00 + dhdx*N);
	//					//Vec3f dPpdy = dPdy + alpha * (dndy*f00 + dhdy*N);
	//					Vec3f dPpdx = dPdx + alpha * (dhdx*N);
	//					Vec3f dPpdy = dPdy + alpha * (dhdy*N);

	//					// ha!
	//					Vec3f bumpedNormal = cross( dPpdx, dPpdy ).normalized();

	//					if ( dot( bumpedNormal, N ) < 0.0f )
	//						bumpedNormal = -bumpedNormal;

	//					//bumpedNormal = 10.0f * Vec3f( dhdx, dhdy, 0.0f );

	//					nmap.setVec4f( Vec2i(x,y), Vec4f( bumpedNormal*0.5+0.5, 0.0f ) );
	//					//nmap.setVec4f( Vec2i(x,y), bump.getVec4f(Vec2i(x,y)) );
	//					//nmap.setVec4f( Vec2i(x,y), Vec4f( N.normalized()*0.5+0.5, 1.0f ) );
	//				}
	//			}
	//	}

	//delete pMesh;

	return nmap;
}

void App::update_render_cache(const AppState& state)
{
    auto& cache = m_rendererCache;
    
    // Check if scene file changed
    bool scene_changed = (cache.cached_scene_file != state.scene_file) 
                         && !state.scene_file.empty();
    
    if (scene_changed)
    {
        cache.cached_scene_file = state.scene_file;
        
        // Reload scene - this populates cache.submeshes, vertices, indices, lights, etc.
        loadGltf(state.scene_file);
        
        // Recompile shaders if needed
        if (!cache.shaders_compiled)
        {
            initRendering();
            cache.shaders_compiled = true;
        }
        
        cache.scene_loaded = true;
    }
    
    // Camera is now part of state, so no syncing needed
}

void App::handleDrop(GLFWwindow* window, int count, const char** paths) {}
void App::handleKeypress(GLFWwindow* window, int key, int scancode, int action, int mods)
{
    if (action == GLFW_PRESS)
    {
        switch (key)
        {
        case GLFW_KEY_0:
            m_state.render_mode = 0;
            break;
        case GLFW_KEY_1:
            m_state.render_mode = 1;
            break;
        case GLFW_KEY_2:
            m_state.render_mode = 2;
            break;
        case GLFW_KEY_3:
            m_state.render_mode = 3;
            break;
        case GLFW_KEY_4:
            m_state.render_mode = 4;
            break;
        case GLFW_KEY_5:
            m_state.render_mode = 5;
            break;
        case GLFW_KEY_6:
            m_state.render_mode = 6;
            break;
        case GLFW_KEY_7:
            m_state.render_mode = 7;
            break;
        case GLFW_KEY_8:
            m_state.render_mode = 8;
            break;
        case GLFW_KEY_R:
            {
                string ps = loadPixelShader();
                if ( ps != "" )
                {
                    loadAndCompileShaders(m_rendererCache.vertex_shader_source, ps);
                    setupVertexAttributes();  // Rebind attributes after shader reload
                }
            }
            break;
        }
    }
    else if (key >= GLFW_KEY_F1 && key <= GLFW_KEY_F12)
    {
        bool bShift = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_SHIFT) == GLFW_PRESS;
        bool bCtrl = glfwGetKey(window, GLFW_KEY_LEFT_CONTROL) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_CONTROL) == GLFW_PRESS;
        bool bAlt = glfwGetKey(window, GLFW_KEY_LEFT_ALT) == GLFW_PRESS || glfwGetKey(window, GLFW_KEY_RIGHT_ALT) == GLFW_PRESS;
        unsigned int slot = key - GLFW_KEY_F1 + 1;
        std::filesystem::path state_path = std::filesystem::path("saved_states");
        if (!bShift && !bCtrl && !bAlt)         // no modifiers -> load
        {
            m_state.load(state_path / fmt::format("state_{:02d}.json", slot));
            update_render_cache(m_state);  // Apply loaded state
        }
        else if (bShift && !bCtrl && !bAlt)     // just shift -> save
        {
            m_state.save(state_path / fmt::format("state_{:02d}.json", slot));
        }
        else if (!bShift && bCtrl && !bAlt)     // just ctrl -> load reference
        {
            m_state.load(state_path / fmt::format("reference_state_{:02d}.json", slot));
            update_render_cache(m_state);  // Apply loaded state
        }
    }
    else if (action == GLFW_RELEASE)
    {
    }
}

void App::handleMouseButton(GLFWwindow* window, int button, int action, int mods)
{
    if (action == GLFW_PRESS)
    {
        double x, y;
        glfwGetCursorPos(window, &x, &y);
        m_state.camera.MouseClick(button, x - m_gui_offset, y);
    }
    else if (action == GLFW_RELEASE)
    {
        double x, y;
        glfwGetCursorPos(window, &x, &y);
        m_state.camera.MouseRelease(x - m_gui_offset, y);
    }
}

void App::handleMouseMovement(GLFWwindow* window, double xpos, double ypos)
{
    // if the user is interacting with an Im3d gizmo, don't do anything else
    if (Im3d::GetContext().m_activeId != 0)
        return;

    m_state.camera.MouseDrag(xpos - m_gui_offset, ypos);
}

void App::handleScroll(GLFWwindow* window, double xoffset, double yoffset)
{
}
