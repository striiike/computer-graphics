// Include libraries
#include "glad/gl_core_33.h"                // OpenGL
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>             // Window manager
#include <imgui.h>                  // GUI Library
#include <imgui_impl_glfw.h>
#include "imgui_impl_opengl3.h"

#include <Eigen/Dense>              // Linear algebra
#include <Eigen/Geometry>
#include <nlohmann/json.hpp>        // JSON library
#include <string>
#include <vector>
#include <memory>

using std::min;
using Eigen::Vector2f, Eigen::Vector3f, Eigen::Vector4f, Eigen::Matrix3f, Eigen::Matrix4f, Eigen::AngleAxis;

#include "camera.h"
#include "eigen_json_serializers.h"

Camera::Camera()
{
    mStartRot = Matrix4f::Identity();
    m_rotation = Matrix4f::Identity();
}

void Camera::SetDimensions(int w, int h)
{
    mDimensions[0] = w;
    mDimensions[1] = h;
}

void Camera::SetPerspective(float fovy)
{
    mPerspective[0] = fovy;
}

void Camera::SetViewport(int x, int y, int w, int h)
{
    mViewport[0] = x;
    mViewport[1] = y;
    mViewport[2] = w;
    mViewport[3] = h;
    mPerspective[1] = float(w) / h;
}

void Camera::SetCenter(const Vector3f& center)
{
    mStartCenter = mCurrentCenter = center;
}

void Camera::SetRotation(const Matrix4f& rotation)
{
    mStartRot = m_rotation = rotation;
}

void Camera::SetDistance(const float distance)
{
    mStartDistance = mCurrentDistance = distance;
}

void Camera::MouseClick(int button, int x, int y)
{
    mStartClick[0] = x;
    mStartClick[1] = y;

    mButtonState = button;
    switch (button)
    {
    case GLFW_MOUSE_BUTTON_LEFT:
        m_rotation = mStartRot;
        break;
    case GLFW_MOUSE_BUTTON_MIDDLE:
        mCurrentCenter = mStartCenter;
        break;
    case GLFW_MOUSE_BUTTON_RIGHT:
        mCurrentDistance = mStartDistance;
        break;        
    default:
        break;
    }
}

void Camera::MouseDrag(int x, int y)
{
    switch (mButtonState)
    {
    case GLFW_MOUSE_BUTTON_LEFT:
        ArcBallRotation(x,y);
        break;
    case GLFW_MOUSE_BUTTON_MIDDLE:
        PlaneTranslation(x,y);
        break;
    case GLFW_MOUSE_BUTTON_RIGHT:
        DistanceZoom(x,y);
        break;
    default:
        break;
    }
}


void Camera::MouseRelease(int x, int y)
{
	(void)x; (void)y;
    mStartRot = m_rotation;
    mStartCenter = mCurrentCenter;
    mStartDistance = mCurrentDistance;
    
    mButtonState = -1;
}


void Camera::ArcBallRotation(int x, int y)
{
    float sx, sy, sz, ex, ey, ez;
    float scale;
    float sl, el;
    float dotprod;
    
    // find vectors from center of window
    sx = mStartClick[0] - ( mDimensions[0] / 2.f );
    sy = mStartClick[1] - ( mDimensions[1] / 2.f );
    ex = x - ( mDimensions[0] / 2.f );
    ey = y - ( mDimensions[1] / 2.f );
    
    // invert y coordinates (raster versus device coordinates)
    sy = -sy;
    ey = -ey;
    
    // scale by inverse of size of window
    if (mDimensions[0] > mDimensions[1])
        scale = (float) mDimensions[1];
    else
        scale = (float) mDimensions[0];

    scale = 1.f / scale;
    
    sx *= scale;
    sy *= scale;
    ex *= scale;
    ey *= scale;

    // project points to unit circle
    sl = hypot(sx, sy);
    el = hypot(ex, ey);
    
    if (sl > 1.f) {
        sx /= sl;
        sy /= sl;
        sl = 1.0;
    }
    if (el > 1.f) {
        ex /= el;
        ey /= el;
        el = 1.f;
    }
    
    // project up to unit sphere - find Z coordinate
    // Use positive Z for front hemisphere (consistent with +Z forward convention)
    sz = sqrtf(1.0f - sl * sl);
    ez = sqrtf(1.0f - el * el);
    
    // rotate (sx,sy,sz) into (ex,ey,ez)
    
    // compute angle from dot-product of unit vectors (and double it).
    // compute axis from cross product.
    dotprod = sx * ex + sy * ey + sz * ez;

    if( dotprod != 1 )
    {
        Vector3f axis( sy * ez - ey * sz, sz * ex - ez * sx, sx * ey - ex * sy );
        axis.normalize();
        
        float angle = acosf( dotprod );

        //m_rotation = rotation4f( axis, angle );
        Matrix3f R = Matrix3f(AngleAxis<float>(angle, axis));
        m_rotation = Matrix4f::Identity();
        m_rotation.block(0, 0, 3, 3) = R;
        // Swap multiplication order to compensate for hemisphere change
        m_rotation = mStartRot * m_rotation;
    }
    else
    {
        m_rotation = mStartRot;
    }


}

void Camera::PlaneTranslation(int x, int y)
{
    // map window x,y into viewport x,y

    // start
    int sx = mStartClick[0] - mViewport[0];
    int sy = mStartClick[1] - mViewport[1];

    // current
    int cx = x - mViewport[0];
    int cy = y - mViewport[1];


    // compute "distance" of image plane (wrt projection matrix)
    float d = float(mViewport[3])/2.0f / tanf(mPerspective[0]*EIGEN_PI / 180.0f / 2.0f);

    // compute up plane intersect of clickpoint (wrt fovy)
    float su = -sy + mViewport[3]/2.0f;
    float cu = -cy + mViewport[3]/2.0f;

    // compute right plane intersect of clickpoint (ASSUMED FOVY is 1)
    float sr = (sx - mViewport[2]/2.0f);
    float cr = (cx - mViewport[2]/2.0f);

    Vector2f move(cr-sr, cu-su);

    // this maps move
    move *= -mCurrentDistance/d;

    mCurrentCenter = mStartCenter +
        move[0] * m_rotation.col(0).head<3>() +
        move[1] * m_rotation.col(1).head<3>();

}

Matrix4f Camera::GetProjection() const
{
    float f = float(1.0 / tan((mPerspective[0]*EIGEN_PI)/180.0f / 2.0f)); // 1/tangent = cotangent, use double on purpose inside and convert end result to float
    float aspect = mPerspective[1];
    float zfar = 10.0f;
    float znear = 0.01f;

    Matrix4f P(Matrix4f::Identity());
    P(0, 0) = min(1.f / aspect, 1.0f);
    P(1, 1) = min(aspect, 1.0f);
    P.col(2) = Vector4f(0, 0, (zfar + znear) / (zfar - znear), 1);
    P.col(3) = Vector4f(0, 0, -2 * zfar * znear / (zfar - znear), 0);

    return P;
}


Matrix4f Camera::GetWorldToView() const
{
    Matrix4f T(Matrix4f::Identity());
    T(2, 3) = mCurrentDistance;

    Matrix4f C(Matrix4f::Identity());
    C.block(0, 3, 3, 1) = -mCurrentCenter;

    return T * m_rotation.transpose() * C;
}

void Camera::DistanceZoom(int x, int y)
{
	(void)x;
    int sy = mStartClick[1] - mViewport[1];
    int cy = y - mViewport[1];

    float delta = float(cy-sy)/mViewport[3];

    // exponential zoom factor
    mCurrentDistance = mStartDistance * expf(delta);  
}

// JSON serialization for Camera (only stateful members)
void to_json(nlohmann::json& j, const Camera& c) {
    j = nlohmann::json{
        {"center", c.mCurrentCenter},
        {"rotation", c.m_rotation},
        {"distance", c.mCurrentDistance}
    };
}

void from_json(const nlohmann::json& j, Camera& c) {
    c.mCurrentCenter = j.at("center").get<Vector3f>();
    c.m_rotation = j.at("rotation").get<Matrix4f>();
    c.mCurrentDistance = j.at("distance").get<float>();
    
    // Also update the "start" versions so dragging works correctly after load
    c.mStartCenter = c.mCurrentCenter;
    c.mStartRot = c.m_rotation;
    c.mStartDistance = c.mCurrentDistance;
}

