#ifndef AMETHYST_CLIENT_UI_H
#define AMETHYST_CLIENT_UI_H

/***********************************************************************
 Amethyst-GL
  - OpenGL UI declarations

 Authors (c):
 2008-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "ui_widget.h"
#include "font.h"
#include "glm/glm.hpp"
#include "ui_textbox.h"

#include <string>
#include <set>

#include <memory>

namespace amethyst {
namespace client {

class UI_Window;
typedef std::shared_ptr<UI_Window> UI_Window_ptr;

class UI
{
   public:
    UI(const std::string &font);
    virtual ~UI();

    void add(UI_Window_ptr);
    void remove(UI_Window_ptr);

    // Render UI
    virtual void render(void);
    virtual void update();

    // Focus functions
    virtual bool check_focus(unsigned short x, unsigned short y, unsigned short but); // Uint16
    //virtual bool is_focused() = 0;

    const Font &get_font() const;

   private:
    Font font_;
    std::set<UI_Window_ptr> windows_;

};


class UI_Window : public UI_Object
{
   public:
    typedef std::shared_ptr<UI_Window> sptr;
    typedef std::weak_ptr<UI_Window>   wptr;

    UI_Window(UI &ui, const std::string &title);
    ~UI_Window() override;

    virtual void resize(const glm::vec2 &newsize);
    void render(const TransMatrix& proj, const TransMatrix& window) override;
    void update() override;
    bool check_focus(unsigned short x, unsigned short y, unsigned short but);

    virtual void addWidget(UI_Widget::sptr newwidget);
    virtual void delWidget(UI_Widget::sptr newwidget);
    virtual void clearWidgets();

    bool resizable;
    bool focused;
    bool framed;
    std::string title;

   protected:
    const Font &font;
    glm::vec2 _size;

    // Window Widget List
    std::set<UI_Widget::sptr> _widgets;

    UI_TextBox _titlewidget;
};

} // namespace client
} // namespace amethyst


#endif // AMETHYST_CLIENT_UI_H
