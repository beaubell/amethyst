#include "gravpotential.h"
#include "../global.h"

#include "glm/gtc/matrix_transform.hpp"

#include <boost/lexical_cast.hpp>
#include <chrono>
#include <vector>

#include "SDL3/SDL_scancode.h"

namespace amethyst::client {

using boost::lexical_cast;

static constexpr double        PLANE_SIZE = 1.5e12;  // From the center to an edge
static constexpr std::uint32_t SAMPLES    = 1024;    // Along each side of a square

GravPotential::GravPotential(Amethyst_GL &amgl)
: _amgl(amgl),
  _scon_update( _amgl.input->sig_kb[SDL_SCANCODE_Z].connect( [this](){ update(); } )),  // Setup Keyboard Shortcuts
  _scon_toggle( _amgl.input->sig_kb[SDL_SCANCODE_X].connect( [this](){ render_toggle(); } )),
  _scon_inc_max( _amgl.input->sig_kb[SDL_SCANCODE_W].connect( [this](){ inc_max(); } )),
  _scon_dec_max( _amgl.input->sig_kb[SDL_SCANCODE_S].connect( [this](){ dec_max(); } )),
  _scon_inc_min( _amgl.input->sig_kb[SDL_SCANCODE_Q].connect( [this](){ inc_min(); } )),
  _scon_dec_min( _amgl.input->sig_kb[SDL_SCANCODE_A].connect( [this](){ dec_min(); } )),
  _scon_inc_scaler( _amgl.input->sig_kb[SDL_SCANCODE_E].connect( [this](){ inc_scaler(); } )),
  _scon_dec_scaler( _amgl.input->sig_kb[SDL_SCANCODE_D].connect( [this](){ dec_scaler(); } )),
  _scon_render( _amgl.sig_render_scene.connect( [this](const auto& ref, const auto& matrii){ render(ref, matrii); } )),  // Add to Render List
  _center(0.0),
  _visible(false),
  _shader_min(20.0f),
  _shader_max(29.0f),
  _shader_scaler(0.01f)
{
}

GravPotential::Level
GravPotential::create_level(lib::ComputeBackend& compute, const glm::dvec2& center, double size, double hole) const
{
    // The first row of samples runs from corner 0 to corner 1
    const lib::PotentialPlane plane = {
        .corners = {lib::Cartesian_Vector(center.x + size, center.y + size, 0.0),
                    lib::Cartesian_Vector(center.x - size, center.y + size, 0.0),
                    lib::Cartesian_Vector(center.x - size, center.y - size, 0.0),
                    lib::Cartesian_Vector(center.x + size, center.y - size, 0.0)},
        .width  = SAMPLES,
        .height = SAMPLES};

    std::vector<float> potential(static_cast<std::size_t>(SAMPLES)*SAMPLES);
    compute.potential(plane, potential);

    std::vector<glm::vec3> positions;
    std::vector<glm::vec2> texcoords;
    const auto add_rectangle = [&](const glm::dvec2& min, const glm::dvec2& max)
    {
        for (const glm::dvec2 corner : {glm::dvec2(0, 0), glm::dvec2(1, 0), glm::dvec2(0, 1),
                                        glm::dvec2(1, 0), glm::dvec2(1, 1), glm::dvec2(0, 1)})
        {
            const glm::dvec2 position = glm::mix(min, max, corner);
            positions.emplace_back(position - _center, 0.0);
            texcoords.emplace_back((center + size - position)/(2.0*size));
        }
    };

    const glm::dvec2 outer_min = center - size,  outer_max = center + size;
    const glm::dvec2 inner_min = _center - hole, inner_max = _center + hole;
    if (hole > 0.0)
    {
        add_rectangle(outer_min, {outer_max.x, inner_min.y});
        add_rectangle({outer_min.x, inner_max.y}, outer_max);
        add_rectangle({outer_min.x, inner_min.y}, {inner_min.x, inner_max.y});
        add_rectangle({inner_max.x, inner_min.y}, {outer_max.x, inner_max.y});
    }
    else
        add_rectangle(outer_min, outer_max);

    return {Global.renderer->create_mesh(Pipeline::Colormap, {positions, texcoords}),
            Global.renderer->create_texture(TextureFormat::R32F, SAMPLES, SAMPLES, potential.data(), false)};
}

void GravPotential::update()
{
    lib::ComputeBackend* compute = Global.universe.compute();
    if (!compute)
    {
        Global.log.add("The potential plane needs a compute runtime, but none could be started.");
        return;
    }

    // Each square is a quarter the size of the previous one, until it's about as large as what the camera sees
    const double distance = _amgl.get_scene().get_camera().getDistance();
    std::vector<double> sizes = {PLANE_SIZE};
    while (sizes.back() > 2.0*distance)
        sizes.push_back(sizes.back()/4.0);

    Global.log.add("Generating pot plane ( " + lexical_cast<std::string>(sizes.size()) + " x " + lexical_cast<std::string>(SAMPLES) + " x " + lexical_cast<std::string>(SAMPLES) + " )  (" + lexical_cast<std::string>(Global.universe.object_count()) + " Objects)");

    try
    {
        const auto start = std::chrono::steady_clock::now();

        // Everything has to fit in the largest square
        const double limit = (sizes.size() > 1) ? PLANE_SIZE - sizes[1] : 0.0;
        const lib::Cartesian_Vector& viewed = Global.obj_view->location;

        _levels.clear();
        _center = glm::clamp(glm::dvec2(viewed.x, viewed.y), -limit, limit);
        for (std::size_t i = 0; i < sizes.size(); i++)
            _levels.push_back(create_level(*compute, (i == 0) ? glm::dvec2(0.0) : _center, sizes[i],
                                           (i + 1 < sizes.size()) ? sizes[i + 1] : 0.0));
        _visible = true;

        const std::chrono::duration<float> elapsed = std::chrono::steady_clock::now() - start;
        Global.log.add("Finished. Elapsed: " + lexical_cast<std::string>(elapsed.count()) + " (s)");
    }
    catch (const std::exception& e)
    {
        _levels.clear();
        Global.log.add(std::string("Generating the potential plane failed: ") + e.what());
    }
}

void GravPotential::render_toggle()
{
    _visible = !_visible;
}

void GravPotential::render(const lib::Cartesian_Vector& reference, const PVMatrix& matrii)
{
    if (!_visible)
        return;

    const glm::dmat4 m_view = glm::translate(matrii.view, glm::dvec3(_center.x - reference.x, _center.y - reference.y, -reference.z));

    ColormapUniforms uniforms;
    uniforms.mvp      = Global.renderer->mvp(matrii.proj, m_view);
    uniforms.data_min = _shader_min;
    uniforms.data_max = _shader_max;
    for (const auto& level : _levels)
        Global.renderer->draw(Pipeline::Colormap, Topology::Triangles, *level.mesh, uniforms, level.texture.get());
}


void GravPotential::set_min(float bound)
{
    _shader_min = bound;
    Global.log.add("Potential plane lower bound: " + lexical_cast<std::string>(bound));
}

void GravPotential::inc_min()
{
  set_min(_shader_min + _shader_scaler);
}
void GravPotential::dec_min()
{
  set_min(_shader_min - _shader_scaler);
}

void GravPotential::set_max(float bound)
{
    _shader_max = bound;
    Global.log.add("Potential plane upper bound: " + lexical_cast<std::string>(bound));
}

void GravPotential::inc_max()
{
  set_max(_shader_max + _shader_scaler);
}
void GravPotential::dec_max()
{
  set_max(_shader_max - _shader_scaler);
}

void GravPotential::inc_scaler()
{
   _shader_scaler *= 10.0f;
}

void GravPotential::dec_scaler()
{
   _shader_scaler /= 10.0f;
}


} // namespace amethyst::client
