
#include "app.h"

#include "subdiv.h"

#include <vector>
#include <map>
#include <set>
#include <iostream>
#include <fstream>


// assumes vertices and indices are already filled in.
void MeshWithConnectivity::computeConnectivity()
{
    // assign default values. boundary edges (no neighbor on other side) are denoted by -1.
    neighborTris.assign(indices.size(), Vector3i{ -1, -1, -1 });
    neighborEdges.assign(indices.size(), Vector3i{ -1, -1, -1 });

    // bookkeeping: map edges (vert0, vert1) to (triangle, edge_number) pairs
    typedef std::map<std::pair<int, int>, std::pair<int, int>> edgemap_t;
    edgemap_t M;

    for (int i = 0; i < (int)indices.size(); ++i) {
        // vertex index is also an index for the corresponding edge starting at that vertex
        for (int j = 0; j < 3; ++j) {
            int v0 = indices[i][j];
            int v1 = indices[i][(j + 1) % 3];
            auto it = M.find(std::make_pair(v1, v0));
            if (it == M.end()) {
                // edge not found, add myself to mapping
                // (opposite direction than when finding because we look for neighbor edges)
                M[std::make_pair(v0, v1)] = std::make_pair(i, j);
            }
            else {
                if (it->second.first == -1) {
                    std::cerr << "Non-manifold edge detected\n";
                }
                else {
                    // other site found, let's fill in the data
                    int other_t = it->second.first;
                    int other_e = it->second.second;

                    neighborTris[i][j] = other_t;
                    neighborEdges[i][j] = other_e;

                    neighborTris[other_t][other_e] = i;
                    neighborEdges[other_t][other_e] = j;

                    it->second.first = -1;
                }
            }
        }
    }

}

using std::min, std::max;

// Helper function to generate age-based colors
Vector3f generateAgeBasedColor(int generation) {
    switch(generation) {
        case 0:  return Vector3f(0.9f, 0.9f, 0.9f);  // Light gray (original vertices)
        case 1:  return Vector3f(1.0f, 0.0f, 0.0f);  // Red (1st generation)
        case 2:  return Vector3f(1.0f, 0.5f, 0.0f);  // Orange (2nd generation) 
        case 3:  return Vector3f(1.0f, 1.0f, 0.0f);  // Yellow (3rd generation)
        case 4:  return Vector3f(0.0f, 1.0f, 0.0f);  // Green (4th generation)
        case 5:  return Vector3f(0.0f, 0.0f, 1.0f);  // Blue (5th generation)
        case 6:  return Vector3f(0.5f, 0.0f, 1.0f);  // Purple (6th generation)
        default: return Vector3f(1.0f, 0.0f, 1.0f);  // Magenta (7th+ generation)
    }
}

void MeshWithConnectivity::traverseOneRing(int i, int j, Vector3f& position, Vector3f& normal, Vector3f& color, vector<int>* debug_indices, bool age_based_coloring) const {

    // YOUR CODE HERE (R5):
    // Compute the new position, normal and color for the even (old) vertices
    // Implement the loop through neighbors using the connectivity information

    // debug_indices should be only provided when calling from app.cpp to construct the debug visualization. When actually computing the subdivision in
    // MeshWithConnectivity::LoopSubdivision() you should give a nullptr instead.

    // Store original color for age-based visualization
    Vector3f original_color = color;

    if (i < 0 || j < 0) {
        return;
    }
    int v0 = indices[i][j];
    int n = 0;

    std::set<int> visited;
    std::set<int> boundary_vertices;

    bool has_boundary = false;
    int cur_t = i;
    int cur_e = j;
    int prev_t = -1;
    int prev_e = -1;
    int next_e = -1;

    while (true) {
        if (indices[cur_t][cur_e] == v0) {
            next_e = (cur_e + 2) % 3;
            visited.insert(indices[cur_t][(cur_e + 2) % 3]);
        }
        else if (indices[cur_t][(cur_e + 1) % 3] == v0) {
            next_e = (cur_e + 1) % 3;
            visited.insert(indices[cur_t][(cur_e + 2) % 3]);
        }

        n++;

        // logging only for boundary
        prev_e = cur_e;
        prev_t = cur_t;

        cur_e = neighborEdges[cur_t][next_e];
        cur_t = neighborTris[cur_t][next_e];

        if (cur_t == i) break;
        else if (cur_t == -1) {
            boundary_vertices.insert(indices[prev_t][(prev_e + 2) % 3]);
            if (has_boundary) break;
            else has_boundary = true;

            cur_e = (j + 2) % 3;
            cur_t = i;
        }
    }

    if (has_boundary) {
        position = 0.75f * positions[v0];
        normal = 0.75f * normals[v0];
        // Keep age-based color for visualization, or compute weighted if debugging or not using age-based coloring
        if (!age_based_coloring) {
            color = 0.75f * colors[v0];
            for (auto v : boundary_vertices) {
                color += 0.125f * colors[v];
            }
        } else {
            color = original_color; // Preserve age-based color
        }
        for (auto v : boundary_vertices) {
            position += 0.125f * positions[v];
            normal += 0.125f * normals[v];
        }
        return;
    }

    double B = (n == 3) ? 3.0 / 16.0 : 3.0 / (8.0 * n);

    position = (1 - n * B) * positions[v0];
    normal = (1 - n * B) * normals[v0];
    
    // Keep age-based color for visualization, or compute weighted if debugging or not using age-based coloring
    if (!age_based_coloring) {
        color = (1 - n * B) * colors[v0];
        for (auto v : visited) {
            color += B * colors[v];
        }
    } else {
        color = original_color; // Preserve age-based color
    }

    for (auto v : visited) {
        position += B * positions[v];
        normal += B * normals[v];
    }
}


void MeshWithConnectivity::LoopSubdivision(DrawMode mode, bool crude_boundaries, bool age_based_coloring, int current_generation) {
    
    // generate new (odd) vertices

    // visited edge -> vertex position information
    // Note that this is different from the one in computeConnectivity()
    typedef std::map<std::pair<int, int>, int> edgemap_t;
    edgemap_t new_vertices;

    // The new data must be doublebuffered or otherwise some of the calculations below would
    // not read the original positions but the newly changed ones, which is slightly wrong.
    vector<Vector3f> new_positions(positions.size());
    vector<Vector3f> new_normals(normals.size());
    vector<Vector3f> new_colors(colors.size());
    vector<int> new_generations(positions.size());
    
    // Initialize generation tracking if not already done
    if (generations.empty()) {
        generations.assign(positions.size(), 0); // All original vertices are generation 0
    }
    
    // Copy existing generation data
    for (size_t i = 0; i < positions.size(); ++i) {
        new_generations[i] = generations[i];
    }

    for (size_t i = 0; i < indices.size(); ++i)
        for (int j = 0; j < 3; ++j) {
            int v0 = indices[i][j];
            int v1 = indices[i][(j + 1) % 3];

            // Map the edge endpoint indices to new vertex index.
            // We use min and max because the edge direction does not matter when we finally
            // rebuild the new faces (R3); this is how we always get unique indices for the map.
            auto edge = std::make_pair(min(v0, v1), max(v0, v1));

            // With naive iteration, we would find each edge twice, because each is part of two triangles
            // (if the mesh does not have any holes/empty borders). Thus, we keep track of the already
            // visited edges in the new_vertices map. That requires the small R3 task below in the 'if' block.
            if (new_vertices.find(edge) == new_vertices.end()) {
                // YOUR CODE HERE (R4): compute the position for odd (= new) vertex.
                // You will need to use the neighbor information to find the correct vertices and then combine the four corner vertices with the correct weights.
                // Be sure to see section 3.2 in the handout for an in depth explanation of the neighbor index tables; the scheme is somewhat involved.
                Vector3f pos, col, norm;

                // The default implementation just puts the new vertex at the edge midpoint.
                pos = 0.5f * (positions[v0] + positions[v1]);
                col = 0.5f * (colors[v0] + colors[v1]);
                norm = 0.5f * (normals[v0] + normals[v1]);

                int v_this_side = indices[i][(j + 2) % 3];
                int neighbor_t = neighborTris[i][j];
                int neighbor_e = -1;
                int v_other_side = -1;
                
                if (neighbor_t != -1) {
                    neighbor_e = neighborEdges[i][j];
                    v_other_side = indices[neighbor_t][(neighbor_e + 2) % 3];
                }

                // Only do this if "R3 & R4" or the full subdivision mode are selected in the UI
                // (this allows you to see the different stages separately)
                if (mode >= DrawMode::Subdivision_R3_R4) {
                    // Compute the proper new vertex attributes here!
                    if (neighbor_t != -1) {
                        pos = 3.0f / 8.0f * (positions[v0] + positions[v1]) + 1.0f / 8.0f * (positions[v_this_side] + positions[v_other_side]);
                        norm = 3.0f / 8.0f * (normals[v0] + normals[v1]) + 1.0f / 8.0f * (normals[v_this_side] + normals[v_other_side]);
                    }
                    else if (crude_boundaries) {
                        pos = 0.5f * (positions[v0] + positions[v1]);
                        norm = 0.5f * (normals[v0] + normals[v1]);
                    }
                }

                // Age-based coloring: assign color based on generation
                if (age_based_coloring) {
                    col = generateAgeBasedColor(current_generation + 1); // New vertices get next generation
                } else {
                    // Default color computation based on neighbor vertices
                    if (mode >= DrawMode::Subdivision_R3_R4) {
                        if (neighbor_t != -1) {
                            col = 3.0f / 8.0f * (colors[v0] + colors[v1]) + 1.0f / 8.0f * (colors[v_this_side] + colors[v_other_side]);
                        } else if (crude_boundaries) {
                            col = 0.5f * (colors[v0] + colors[v1]);
                        }
                    } else {
                        col = 0.5f * (colors[v0] + colors[v1]);
                    }
                }

                new_positions.push_back(pos);
                new_colors.push_back(col);
                new_normals.push_back(norm);
                new_generations.push_back(current_generation + 1); // New vertices are next generation

                // YOUR CODE HERE (R3):
                // Map the edge to the correct vertex index.
                // This is just one line! Use new_vertices and the index of the position that was just pushed back to the vector.
                new_vertices[edge] = (int)new_positions.size() - 1;
            }
        }
    // compute positions for even (old) vertices
    vector<bool> vertexComputed(new_positions.size(), false);

    for (int i = 0; i < (int)indices.size(); ++i) {
        for (int j = 0; j < 3; ++j) {
            int v0 = indices[i][j];

            // don't redo if this one is already done
            if (vertexComputed[v0])
                continue;

            vertexComputed[v0] = true;


            // YOUR CODE HERE (R5): reposition the old vertices

            // This default implementation just passes the data through unchanged.
            // You need to replace these three lines with the loop over the 1-ring
            // around vertex v0, and compute the new position as a weighted average
            // of the other vertices as described in the handout.

            // If you're having a difficult time, you can try debugging your implementation
            // with the debug highlight mode. If you press alt, traverseOneRing will be called
            // for only the vertex under your mouse cursor, which should help with debugging.

            Vector3f pos(Vector3f::Zero());
            Vector3f norm(Vector3f::Zero());
            Vector3f col(Vector3f::Zero());

            pos = positions[v0];
            norm = normals[v0];
            // Age-based coloring: assign color based on vertex generation
            if (age_based_coloring) {
                col = generateAgeBasedColor(generations[v0]);
            } else {
                col = colors[v0]; // Keep original colors
            }

            // Only do this if the full subdivision mode is selected in the UI
            if (mode == DrawMode::Subdivision) {
                // Write the traverse logic in traverseOneRing and modify pos, norm and col accordingly.
                traverseOneRing(i, j, pos, norm, col, nullptr, age_based_coloring);
                // Restore age-based color after traverseOneRing (which might modify it)
                if (age_based_coloring) {
                    col = generateAgeBasedColor(generations[v0]);
                }
            }

            new_positions[v0] = pos;
            new_colors[v0] = col;
            new_normals[v0] = norm;
        }
    }



    // and then, finally, regenerate topology
    // every triangle turns into four new ones
    std::vector<Vector3i> new_indices;
    new_indices.reserve(indices.size() * 4);
    for (size_t i = 0; i < indices.size(); ++i) {
        Vector3i even = indices[i]; // start vertices of e_0, e_1, e_2

        // YOUR CODE HERE (R3):
        // fill in X and Y (it's the same for both)
        auto edge_a = std::make_pair(min(even[0], even[1]), max(even[0], even[1]));
        auto edge_b = std::make_pair(min(even[1], even[2]), max(even[1], even[2]));
        auto edge_c = std::make_pair(min(even[2], even[0]), max(even[2], even[0]));

        // The edges edge_a, edge_b and edge_c now define the vertex indices via new_vertices.
        // (The mapping is done in the loop above.)
        // The indices define the smaller triangle inside the indices defined by "even", in order.
        // Read the vertex indices out of new_vertices to build the small triangle "odd"

        Vector3i odd = Vector3i(
            new_vertices[edge_a],
            new_vertices[edge_b],
            new_vertices[edge_c]
        );

        // Then, construct the four smaller triangles from the surrounding big triangle  "even"
        // and the inner one, "odd". Push them to "new_indices".

        new_indices.push_back(Vector3i(even[0], odd[0], odd[2]));
        new_indices.push_back(Vector3i(even[1], odd[1], odd[0]));
        new_indices.push_back(Vector3i(even[2], odd[2], odd[1]));
        new_indices.push_back(odd);

        // NOTE: REMOVE the following line after you're done with the new triangles.
        // This just keeps the mesh intact and serves as an example on how to add new triangles.
        //new_indices.push_back( Vector3i( even[0], even[1], even[2] ) );
    }

    // ADD THESE LINES when R3 is finished. Replace the originals with the repositioned data.
    indices = std::move(new_indices);
    positions = std::move(new_positions);
    normals = std::move(new_normals);
    colors = std::move(new_colors);
    generations = std::move(new_generations);
}

MeshWithConnectivity* MeshWithConnectivity::loadOBJ(const string& filename, bool crude_boundary)
{
    // Open input file stream for reading.
    std::ifstream input(filename, std::ios::in);

    // vertex and index arrays read from OBJ
    vector<Vector3f> positions;
    vector<Vector3i> faces;

    // Read the file line by line.
    string line;
    while (getline(input, line)) {
        for (auto& c : line)
            if (c == '/')
                c = ' ';

        Vector3i  f; // vertex indices
        Vector3f  v;
        string    s;

        // Create a stream from the string to pick out one value at a time.
        std::istringstream        iss(line);

        // Read the first token from the line into string 's'.
        // It identifies the type of object (vertex or normal or ...)
        iss >> s;

        if (s == "v") { // vertex position
            iss >> v[0] >> v[1] >> v[2];
            positions.push_back(v);
        }
        else if (s == "f") { // face
            iss >> f[0] >> f[1] >> f[2];
            f -= Vector3i{ 1, 1, 1 }; // go to zero-based indices from OBJ's one-based
            faces.push_back(f);
        }
    }

    // deduplicate vertices (lexicographical comparator CompareVector3f defined in app.h)
    // first, insert all positions into a search structure
    typedef std::map<Vector3f, unsigned, CompareVector3f> postoindex_t;
    postoindex_t vmap;
    for (auto& v : positions)
        if (vmap.find(v) == vmap.end()) // if this position wasn't there..
            vmap[v] = vmap.size();      // put it in and mark down its index (==current size of map)

    // Construct mesh:
    // Insert the unique vertices into their right places in the vertex array,
    // and compute bounding box while we're at it
    MeshWithConnectivity* pMesh = new MeshWithConnectivity();
    pMesh->positions.resize(vmap.size());
    pMesh->colors.resize(vmap.size());
    pMesh->normals.resize(vmap.size());
    pMesh->generations.resize(vmap.size());
    Eigen::Array3f bbmin{ FLT_MAX, FLT_MAX, FLT_MAX };
    Eigen::Array3f bbmax = -bbmin;
    for (auto& unique_vert : vmap)
    {
        pMesh->positions[unique_vert.second] = unique_vert.first;
        pMesh->colors[unique_vert.second] = Vector3f{ 0.75f, 0.75f, 0.75f };
        pMesh->normals[unique_vert.second] = Vector3f::Zero();
        pMesh->generations[unique_vert.second] = 0; // All original vertices are generation 0
        bbmin = bbmin.min(unique_vert.first.array());
        bbmax = bbmax.max(unique_vert.first.array());
    }

    // set up indices: loop over all faces, look up deduplicated vertex indices by using position from original array
    pMesh->indices.resize(faces.size());
    for (size_t i = 0; i < faces.size(); ++i)
    {
        int i0 = vmap[positions[faces[i][0]]];  // the unique index of the 3D position vector referred to by 0th index of faces[i], etc.
        int i1 = vmap[positions[faces[i][1]]];
        int i2 = vmap[positions[faces[i][2]]];
        pMesh->indices[i] = Vector3i{ i0, i1, i2 };
    }

    // center mesh to origin and normalize scale
    // first construct scaling and translation matrix
    float scale = 10.0f / Vector3f(bbmax - bbmin).norm();
    Vector3f ctr = 0.5f * Vector3f(bbmin + bbmax);
    Matrix4f ST{
        { scale,  0.0f,  0.0f, -ctr(0) * scale },
        {  0.0f, scale,  0.0f, -ctr(1) * scale },
        {  0.0f,  0.0f, scale, -ctr(2) * scale },
        {  0.0f,  0.0f,  0.0f,            1.0f }
    };
    // then apply it to all vertices
    for (auto& v : pMesh->positions)
    {
        Vector4f v4;
        v4 << v, 1.0f;
        v4 = ST * v4;
        v = v4.block(0, 0, 3, 1);
    }
    // put in the vertex normals..
    pMesh->computeVertexNormals();
    pMesh->computeConnectivity();

    return pMesh;
}

std::tuple<int, int> MeshWithConnectivity::pickTriangle(const Vector3f& o, const Vector3f& d) const
{
    float mint = FLT_MAX;
    int rettri = -1;
    int retind = -1;
    for (size_t i = 0; i < indices.size(); ++i)
    {
        const Vector3f& p0 = positions[indices[i](0)];
        const Vector3f& p1 = positions[indices[i](1)];
        const Vector3f& p2 = positions[indices[i](2)];
        Matrix3f T;
        T << p0 - p1, p0 - p2, d;
        Vector3f b = p0 - o;
        Vector3f x = T.inverse() * b;

        float b1 = x(0);
        float b2 = x(1);
        float t = x(2);

        if (b1 >= 0.0f &&
            b2 >= 0.0f &&
            b1 + b2 <= 1.0f &&
            t > 0 &&
            t < 1 &&
            t < mint)
        {
            mint = t;
            rettri = i;

            Vector3f hit = o + t * d;
            retind = (p0 - hit).norm() < (p1 - hit).norm() ? 0 : 1;
            retind = std::min((p0 - hit).norm(), (p1 - hit).norm()) < (p2 - hit).norm() ? retind : 2;
        }
    }
    return std::make_tuple(rettri, retind);
}
