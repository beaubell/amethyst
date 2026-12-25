#pragma once
/***********************************************************************
 Amethyst-GL
  - HUD Object Labels Class declarations

 Authors (c):
 2016-2020 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "hud_widget.h"

#include "lib/object.h"
#include "ui_textbox.h"

#include <tuple>
#include <forward_list>

namespace amethyst {
namespace client {


class HUDObjectNames : public HUDWidget
{
  public:
    typedef std::tuple<lib::Object::wptr, UI_TextBox::sptr> ObjectLabel;

    explicit HUDObjectNames(const Font &font);
    virtual ~HUDObjectNames(){};
    virtual void render(const Camera& camera, const Eye eye = Eye::MONO);
    virtual void update();

  private:
    const Font &font_;
    std::forward_list<ObjectLabel> objectlabels_;
};


} // namespace lib
} // namespace amethyst
