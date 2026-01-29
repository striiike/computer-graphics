// Arcball camera by Eugene Hsu
// Based on 6.839 sample code for rotation code.
// Extended to handle translation (MIDDLE) and scale (RIGHT)

// -*-c++-*-
#ifndef CAMERA_H
#define CAMERA_H

class Camera
{
public:

    Camera();
       
    void SetDimensions(int w, int h);
    void SetViewport(int x, int y, int w, int h);
    void SetPerspective(float fovy);

    // Call from whatever UI toolkit
    void MouseClick(int button, int x, int y);
    void MouseDrag(int x, int y);
    void MouseRelease(int x, int y);

    // Apply viewport, perspective, and modeling
    Matrix4f GetProjection() const;
    Matrix4f GetWorldToView() const;

    // Set for relevant vars
    void SetCenter(const Vector3f& center);
    void SetRotation(const Matrix4f& rotation);
    void SetDistance(const float distance);

    // Get for relevant vars
    Vector3f GetCenter() const { return mCurrentCenter; }
    Matrix4f GetRotation() const { return m_rotation; }
    float GetDistance() const { return mCurrentDistance; }
    
    // JSON serialization support (for stateful members only)
    friend void to_json(nlohmann::json& j, const Camera& c);
    friend void from_json(const nlohmann::json& j, Camera& c);
    
private:

    // States 
    // {ephemeral} window width and height
    int     mDimensions[2] = { 0, 0 };
    // {ephemeral} mouse position at start of drag operation
    int     mStartClick[2] = { 0, 0 };
    // {ephemeral} which mouse button is currently pressed (-1 if none)
    int     mButtonState = -1;

    // For rotation
    // {ephemeral} rotation matrix at start of drag operation
    Matrix4f mStartRot = Matrix4f::Identity();
    // {stateful} current camera orientation
    Matrix4f m_rotation = Matrix4f::Identity();

    // For translation
    // {ephemeral} field of view (fovy) and aspect ratio
    float   mPerspective[2] = { 0.0f, 0.0f };
    // {ephemeral} viewport position (x, y) and dimensions (w, h)
    int     mViewport[4] = { 0, 0, 0, 0 };
    // {ephemeral} camera target position at start of drag operation
    Vector3f mStartCenter = Vector3f{ 0.0f, 0.0f, 0.0f };
    // {stateful} current camera target/lookat position
    Vector3f mCurrentCenter = Vector3f{ 0.0f, 0.0f, 0.0f };

    // For zoom
    // {ephemeral} camera distance from target at start of drag operation
    float   mStartDistance = 1.5f;
    // {stateful} current camera distance from target
    float   mCurrentDistance = 1.5f;

    void ArcBallRotation(int x, int y);
    void PlaneTranslation(int x, int y);
    void DistanceZoom(int x, int y);
};

#endif
