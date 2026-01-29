// Include libraries
#include "glad/gl_core_33.h" // OpenGL
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h> // Window manager
#include <imgui.h>      // GUI Library
#include <imgui_impl_glfw.h>
#include "imgui_impl_opengl3.h"

#include <Eigen/Core> // Linear algebra
// #include <Eigen/Geometry>

#include <atomic>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <iterator>
#include <numeric>
#include <memory>
#include <mutex>
#include <string>
#include <sstream>
#include <vector>
#include <fstream>
#include <execution>
#include <set>
#include <filesystem>

#include <argparse/argparse.hpp>

#ifdef CS_C3100_USE_OPENMP
#include <omp.h>
#endif

#include "Utils.h"
#include "args.h"
#include "vec_utils.h"
#include "film.h"
#include "app.h"
#include "camera.h"
#include "ray.h"
#include "hit.h"
#include "scene_parser.h"
#include "light.h"
#include "material.h"
#include "object.h"
#include "ray_tracer.h"
#include "sampler.h"
#include "filter.h"

using Eigen::Vector2i;
using std::cerr, std::endl, std::array;

array<shared_ptr<Image4f>, 3> render(RayTracer &rt, SceneParser &scene, const AppState &state);

// The raytracer in this assignment is both a GUI program and a command line application.
int main(int argc, char **argv)
{
    if (argc == 1)
    {
        // no command line arguments; launch interactive viewer
        App *app = new App;
        app->run();
        return 0;
    }

    argparse::ArgumentParser program("assignment5");
    program.add_argument("--state")
        .help("Config JSON")
        .required();
    program.add_argument("--output")
        .help("Output PNG file")
        .default_value("");
    program.add_argument("--parallelize")
        .help("Run with multiple threads")
        .flag(); // if not given, false; if given without ==, set to true
    program.add_argument("--convert_gltf")
        .help("Convert scene to glTF format and exit")
        .flag();
    program.add_argument("--load_gltf")
        .help("Load scene from glTF instead of .txt")
        .flag();
    program.add_argument("--width")
        .scan<'d', int>();
    program.add_argument("--height")
        .scan<'d', int>();

    try
    {
        program.parse_args(argc, argv);
    }
    catch (const std::exception &err)
    {
        std::cerr << err.what() << std::endl;
        std::cerr << program;
        std::exit(1);
    }

    // Parse overrides to JSON state file from command line
    AppState state;
    state.load(program.get<string>("state"));

    if (!program.get<string>("output").empty())
    {
        state.ropt_output_image_path = program.get<string>("output");
        cerr << "Overriding output image path with '" << state.ropt_output_image_path << "'" << endl;
    }
    if (program.is_used("width"))
    {
        state.ropt_width = program.get<int>("width");
        cerr << "Overriding image width with " << state.ropt_width << endl;
    }
    if (program.is_used("height"))
    {
        state.ropt_height = program.get<int>("height");
        cerr << "Overriding image height with " << state.ropt_height << endl;
    }
    if (program.is_used("parallelize"))
    {
        state.ropt_parallelize = program.get<bool>("parallelize");
        cerr << "Overriding parallelize flag with " << (state.ropt_parallelize ? "TRUE" : "FALSE") << endl;
    }

    // Handle glTF conversion mode
    if (program.is_used("convert_gltf") && program.get<bool>("convert_gltf"))
    {
        cerr << "Converting scene to glTF format..." << std::endl;
        cerr << "Input: " << state.scene_path << std::endl;

        // Parse the scene
        auto scene_parser = SceneParser(state.scene_path);

        // Generate output path: replace .txt extension with .gltf and put in gltf subdirectory
        filesystem::path input_path(state.scene_path);
        filesystem::path output_dir = input_path.parent_path() / "gltf";
        filesystem::create_directories(output_dir);

        filesystem::path output_path = output_dir / input_path.stem();
        output_path.replace_extension(".gltf");

        cerr << "Output: " << output_path.generic_string() << std::endl;

        // Perform conversion
        scene_parser.serializeToGltf(output_path.generic_string());

        cerr << "Conversion complete!" << std::endl;
        return 0;
    }

    if (state.ropt_output_image_path.empty())
        fail("ropt_output_image_path must be specified!");

    // Parse the scene
    SceneParser scene_parser;
    if (program.is_used("load_gltf") && program.get<bool>("load_gltf"))
    {
        cerr << "Loading scene from glTF format..." << std::endl;
        scene_parser.loadFromGltf(state.scene_path);
    }
    else
    {
        scene_parser = SceneParser(state.scene_path);
    }
    // Construct tracer
    auto ray_tracer = RayTracer(scene_parser, state);

    // If there is no scene, just display the UV coords
    if (!scene_parser.getGroup())
        state.ropt_display_uv = true;

    // Render; measure time
    auto start = std::chrono::steady_clock::now();
    auto results = render(ray_tracer, scene_parser, state);
    auto end = std::chrono::steady_clock::now();

    // Save results.
    auto color_image = results[0];
    auto depth_image = results[1];
    auto normal_image = results[2];

    assert(color_image->getSize() == depth_image->getSize() && color_image->getSize() == normal_image->getSize());

    // First concatenate all three output images on top of each other.
    int w = color_image->getSize()(0);
    int h = color_image->getSize()(1);
    Image4f stack(Vector2i(w, 3 * h), Vector4f::Zero());
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x)
        {
            stack.pixel(x, y) = color_image->pixel(x, y);
            stack.pixel(x, y + h) = depth_image->pixel(x, y);
            stack.pixel(x, y + 2 * h) = normal_image->pixel(x, y);
        }

    // Then save.
    stack.exportPNG(state.ropt_output_image_path);

    cerr << "Rendered " << state.scene_path << " => " << state.ropt_output_image_path << " in " << std::chrono::duration_cast<std::chrono::milliseconds>(end - start).count() << "ms.\n";
    return 0;
}

// Actual renderer, called by both the command line and the interactive application.
// Returns array of three images: the color image, the depth image, and the normal image.
array<shared_ptr<Image4f>, 3> render(RayTracer &ray_tracer, SceneParser &scene, const AppState &state)
{
    auto image_size = Vector2i(state.ropt_width, state.ropt_height);
    float fAspect = float(image_size(0)) / image_size(1);

    // Construct images
    shared_ptr<Image4f> color_image = std::make_shared<Image4f>(image_size, Vector4f::Zero());
    shared_ptr<Image4f> depth_image = std::make_shared<Image4f>(image_size, Vector4f::Zero());
    shared_ptr<Image4f> normal_image = std::make_shared<Image4f>(image_size, Vector4f::Zero());

    // EXTRA
    // The Filter and Film objects are for implementing smarter supersampling extra credit.
    // The requirements only make use of "box filtering", i.e., taking averages of samples
    // just within each pixel so that each sample only affects one pixel.
    // Uncomment the lines below when you start working on the filtering extra.
    // shared_ptr<Filter> filter(Filter::constructFilter(state.ropt_pixel_filter, state.ropt_filter_radius));
    // Film film_color(color_image, filter);
    // Film film_depth(depth_image, filter);
    // Film film_normal(normal_image, filter);
    // mutex m;  // You need to wrap calls to Film::addSample() with std::lock_guard<std::mutex> guard(m)
    //          // in order not to cause issues with many threads writing to the same pixels at the same time.

    // progress counter (atomic to enable updating from different threads)
    std::atomic<int> lines_done = 0;

    // Main render loop that operates over the scanlines of the image!
    //      Inner loop over all x positions for a scaline
    //          Generate all the samples
    //          Fire rays and get shaded results
    //          Accumulate into image

#ifdef CS_C3100_USE_OPENMP
    // Set up number of threads as desired.
    int num_threads = 1;
    if (state.ropt_parallelize)
        num_threads = omp_get_num_procs();
    omp_set_num_threads(num_threads);

    cerr << "Using " << num_threads << " threads\n";
#endif

    // Loop over scanlines.
#ifdef CS_C3100_USE_OPENMP
#pragma omp parallel for
#endif
    for (int j = 0; j < state.ropt_height; ++j)
    {
        // Print progress info
#ifdef CS_C3100_USE_OPENMP
        if (omp_get_thread_num() == 0 && state.ropt_show_progress)
            ::printf("%.2f%% \r", lines_done * 100.0f / image_size(1));
#else
        if (state.ropt_show_progress)
            ::printf("%.2f%% \r", lines_done * 100.0f / image_size(1));
#endif

        // Construct sampler for this scanline.
        // Done this way so that we can retain determinism even when running parallel for loops.
        auto sampler = std::unique_ptr<Sampler>(
            Sampler::constructSampler(
                state.ropt_sampling_pattern,
                state.ropt_samples_per_pixel,
                state.ropt_random_seed + j));

        // Loop over pixels on a scanline
        for (int i = 0; i < state.ropt_width; ++i)
        {
            // When working on R9, use these to accumulate the results before writing to the respective images
            Vector3f color = Vector3f::Zero();
            Vector3f normal_color = Vector3f::Zero();
            float depth_color = 0.0f;
            
            // Loop through all the samples for this pixel.
            for (int n = 0; n < state.ropt_samples_per_pixel; ++n)
            {
                // Get the offset of the sample inside the pixel.
                // You need to fill in the implementation for this function when implementing supersampling.
                // The starter implementation only supports one sample per pixel through the pixel center.
                Vector2f subpixel_offset = sampler->getSamplePosition(n);
                Vector2f pixel_coordinates = Vector2f(float(i), float(j)) + subpixel_offset;

                // Convert floating-point pixel coordinate to canonical view coordinates in [-1,1]^2
                // You need to fill in the implementation for Camera::normalizedImageCoordinateFromPixelCoordinate.
                Vector2f normalized_image_coordinates = Camera::normalizedImageCoordinateFromPixelCoordinate(pixel_coordinates, image_size);

                // Generate the ray using the view coordinates
                // You need to fill in the implementation for this function.
                Ray r = scene.getCamera()->generateRay(normalized_image_coordinates, fAspect);

                // Trace the ray!
                Hit hit;
                float tmin = scene.getCamera()->getTMin();

                // You should fill in the gaps in the implementation of traceRay().
                // state.ropt_bounces gives the maximum number of reflections/refractions that should be traced.
                Vector3f sample_color = ray_tracer.traceRay(r, tmin, state.ropt_bounces, 1.0f, hit, Vector3f::Ones(), false);

                // YOUR CODE HERE (R0)
                // If state.ropt_display_uv is true, we want to render a test UV image where the color of each pixel
                // is a simple function of its position in the image. The red component should linearly increase
                // from 0 to 1 with the x coordinate increasing from 0 to state.ropt_width. Likewise the green component
                // should linearly increase from 0 to 1 as the y coordinate increases from 0 to state.ropt_height. Since
                // our image is two-dimensional we can't map blue to a simple linear function and just set it to 1.

                if (state.ropt_display_uv)
                {
                    float r = pixel_coordinates.x() / float(state.ropt_width);
                    float g = pixel_coordinates.y() / float(state.ropt_height);
                    sample_color = Vector3f(r, g, 1.0f);
                }


                // YOUR CODE HERE (R9)
                // This starter code only supports one sample per pixel and consequently directly
                // puts the returned color to the image. You should extend this code to handle
                // multiple samples per pixel. Also sample the depth and normal visualization like the color.
                // The requirement is just to take an average of all the samples within the pixel
                // (so-called "box filtering"). Note that this starter code does not take an average,
                // it just assumes the first and only sample is the final color.

                // For extra credit, you can implement more sophisticated ones, such as "tent" and bicubic
                // "Mitchell-Netravali" filters. This requires you to implement the addSample()
                // function in the Film class and use it instead of directly setting pixel values in the image.

                // Accumulate color samples for box filtering (averaging)
                color += sample_color;

                // Depth accumulation
                if (depth_image)
                {
                    // YOUR CODE HERE (R2)
                    // Here you should linearly map the t range [depth_min, depth_max] to the inverted range [1,0] for visualization
                    // Note the inversion; closer objects should appear brighter.
                    float f = 0.0f;
                    if (hit.material != nullptr) {
                        float t = hit.t;
                        float dmin = state.ropt_depth_min;
                        float dmax = state.ropt_depth_max;
                        if (dmax > dmin) {
                            float norm = (t - dmin) / (dmax - dmin);
                            norm = std::clamp(norm, 0.0f, 1.0f);
                            f = 1.0f - norm;
                        }
                    }
                    depth_color += f;
                }
                
                if (normal_image)
                {
                    Vector3f normal = hit.normal;
                    Vector3f col(fabs(normal[0]), fabs(normal[1]), fabs(normal[2]));
                    col = clip(col, Vector3f::Zero(), Vector3f::Ones());
                    normal_color += col;
                }
            }
            
            float num_samples_inv = 1.0f / state.ropt_samples_per_pixel;
            color *= num_samples_inv;
            
            color_image->pixel(i, j) = Vector4f{color(0), color(1), color(2), 1.0f};
            
            if (depth_image)
            {
                depth_color *= num_samples_inv;
                depth_image->pixel(i, j) = Vector4f{depth_color, depth_color, depth_color, 1.0f};
            }
            
            if (normal_image)
            {
                normal_color *= num_samples_inv;
                normal_image->pixel(i, j) = Vector4f{normal_color(0), normal_color(1), normal_color(2), 1.0f};
            }
        }
        ++lines_done;
    }

    // YOUR CODE HERE (EXTRA)
    // When working on the better antialias filtering, the
    // colors need to be normalized by dividing by the last channel.
    // Uncomment when you get there.
    // film_color.normalize_weights();
    // film_depth.normalize_weights();
    // film_normal.normalize_weights();

    return array<shared_ptr<Image4f>, 3>{color_image, depth_image, normal_image};
}
