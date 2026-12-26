#pragma once

/***********************************************************************
 Amethyst-GL
  - HUD Radial Class declarations

 Authors (c):
 2016-2016 Beau V.C. Bellamy (beau@bellamy.beau@gmail.com)
 ***********************************************************************/

#include "hud_widget.h"
#include "renderer.h"

namespace amethyst {
namespace client {


class HUDRadial : public HUDWidget
{
  public:
    HUDRadial();
    virtual ~HUDRadial();
    virtual void render(const Camera& camera, const Eye eye = Eye::MONO);
    virtual void update(){};

  private:
    std::unique_ptr<Mesh> lines_;
};


} // namespace lib
} // namespace amethyst
