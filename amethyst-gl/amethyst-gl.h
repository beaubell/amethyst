#pragma once
/***********************************************************************
 Amethyst-GL
  - Main class declarations declarations

 Authors (c):
 2008-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

namespace amethyst::client {

  class Amethyst_GL;
}

#include "lib/manifest.h"
#include "net.h"
#include "ui.h"
#include "input.h"
#include "renderer.h"
#include "scene.h"

#include "yaml-cpp/node/node.h"

#include <boost/thread.hpp>
#include <boost/signals2.hpp>

namespace amethyst::client
{

class Amethyst_GL
{
  public:
    using RenderFunc = void (const lib::Cartesian_Vector& reference, const PVMatrix& matrii);

    explicit Amethyst_GL(const std::string &path_root);
    virtual ~Amethyst_GL();

    void main_loop(void);
    void render   (Screenshot* screenshot = nullptr);
    void resize   (unsigned int width, unsigned int height);

    UI        ui;
    Input    *const input;

    typedef boost::signals2::signal<RenderFunc> Signal_render;
    Signal_render sig_render_scene;

    void pause_toggle();
    void ui_toggle();
    void hud_toggle();
    void fullscn_toggle();
    void stereo_toggle();
    void simint_inc();
    void simint_dec();
    void stride_inc();
    void stride_dec();
    void state_save();
    void state_recall();
    void configure(YAML::Node& config);

    Scene& get_scene();
    const Scene& get_scene() const;

    double time_scalar;


   private:
    lib::FileManifest manifest_;
    Server_Connection connection;

    boost::thread *net_thread;
    void start_net();

    //Universe universe;
    bool paused;
    unsigned int  stride;
    double simulation_interval;

    bool show_ui;
    bool show_hud;
    bool fullscreen;
    bool stereo;

    Scene scene_;
};

} // namespace amethyst::client
