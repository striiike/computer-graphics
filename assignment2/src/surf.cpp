// Include libraries
#include "glad/gl_core_33.h"                // OpenGL
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>             // Window manager
#include <imgui.h>                  // GUI Library
#include <imgui_impl_glfw.h>
#include "imgui_impl_opengl3.h"

#include <Eigen/Dense>              // Linear algebra
#include <Eigen/Geometry>
#include <string>
#include <vector>
#include <memory>

using namespace std;        // enables writing "string" instead of std::string, etc.
using namespace Eigen;      // enables writing "Vector3f" instead of "Eigen::Vector3f", etc.

#include "surf.h"
//#include "extra.h"
#include "Utils.h"

using namespace std;

namespace
{
    // This is a generic function that generates a set of triangle
    // faces for a sweeping a profile curve along "something".  For
    // instance, say you want to sweep the profile curve [01234]:
    //
    //   4     9     10
    //    3     8     11
    //    2 --> 7 --> 12 ----------[in this direction]--------->
    //    1     6     13 
    //   0     5     14
    //
    // Then the "diameter" is 5, and the "length" is how many times
    // the profile is repeated in the sweep direction.  This function
    // generates faces in terms of vertex indices.  It is assumed that
    // the indices go as shown in the picture (the first dia vertices
    // correspond to the first repetition of the profile curve, and so
    // on).  It will generate faces [0 5 1], [1 5 6], [1 6 2], ...
    // The boolean variable "closed" will determine whether the
    // function closes the curve (that is, connects the last profile
    // to the first profile).


    // 0<-__5
    // |   /\
    // v  /
    // 1 /
    // 2
    // 3
    // this is the right one

    static vector<Vector3i> triSweep(unsigned dia, unsigned len, bool closed)
    {
        vector<Vector3i> ret;

        // YOUR CODE HERE: generate zigzagging triangle indices and push them to ret.
        for (unsigned j = 0; j < len; ++j) {
            for (unsigned i = 0; i < dia - 1; ++i) {
                ret.push_back(Vector3i(i + j * dia, (i + 1) + j * dia, i + ((j + 1) % len) * dia));
                ret.push_back(Vector3i((i + 1) + j * dia, (i + 1) + ((j + 1) % len) * dia, i + ((j + 1) % len) * dia));
            }
        }

        return ret;
    }

    // We're only implenting swept surfaces where the profile curve is
    // flat on the xy-plane.  This is a check function.
    static bool checkFlat(const vector<CurvePoint>& profile)
    {
        for (unsigned i = 0; i < profile.size(); i++)
            if (profile[i].position[2] != 0.0 ||
                profile[i].tangent[2] != 0.0 ||
                profile[i].normal[2] != 0.0)
                return false;

        return true;
    }
}

GeneratedSurface makeSurfRev(const vector<CurvePoint>& profile, unsigned steps)
{
    GeneratedSurface surface;

    if (!checkFlat(profile))
    {
        cerr << "surfRev profile curve must be flat on xy plane." << endl;
        exit(0);
    }

    // YOUR CODE HERE: build the surface.  See surf.h for type details.
    // Generate the vertices and normals by looping the number of the steps and again for each 
    // point in the profile (that's two cascaded loops), and finally get the faces with triSweep.
    // You'll need to rotate the curve at each step, similar to the cone in assignment 0 but
    // now you should be using a real rotation matrix.

    Matrix3f R;
    R = AngleAxisf(2.0f * EIGEN_PI / steps, Vector3f::UnitY());

    unsigned profile_size = profile.size();

    surface.positions.reserve(profile_size * steps);
    surface.normals.reserve(profile_size * steps);

    // x is garanteed to be negative
    for (unsigned i = 0; i < profile_size; i++) {
        surface.normals.push_back(-profile[i].normal);
        surface.positions.push_back(profile[i].position);
    }

    for (unsigned i = 0; i < steps - 1; i++) {
        for (unsigned j = 0; j < profile_size; j++) {
            surface.normals.push_back(R * surface.normals[i * profile_size + j]);
            surface.positions.push_back(R * surface.positions[i * profile_size + j]);
        }
    }

        surface.indices = triSweep(profile.size(), steps, true);
    return surface;


    cerr << "\t>>> makeSurfRev called (but not implemented).\n\t>>> Returning empty surface." << endl;

    return surface;
}

GeneratedSurface makeGenCyl(const vector<CurvePoint>& profile, const vector<CurvePoint>& sweep)
{
    GeneratedSurface surface;

    if (!checkFlat(profile))
    {
        cerr << "genCyl profile curve must be flat on xy plane." << endl;
        exit(0);
    }

    // YOUR CODE HERE: build the surface. 
    // This is again two cascaded loops. Build the local coordinate systems and transform
    // the points in a very similar way to the one with makeSurfRev.
    unsigned profile_size = profile.size();
    unsigned sweep_size = sweep.size();

    surface.positions.resize(profile_size * sweep_size);
    surface.normals.resize(profile_size * sweep_size);

    for (unsigned i = 0; i < sweep_size; i++) {
        Vector3f V = sweep[i].position;

        Matrix3f R = (Matrix3f() << sweep[i].normal, sweep[i].binormal, sweep[i].tangent).finished();

        for (unsigned j = 0; j < profile_size; j++) {
            Vector3f n = -R * (profile[j].normal);
            Vector3f v = R * (profile[j].position) + V;

            surface.normals[i * profile_size + j] = n;
            surface.positions[i * profile_size + j] = v;
        }
    }

    surface.indices = triSweep(profile_size, sweep_size, false);
    return surface;

    cerr << "\t>>> makeGenCyl called (but not implemented).\n\t>>> Returning empty surface." << endl;

    return surface;
}
