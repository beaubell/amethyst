#pragma once

/***********************************************************************
 Amethyst-GL
  - HUD Orbit Class declarations

 Authors (c):
 2016-2016 Beau V.C. Bellamy (beau@bellamy.beau@gmail.com)
 ***********************************************************************/

#include "hud_widget.h"
#include "renderer.h"

namespace amethyst {
namespace client {


class HUDOrbit : public HUDWidget
{
  public:
    HUDOrbit();
    virtual ~HUDOrbit();
    virtual void render(const Camera& camera, const Eye eye = Eye::MONO);
    virtual void update(){};

  private:
    std::unique_ptr<Mesh> earth_;
    std::unique_ptr<Mesh> moon_;
};


} // namespace lib
} // namespace amethyst
