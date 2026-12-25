#include "ui_textbox.h"
#include "global.h"

namespace amethyst {
namespace client {

UI_TextBox::UI_TextBox(const Font &font)
 :UI_Widget(),
  _font(font)
{
}

UI_TextBox::~UI_TextBox()
{
}

void UI_TextBox::render(const TransMatrix& m_proj, const TransMatrix& m_view)
{
    FlatUniforms uniforms;
    uniforms.mvp   = Global.renderer->mvp(m_proj, m_view);
    uniforms.color = Color(1.0f, 1.0f, 1.0f, 1.0f);

    Global.renderer->draw(Pipeline::Text, Topology::Triangles, {_geometry.positions, _geometry.texcoords}, uniforms, _font.texture());
}

void UI_TextBox::update()
{
}

void UI_TextBox::setText(const std::string& newtext)
{
    if (newtext == _text)
        return;

    _text = newtext;
    _geometry = _font.layout(_text);
}


} // namespace client
} // namespace amethyst
