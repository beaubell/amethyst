/***********************************************************************
 Amethyst-GL
  - Heads up display function definitions

 Authors (c):
 2006-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "hud.h"
#include "font.h"
#include "global.h"
#include "hud_radial.h"
#include "hud_orbit.h"
#include "hud_objectnames.h"

#include <memory>

namespace amethyst::client {

static std::unique_ptr<Font>           hudfont;
static std::unique_ptr<HUDRadial>      hudradial;
static std::unique_ptr<HUDOrbit>       hudorbit;
static std::unique_ptr<HUDObjectNames> hudobjlabels;

void hud_setup(void)
{
    hudfont = std::make_unique<Font>(*Global.renderer, Global.dir_fonts + "/spacefri.ttf", 13);
    hudradial = std::make_unique<HUDRadial>();
    hudorbit = std::make_unique<HUDOrbit>();
    hudobjlabels = std::make_unique<HUDObjectNames>(*hudfont);
}

void hud_shutdown(void)
{
    hudobjlabels.reset();
    hudorbit.reset();
    hudradial.reset();
    hudfont.reset();
}

void hud_render(const Camera& camera, const Eye eye)
{
    // Radials from Sun Indicating Day/Month/Year
    if (hudradial)
        hudradial->render(camera, eye);

    // Orbit Indication for Earth around Sun and Moon around Earth
    if (hudorbit)
        hudorbit->render(camera, eye);

    if (hudobjlabels)
    {
        hudobjlabels->update();
        hudobjlabels->render(camera, eye);
    }
}

} // namespace amethyst::client
