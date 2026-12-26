#ifndef AMETHYST_UI_TEXTBOX_H
#define AMETHYST_UI_TEXTBOX_H

#include "ui_widget.h"
#include "font.h"
#include "lib/types.h"

namespace amethyst {
namespace client {

class UI_TextBox : public UI_Widget
{
  public:
    typedef std::shared_ptr<UI_TextBox> sptr;
    explicit UI_TextBox(const Font &font);
    ~UI_TextBox() override;

    void render(const TransMatrix& proj, const TransMatrix& mat) override;
    void update() override;

    void setText(const std::string& text);

    std::string _text;

  private:
    const Font &_font;
    TextGeometry _geometry;
};

} // namespace client
} // namespace amethyst

#endif // UI_WIDGET_H
