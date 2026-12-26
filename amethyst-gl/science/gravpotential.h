#ifndef GRAVPOTENTIAL_H
#define GRAVPOTENTIAL_H

#include "../amethyst-gl.h"
#include "../renderer.h"

#include "lib/compute.h"

#include <boost/signals2.hpp>

#include <memory>
#include <vector>

namespace amethyst::client {

/// Shows the gravitational potential in the plane of the solar system.
///
/// It's sampled on nested squares, with more detail towards the viewed object to suit the camera distance.
///
/// Z: calculate it for the current positions and camera
/// X: show or hide it
/// W/S, Q/A: raise or lower the upper and lower bound of the color scale
/// E/D: change the bounds in larger or smaller steps
class GravPotential
{
public:
    explicit GravPotential(Amethyst_GL &agl);

    void update();
    void render(const lib::Cartesian_Vector& reference, const PVMatrix& matrii);
    void render_toggle();

    // Bounds of the color scale, as the natural logarithm of the potential in J/kg
    void set_min(float bound);
    float get_min() const { return _shader_min; }
    void inc_min();
    void dec_min();

    void set_max(float bound);
    float get_max() const { return _shader_max; }
    void inc_max();
    void dec_max();

    float get_scaler() const { return _shader_scaler; }
    void inc_scaler();
    void dec_scaler();

private:
    /// A square around the viewed object, with a hole for the next one
    struct Level
    {
        std::unique_ptr<Mesh>    mesh;
        std::unique_ptr<Texture> texture;
    };

    auto create_level(lib::ComputeBackend& compute, const glm::dvec2& center, double size, double hole) const -> Level;

    Amethyst_GL &_amgl;

    boost::signals2::scoped_connection _scon_update;
    boost::signals2::scoped_connection _scon_toggle;
    boost::signals2::scoped_connection _scon_inc_max;
    boost::signals2::scoped_connection _scon_dec_max;
    boost::signals2::scoped_connection _scon_inc_min;
    boost::signals2::scoped_connection _scon_dec_min;
    boost::signals2::scoped_connection _scon_inc_scaler;
    boost::signals2::scoped_connection _scon_dec_scaler;
    boost::signals2::scoped_connection _scon_render;

    std::vector<Level> _levels;  // Empty until the first update
    glm::dvec2         _center;  // Vertices are relative to this
    bool  _visible;
    float _shader_min;
    float _shader_max;
    float _shader_scaler;
};

} // namespace amethyst::client

#endif // GRAVPOTENTIAL_H
