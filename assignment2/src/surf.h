#pragma once

#include "curve.h"

#include <iostream>


struct ParsedSurface {
    std::string type;
    std::vector<unsigned> curve_indices;
};

// GeneratedSurface is just a struct that contains vertices, normals, and
// faces.  VV[i] is the position of vertex i, and VN[i] is the normal
// of vertex i.  A face is a triple i,j,k corresponding to a triangle
// with (vertex i, normal i), (vertex j, normal j), ...
struct GeneratedSurface
{
    std::vector<Vector3f> positions, normals;
    std::vector<Vector3i> indices;
};

// Sweep a profile curve that lies flat on the xy-plane around the
// y-axis.  The number of divisions is given by steps.
GeneratedSurface makeSurfRev(const std::vector<CurvePoint>& profile, unsigned steps);

GeneratedSurface makeGenCyl(const std::vector<CurvePoint>& profile, const vector<CurvePoint>& sweep);


// JSON serialization for ParsedSurface
using json = nlohmann::json;

static inline void to_json(json& j, const ParsedSurface& s) {
    j = json{ {"type", s.type}, {"curve_indices", s.curve_indices} };
}

static inline void from_json(const json& j, ParsedSurface& s) {
    j.at("type").get_to(s.type);
    j.at("curve_indices").get_to(s.curve_indices);
}
