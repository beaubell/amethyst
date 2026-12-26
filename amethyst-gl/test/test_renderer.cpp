/***********************************************************************
 Amethyst-GL
  - Checks that every graphics runtime draws the same thing

 Runs without a display.  Runtimes that can't be started are skipped,
 unless AMETHYST_TEST_REQUIRE_ALL is set.

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#define BOOST_TEST_MODULE Test Renderer
#include <boost/test/unit_test.hpp>
#include <boost/test/data/test_case.hpp>

#include "../renderer.h"

#ifdef AMETHYST_HAVE_VULKAN
#include "lib/vulkan.hpp"
#endif

#include "glm/gtc/matrix_transform.hpp"

#include <SDL3/SDL.h>

#include <array>
#include <cstdlib>
#include <functional>
#include <map>
#include <optional>

namespace amethyst::client {
std::ostream& operator<<(std::ostream& os, GraphicsRuntime runtime) { return os << to_string(runtime); }
}

using namespace amethyst::client;
namespace data = boost::unit_test::data;

namespace renderer_tests {

constexpr unsigned int WIDTH  = 320;
constexpr unsigned int HEIGHT = 240;

using Color = std::array<int, 3>;

const Color BLACK = {0, 0, 0};
const Color RED   = {255, 0, 0};
const Color GREEN = {0, 255, 0};
const Color BLUE  = {0, 0, 255};

struct Video
{
    Video()
    {
        SDL_SetHint(SDL_HINT_VIDEO_DRIVER, "offscreen");
        BOOST_REQUIRE_MESSAGE(SDL_Init(SDL_INIT_VIDEO), SDL_GetError());
    }
    ~Video() { SDL_Quit(); }
};
BOOST_TEST_GLOBAL_FIXTURE(Video);

const auto runtimes = data::make(compiled_graphics_runtimes());

auto open(GraphicsRuntime runtime) -> std::unique_ptr<Renderer>
{
    try
    {
        return make_renderer(runtime, "test", WIDTH, HEIGHT);
    }
    catch (const std::exception& e)
    {
        if (std::getenv("AMETHYST_TEST_REQUIRE_ALL"))
            BOOST_FAIL(e.what());
        BOOST_TEST_MESSAGE("Skipping " << to_string(runtime) << ": " << e.what());
        return nullptr;
    }
}

/// Draw several frames, so that buffers get reused, and return the last one.
auto draw(Renderer& renderer, const std::function<void(unsigned int eye)>& scene, bool stereo = false) -> Screenshot
{
    Screenshot result;
    for (int frame = 0; frame < 5; frame++)
    {
        BOOST_REQUIRE(renderer.begin_frame());
        for (unsigned int eye = 0; eye < (stereo ? 2u : 1u); eye++)
        {
            renderer.begin_eye(eye);
            scene(eye);
        }
        renderer.end_frame(stereo, frame == 4 ? &result : nullptr);
    }
#ifdef AMETHYST_HAVE_VULKAN
    if (const auto vulkan = renderer.vulkan_context())
        BOOST_CHECK_EQUAL(vulkan->validation_errors(), 0u);
#endif
    return result;
}

auto pixel(const Screenshot& image, unsigned int x, unsigned int y) -> Color
{
    const auto* rgba = &image.rgba.at((static_cast<std::size_t>(y)*image.width + x)*4);
    return {rgba[0], rgba[1], rgba[2]};
}

void check_pixel(const Screenshot& image, unsigned int x, unsigned int y, const Color& expected)
{
    const Color found = pixel(image, x, y);
    for (std::size_t i = 0; i < 3; i++)
        BOOST_CHECK_MESSAGE(std::abs(found[i] - expected[i]) <= 1, "pixel (" << x << ", " << y << ") is " << found[0] << "," << found[1]
                            << "," << found[2] << ", expected " << expected[0] << "," << expected[1] << "," << expected[2]);
}

/// Pixels to clip space, with y pointing down
const glm::dmat4 SCREEN = glm::ortho(0.0, static_cast<double>(WIDTH), static_cast<double>(HEIGHT), 0.0);

/// Triangle strip
auto rectangle(float x0, float y0, float x1, float y1) -> std::vector<glm::vec2>
{
    return {{x0, y0}, {x0, y1}, {x1, y0}, {x1, y1}};
}

void draw_rectangle(Renderer& renderer, const std::vector<glm::vec2>& corners, const glm::vec4& color)
{
    const FlatUniforms uniforms = {renderer.mvp(SCREEN, glm::dmat4(1.0)), color};
    renderer.draw(Pipeline::Flat, Topology::TriangleStrip, {corners}, uniforms);
}

auto model_uniforms(const Renderer& renderer, const glm::dmat4& projection, const glm::dmat4& view, const glm::vec3& color) -> ModelUniforms
{
    ModelUniforms uniforms = {};
    uniforms.mvp              = renderer.mvp(projection, view);
    uniforms.model_view       = view;
    uniforms.light_position   = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f);
    uniforms.light_intensity  = glm::vec4(1.0f);
    uniforms.material_ambient = glm::vec4(color, 1.0f);
    uniforms.material_specular.w = 1.0f;
    return uniforms;
}

} // namespace renderer_tests

using namespace renderer_tests;


BOOST_DATA_TEST_CASE(test_orientation, runtimes, runtime)
{
    const auto renderer = open(runtime);
    if (!renderer) return;

    const auto image = draw(*renderer, [&](unsigned int)
    {
        draw_rectangle(*renderer, rectangle(10, 20, 60, 50), {1, 0, 0, 1});
        draw_rectangle(*renderer, rectangle(260, 200, 310, 230), {0, 1, 0, 1});
        draw_rectangle(*renderer, rectangle(260, 200, 310, 230), {0, 0, 1, 0.5});  // Blends with the one below
    });

    BOOST_REQUIRE_EQUAL(image.width, WIDTH);
    BOOST_REQUIRE_EQUAL(image.height, HEIGHT);
    check_pixel(image, 10, 20, RED);
    check_pixel(image, 59, 49, RED);
    check_pixel(image, 9, 20, BLACK);
    check_pixel(image, 60, 49, BLACK);
    check_pixel(image, 280, 215, {0, 127, 127});
    check_pixel(image, 160, 120, BLACK);
}


// Objects are tens of thousands of kilometers apart, seen from a similar distance
BOOST_DATA_TEST_CASE(test_depth, runtimes, runtime)
{
    const auto renderer = open(runtime);
    if (!renderer) return;

    const double near = 10.0, far = 1e15;  // Same as the camera
    const glm::dmat4 projection = glm::frustum(-near, near, -near, near, near, far);

    const auto plane = [&](float distance, float size)
    {
        const std::vector<glm::vec3> positions = {{-size, size, -distance}, {-size, -size, -distance}, {size, size, -distance}, {size, -size, -distance}};
        const std::vector<glm::vec3> normals(4, glm::vec3(0, 0, 1));
        const std::vector<glm::vec2> texcoords(4, glm::vec2(0, 0));
        return renderer->create_mesh(Pipeline::Model, {positions, normals, texcoords});
    };
    const auto front = plane(1e7f, 5e6f);
    const auto back  = plane(4e7f, 4e7f);

    const auto image = draw(*renderer, [&](unsigned int)
    {
        const glm::dmat4 view(1.0);
        renderer->draw(Pipeline::Model, Topology::TriangleStrip, *front, model_uniforms(*renderer, projection, view, {1, 0, 0}));
        renderer->draw(Pipeline::Model, Topology::TriangleStrip, *back, model_uniforms(*renderer, projection, view, {0, 1, 0}));

        // Turned around, so culled
        const glm::dmat4 mirrored = glm::scale(view, glm::dvec3(-1.0, 1.0, 1.0));
        renderer->draw(Pipeline::Model, Topology::TriangleStrip, *front, model_uniforms(*renderer, projection, mirrored, {0, 0, 1}));
    });

    check_pixel(image, WIDTH/2, HEIGHT/2, RED);
    check_pixel(image, WIDTH/2 + WIDTH/4 - 2, HEIGHT/2, RED);
    check_pixel(image, WIDTH/2 + WIDTH/4 + 2, HEIGHT/2, GREEN);
    check_pixel(image, 2, 2, GREEN);
}


BOOST_DATA_TEST_CASE(test_textures, runtimes, runtime)
{
    const auto renderer = open(runtime);
    if (!renderer) return;

    // Two rows of two pixels
    const std::array<std::uint8_t, 4> glyphs = {255, 0, 0, 128};
    const auto alpha = renderer->create_texture(TextureFormat::R8, 2, 2, glyphs.data(), false);

    const std::array<float, 4> values = {std::exp(0.0f), std::exp(0.25f), std::exp(0.5f), std::exp(1.0f)};
    const auto map = renderer->create_texture(TextureFormat::R32F, 2, 2, values.data(), false);

    const std::vector<glm::vec2> texcoords = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};
    const auto image = draw(*renderer, [&](unsigned int)
    {
        const FlatUniforms text = {renderer->mvp(SCREEN, glm::dmat4(1.0)), {0, 1, 0, 1}};
        renderer->draw(Pipeline::Text, Topology::TriangleStrip, {rectangle(0, 0, 100, 100), texcoords}, text, alpha.get());

        std::vector<glm::vec3> corners;
        for (const auto& corner : rectangle(200, 100, 300, 200))
            corners.emplace_back(corner, 0.0f);
        const ColormapUniforms colormap = {renderer->mvp(SCREEN, glm::dmat4(1.0)), 0.0f, 1.0f};
        renderer->draw(Pipeline::Colormap, Topology::TriangleStrip, {corners, texcoords}, colormap, map.get());
    });

    // Row 0 is at texture coordinate 0, and corners are beyond the center of the pixels so not filtered
    check_pixel(image, 5, 5, GREEN);
    check_pixel(image, 95, 5, BLACK);
    check_pixel(image, 5, 95, BLACK);
    check_pixel(image, 95, 95, {0, 128, 0});

    check_pixel(image, 210, 110, BLACK);
    check_pixel(image, 290, 110, BLUE);
    check_pixel(image, 210, 190, {0, 255, 255});
    check_pixel(image, 290, 190, RED);
}


BOOST_DATA_TEST_CASE(test_mipmaps, runtimes, runtime)
{
    const auto renderer = open(runtime);
    if (!renderer) return;

    // Alternating black and white average to gray from far away
    std::vector<std::uint32_t> pixels;
    for (unsigned int i = 0; i < 256*256; i++)
        pixels.push_back((i + i/256) % 2 ? 0xffffffff : 0xff000000);
    const auto texture = renderer->create_texture(TextureFormat::RGBA8, 256, 256, pixels.data(), true);

    const std::vector<glm::vec3> positions = {{-0.05, 0.05, 0}, {-0.05, -0.05, 0}, {0.05, 0.05, 0}, {0.05, -0.05, 0}};
    const std::vector<glm::vec3> normals(4, glm::vec3(0, 0, 1));
    const std::vector<glm::vec2> texcoords = {{0, 0}, {0, 1}, {1, 0}, {1, 1}};
    const auto mesh = renderer->create_mesh(Pipeline::Model, {positions, normals, texcoords});

    const auto image = draw(*renderer, [&](unsigned int)
    {
        renderer->draw(Pipeline::Model, Topology::TriangleStrip, *mesh,
                       model_uniforms(*renderer, glm::dmat4(1.0), glm::dmat4(1.0), {1, 1, 1}), texture.get());
    });
    const Color center = pixel(image, WIDTH/2, HEIGHT/2);
    BOOST_CHECK_SMALL(center[0] - 127.5, 3.0);
}


BOOST_DATA_TEST_CASE(test_points_and_lines, runtimes, runtime)
{
    const auto renderer = open(runtime);
    if (!renderer) return;

    const auto image = draw(*renderer, [&](unsigned int)
    {
        const glm::mat4 mvp = renderer->mvp(SCREEN, glm::dmat4(1.0));
        renderer->draw(Pipeline::Stars, Topology::Points, {std::vector{glm::vec4(50, 50, 0, 1)}, std::vector{glm::vec4(1, 0, 0, 1)}},
                       StarUniforms{mvp});

        LineUniforms lines = {};
        lines.mvp       = mvp;
        lines.fog_start = 0.0f;
        lines.fog_end   = 4.0f;  // The distance is always 1 without perspective, so a quarter of the way
        renderer->draw(Pipeline::Lines, Topology::Lines, {std::vector{glm::vec3(100, 100.5, 0), glm::vec3(200, 100.5, 0)},
                                                          std::vector<glm::vec3>(2, glm::vec3(0, 1, 0))}, lines);
    });

    // Points are two pixels wide
    for (const auto& [x, y] : {std::pair(49u, 49u), std::pair(50u, 50u)})
        check_pixel(image, x, y, RED);
    for (const auto& [x, y] : {std::pair(48u, 49u), std::pair(51u, 50u)})
        check_pixel(image, x, y, BLACK);

    // Blending multiplies by alpha, which fog lowers as well
    check_pixel(image, 150, 100, {0, 143, 0});
    check_pixel(image, 150, 99, BLACK);
    check_pixel(image, 150, 101, BLACK);
}


BOOST_DATA_TEST_CASE(test_stereo, runtimes, runtime)
{
    const auto renderer = open(runtime);
    if (!renderer) return;

    const auto image = draw(*renderer, [&](unsigned int eye)
    {
        draw_rectangle(*renderer, rectangle(0, 0, WIDTH, HEIGHT/2.0f), eye == 0 ? glm::vec4(1, 0, 0, 1) : glm::vec4(0, 0, 1, 1));
    }, true);

    check_pixel(image, 100, HEIGHT/8, RED);
    check_pixel(image, 100, 3*HEIGHT/8, BLACK);
    check_pixel(image, 100, 5*HEIGHT/8, BLUE);
    check_pixel(image, 100, 7*HEIGHT/8, BLACK);
}


// Needs more memory than is set aside for a frame at first
BOOST_DATA_TEST_CASE(test_many_draws, runtimes, runtime)
{
    const auto renderer = open(runtime);
    if (!renderer) return;

    const auto image = draw(*renderer, [&](unsigned int)
    {
        for (unsigned int i = 0; i < 6000; i++)
        {
            const auto x = static_cast<float>(i % WIDTH), y = static_cast<float>(i/WIDTH);
            draw_rectangle(*renderer, rectangle(x, y, x + 1, y + 1), {i % 2, 1 - i % 2, 0, 1});
        }

        std::vector<glm::vec2> large(400000, glm::vec2(0, 0));
        for (const auto& corner : rectangle(100, 100, 200, 200))
            large.push_back(corner);
        draw_rectangle(*renderer, large, {0, 0, 1, 1});
    });

    for (const unsigned int i : {0u, 1u, 2500u, 2501u, 5998u, 5999u})
        check_pixel(image, i % WIDTH, i/WIDTH, i % 2 ? RED : GREEN);
    check_pixel(image, 150, 150, BLUE);
}


// Things may outlive the renderer, and be replaced while drawing
BOOST_DATA_TEST_CASE(test_lifetimes, runtimes, runtime)
{
    std::unique_ptr<Mesh> mesh;
    std::unique_ptr<Texture> texture;
    {
        const auto renderer = open(runtime);
        if (!renderer) return;

        const std::uint32_t pixel = 0xff0000ff;  // Red
        const auto image = draw(*renderer, [&](unsigned int)
        {
            const std::vector<glm::vec3> positions = {{-1, 1, 0}, {-1, -1, 0}, {1, 1, 0}, {1, -1, 0}};
            mesh = renderer->create_mesh(Pipeline::Model, {positions, std::vector<glm::vec3>(4, glm::vec3(0, 0, 1)),
                                                           std::vector<glm::vec2>(4, glm::vec2(0, 0))});
            texture = renderer->create_texture(TextureFormat::RGBA8, 1, 1, &pixel, false);
            renderer->draw(Pipeline::Model, Topology::TriangleStrip, *mesh,
                           model_uniforms(*renderer, glm::dmat4(1.0), glm::dmat4(1.0), {1, 1, 1}), texture.get());
        });
        check_pixel(image, 100, 100, RED);

        BOOST_CHECK_THROW(static_cast<void>(renderer->create_mesh(Pipeline::Model, {std::vector<glm::vec3>(4)})), std::invalid_argument);
    }
}


BOOST_AUTO_TEST_CASE(test_names)
{
    for (const auto runtime : {GraphicsRuntime::OpenGL, GraphicsRuntime::Vulkan})
        BOOST_CHECK(graphics_runtime_from_string(to_string(runtime)) == runtime);
    BOOST_CHECK_THROW(static_cast<void>(graphics_runtime_from_string("direct3d")), std::invalid_argument);
}
