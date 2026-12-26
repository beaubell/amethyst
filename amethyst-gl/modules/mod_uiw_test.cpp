/***********************************************************************
 Amethyst-GL
  - UI Test Module implementations

 Authors (c):
 2008-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "../amethyst-gl.h"
#include "../global.h"
#include "../ui_textbox.h"

#include <iostream>
#include <boost/lexical_cast.hpp>
#include "glm/gtc/matrix_transform.hpp"

#ifdef WIN32
#include "windows.h"
#endif

namespace amethyst::client::module {

using boost::lexical_cast;
  
/// Module Static Objects
static const std::string module_name = "uiw_test";
static const std::string module_version = "0.0.1";

static UI_Window_ptr window;
static bool          module_active = false;

static Amethyst_GL*            agl = NULL;


/// UI_Window class derivative
class UIW_Test : public UI_Window
{
   public:
    UIW_Test(UI &ui);
    ~UIW_Test() override;
    void render(const TransMatrix& proj, const TransMatrix& window) override;

   private:
};

UIW_Test::UIW_Test(UI &ui)
    : UI_Window(ui, std::string("Test"))
{
    std::cout << "UI_Window_Test Object Created..." << std::endl;
}

UIW_Test::~UIW_Test()
{
    std::cout << "UI_Window_Test Object Destroyed..." << std::endl;
}


void UIW_Test::render(const TransMatrix& proj, const TransMatrix& window)
{
    FlatUniforms uniforms;
    uniforms.mvp = Global.renderer->mvp(proj, window);
    uniforms.color = Color(1.0f, 1.0f, 1.0f, 1.0f);

    for (const float size : {100.0f, 200.0f, 300.0f, 400.0f, 500.0f, 750.0f, 1000.0f})
    {
        const std::vector<glm::vec2> frame = {{size, size}, {-size, size}, {-size, -size}, {size, -size}, {size, size}};
        Global.renderer->draw(Pipeline::Flat, Topology::LineStrip, {frame}, uniforms);
    }

    UI_TextBox label(font);
    for (int i = 1; i < 6; i++)
    {
        label.setText("x:" + lexical_cast<std::string>(i*100));
        label.render(proj, glm::translate(window, glm::vec3(static_cast<float>(i)*100.0f, 0.0f, 0.0f)));

        label.setText("y:" + lexical_cast<std::string>(i*100));
        label.render(proj, glm::translate(window, glm::vec3(0.0f, static_cast<float>(i)*100.0f, 0.0f)));
    }
}

} // namespace amethyst::client::module

using namespace amethyst;
using namespace amethyst::client;
using namespace amethyst::client::module;

/// Windows Specific Module Initiators
void init(void);
void fini(void);

#ifdef WIN32
BOOL WINAPI DllMain(HINSTANCE hinstDLL, DWORD fdwReason, LPVOID lpvReserved)
{
    if (fdwReason == DLL_PROCESS_ATTACH)
    {
        amethyst::client::module::init();
        return true;
    }

    if (fdwReason == DLL_PROCESS_DETACH)
    {
        amethyst::client::module::fini();
        return true;
    }

    return false;
}
#else
void __attribute__ ((constructor)) init(void);
void __attribute__ ((destructor)) fini(void);
#endif

/// Main Initiators
void init(void)
{
    //std::string log = "Module: " + module_name + " Initializing...";
    //Global.log.add(log);

    //module = Module_ptr(new Module(module_name));

    //module->reg_start(&start);
    //module->reg_stop(&stop);

    //module_manager.reg(module);
}


void fini(void)
{
    //std::cout << "Module s: " << module_name << " Shutting Down..." << std::endl;
    // FIXME: module_name gets corrupted at this point...  Need to figure out why...

    std::cout << "Module Shutting Down..." << std::endl;
}

/// Module Entry Points
extern "C" bool mod_start(Amethyst_GL &agl_temp)
{
    std::cout << "Module: " << module_name << " Activating..." << std::endl;

    if (module_active == false)
    {
        agl = &agl_temp;

        window = std::make_shared<UIW_Test>(agl->ui);
        agl->ui.add(window);

        module_active = true;
        return true;
    }

    std::cout << "Module Error: " << module_name << " Already Activated!" << std::endl;
    return false;
}

extern "C" bool mod_stop()
{
    std::cout << "Module: " << module_name << " Deactivating..." << std::endl;

    if(module_active == true)
    {
        assert(agl != NULL);
        agl->ui.remove(window);
        window.reset();

        module_active = false;
        return true;
    }

    std::cout << "Module Error: " << module_name << " Already Deactivated!" << std::endl;
    return false;
}

extern "C" const std::string& mod_get_name()
{
    return module_name;
}

extern "C" const std::string& mod_get_version()
{
    return module_version;
}

extern "C" bool mod_is_active()
{
    return module_active;
}
