#pragma once

#include <vector>
#include <array>
#include <memory>

#include "app_base.h"
#include "args.h"
#include "ray_tracer.h"

using std::vector, std::array;

class SceneParser;

class App : public AppBase
{
public:
    App();
    ~App();
    void            run();

    AppState        m_state;

private:

    Matrix4f        getViewMatrix();
    void			updateSceneCamera();

private:
                    App             (const App&); // forbid copy
    App&            operator=       (const App&); // forbid assignment

private:

    void            loadSceneDialog();
    void            initRendering();
    void            render(int width, int height, vector<string>& vecStatusMessages);
    // trace image with current settings, update m_result_image if no debug pixel coordinates specified
    void            rayTraceImage();
    // computes the pixel over which the mouse currently is and fires a single ray through it
    void            fireDebugRay(float px, float py); // pixel coordinates

    std::unique_ptr<SceneParser>	m_scene;

    // GUI state for dragging etc.
    float           m_mouse_pos_x = 0.0f;
    float           m_mouse_pos_y = 0.0f;

    // 0: color image, 1: depth image, 2: normal image
    array<shared_ptr<Image4f>, 3>   m_result_images = { nullptr, nullptr, nullptr };

    GLuint              m_gl_textures[3] = { 0, 0, 0 };
    int                 m_result_display_mode   = 0;

    vector<RaySegment>  m_debug_rays;

    void				handleKeypress(GLFWwindow* window, int key, int scancode, int action, int mods) override;
    void				handleMouseButton(GLFWwindow* window, int button, int action, int mods) override;
    void				handleMouseMovement(GLFWwindow* window, double xpos, double ypos) override;
    void				handleDrop(GLFWwindow* window, int count, const char** paths) override;
    void                handleScroll(GLFWwindow* window, double xoffset, double yoffset) override;
};

