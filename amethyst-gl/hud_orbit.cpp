/***********************************************************************
 Amethyst-GL
  - HUD Orbit Class implementations

 Authors (c):
 2016-2016 Beau V.C. Bellamy (beau@bellamy.beau@gmail.com)
 ***********************************************************************/

#include "hud_orbit.h"
#include "global.h"
#include "lib/physics.h"
#include "lib/utility.h"

#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"

namespace amethyst {
namespace client {

static std::unique_ptr<Mesh> create_circle(const double radius)
{
  const unsigned int points = 1001;
  const double radial_angle = 2.0*M_PI/static_cast<double>(points-1);

  std::vector<glm::vec3> orbit;
  for(unsigned int i = 0; i < points; i++)
    orbit.emplace_back(cos(static_cast<double>(i)*radial_angle)*radius,
                       sin(static_cast<double>(i)*radial_angle)*radius,
                       0.0);

  // Bright enough to only fade out from far away
  const std::vector<glm::vec3> colors(points, glm::vec3(255.0f, 255.0f, 255.0f));

  return Global.renderer->create_mesh(Pipeline::Lines, {orbit, colors});
}

HUDOrbit::HUDOrbit()
{
  const double massratio = 3.0035191795284299e-06;
  const double semi = 149.598e9;

  earth_ = create_circle(semi * (1 - massratio));
  moon_  = create_circle(384.400e6);
}

HUDOrbit::~HUDOrbit()
{
}

void HUDOrbit::render(const Camera& camera, const Eye eye)
{
  const PVMatrix pvm = camera.getMatrii(eye);

  // Draw a circle around the named object
  const auto render_around = [&](const char* name, const Mesh& circle)
  {
    lib::Object::sptr center = Global.universe.object_find(name);
    if (!center)
      return;

    const lib::Cartesian_Vector temp = center->location - Global.obj_view->location;
    const glm::dmat4 m_view = glm::translate(pvm.view, glm::dvec3(temp.x, temp.y, temp.z));

    LineUniforms uniforms;
    uniforms.mvp       = Global.renderer->mvp(pvm.proj, m_view);
    uniforms.fog_color  = Color(0.0f, 0.0f, 0.0f, 0.0f);
    uniforms.fog_start  = 10.0f;
    uniforms.fog_end    = static_cast<float>(camera.getDistance()*10.0);
    Global.renderer->draw(Pipeline::Lines, Topology::LineStrip, circle, uniforms);
  };

  render_around("Sol", *earth_);
  render_around("Earth", *moon_);
}

} // namespace lib
} // namespace amethyst
