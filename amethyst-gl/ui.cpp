/***********************************************************************
 Amethyst-GL
  - OpenGL UI implementations

 Authors (c):
 2008-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "ui.h"
#include "global.h"

#include <iostream>
#include <functional>
#include <cmath>

#include "glm/gtc/matrix_transform.hpp"

using namespace std::placeholders;

namespace amethyst::client {


UI::UI(const std::string &fontfile)
 : font_(*Global.renderer, Global.dir_fonts + fontfile, 13)
{
}

UI::~UI() = default;

void UI::render(void)
{

    float y = Global.screen_y; 
    float x = Global.screen_x;

    //glm::mat4 m_proj = glm::ortho(0.0f, static_cast<float>(w_win), 0.0f, static_cast<float>(h_win));
    //glm::mat4 m_proj = glm::ortho(-2e2f, 2e3f, -2e2f, 2e3f);
    glm::mat4 m_proj = glm::ortho(-1.0f, x, y, -1.0f);
    glm::mat4 m_identity(1.0);

    /// Render each window
    for(auto windowit = windows_.begin(); windowit != windows_.end(); windowit++)
    {
        if ((*windowit)->isVisible())
	{
	    glm::vec2 window_position((*windowit)->getPosition());
	    
	    // Check for negative position.  Wrap if so.
	    window_position.x = (window_position.x < 0.0f)?(x+window_position.x):window_position.x;
	    window_position.y = (window_position.y < 0.0f)?(y+window_position.y):window_position.y;
	    
	    glm::mat4 m_windowpos = glm::translate(m_identity, glm::vec3(window_position, 0.0f));
	    (*windowit)->render(m_proj, m_windowpos);  
	}
    }
}

void UI::update()
{
    /// Update each window
    std::for_each(windows_.begin(), windows_.end(),
       std::bind(&UI_Window::update, _1));
}

bool UI::check_focus(unsigned short x, unsigned short y, unsigned short but)
{
    // Check each window to see if mouse is within it's bounds

    // Convert mouse coords to gl-coords
    y = Global.screen_y - y;

    // Else UI doesn't have focus.
    std::string log = "D: Mouse Click (" + std::to_string(but) + ") <" + std::to_string(x) + "," + std::to_string(y) + "";
    //log += " Converted   (" + lexical_cast<std::string>(posX) + "," + lexical_cast<std::string>(posY) + "," + lexical_cast<std::string>(posZ) +")";

    //Global.log.add(log);

    return false;
}

const Font& UI::get_font() const
{
    return font_;
}

void UI::add(UI_Window_ptr window)
{
    windows_.insert(window);
}

void UI::remove(UI_Window_ptr window)
{
    windows_.erase(window);
}

UI_Window::UI_Window(UI &ui, const std::string &newtitle)
    : resizable(true),
      focused(false),
      framed(true),
      title(newtitle),
      font(ui.get_font()),
      _titlewidget(font)
{
    resize(glm::vec2(100.0f, 100.0f));

    std::string entry = "Window created \"" + newtitle + "\" : size " + std::to_string(_size.x) + " x " + std::to_string(_size.y);
    Global.log.add(entry);

    // Prepare title text
    _titlewidget.setText(newtitle);

}

UI_Window::~UI_Window()
{
}

void UI_Window::resize(const glm::vec2 &newsize)
{
     _size = newsize;
}

void UI_Window::render(const TransMatrix& m_proj, const TransMatrix& m_window)
{
    glm::vec2 frameoffset(0.0f, 0.0f);

    if (framed)
    {
        FlatUniforms uniforms;
        uniforms.mvp = Global.renderer->mvp(m_proj, m_window);

        const glm::vec2 top_left(0.0f, 0.0f);
        const glm::vec2 top_right(_size.x, 0.0f);
        const glm::vec2 bottom_left(0.0f, _size.y);
        const glm::vec2 bottom_right(_size.x, _size.y);

        //Draw Background
        uniforms.color = Color(0.0f, 0.1f, 0.0f, 0.5f);
        Global.renderer->draw(Pipeline::Flat, Topology::TriangleStrip,
                              {std::vector{top_left, bottom_left, top_right, bottom_right}}, uniforms);

        //Draw Window Frame
        uniforms.color = Color(1.0f, 1.0f, 1.0f, 1.0f);
        Global.renderer->draw(Pipeline::Flat, Topology::LineStrip,
                              {std::vector{top_left, top_right, bottom_right, bottom_left, top_left}}, uniforms);

        //Draw Title
        glm::mat4 m_titlepos = glm::translate(m_window, glm::vec3(1.0f, 1.0f, 0.0f));
        _titlewidget.render(m_proj, m_titlepos);
	
	//Set Frame Offset due to title
	frameoffset = glm::vec2(1.0f, 15.0f);
    }
	
    //Widget Refence
    glm::mat4 m_widgetref = glm::translate(m_window, glm::vec3(frameoffset, 0.0f));

    //Render Widgets
    for(auto widit = _widgets.begin(); widit != _widgets.end(); widit++)
    {
        if ((*widit)->isVisible())
	{
	    glm::mat4 m_widgetpos = glm::translate(m_widgetref, glm::vec3((*widit)->getPosition(), 0.0f));
	    (*widit)->render(m_proj, m_widgetpos);  
	}
    }
}

void UI_Window::update()
{

}

bool UI_Window::check_focus( unsigned short x, unsigned short y, unsigned short but)
{
  /* FIXME
   if ((x > position_x) && 
       (x < (position_x + size_x)) &&
       (y > position_y) &&
       (y < (position_y + size_y)) )
      return true;
   */
   return false;
}

void UI_Window::addWidget(UI_Widget::sptr newwidget)
{ 
    _widgets.insert(newwidget);
}

void UI_Window::delWidget(UI_Widget::sptr byewidget)
{
    _widgets.erase(byewidget);
}

void UI_Window::clearWidgets()
{
    _widgets.clear();
}

} // namespace amethyst::client
