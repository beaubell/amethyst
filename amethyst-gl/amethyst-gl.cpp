/***********************************************************************
 Amethyst-GL
  - Starup / Main Loop Functions

 Authors (c):
 2006-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/


#ifdef HAVE_CONFIG_H
#include <config.h>
#endif

#include "amethyst-gl.h"
#include "debug.h"
#include "global.h"
#include "joystick.h"
#include "net.h"
#include "model.h"
#include "module.h"
#include "stars.h"
#include "thread.h"
#include "scene.h"
#include "timer.h"
#include "hud.h"
#include "lib/physics.h"

#include "input.h"

#include "yaml-cpp/yaml.h"

#include <string>
#include <boost/lexical_cast.hpp>
#include <iostream>

#include <SDL3/SDL_timer.h>

#define TICK_INTERVAL    10

namespace amethyst
{
namespace client
{


Amethyst_GL::Amethyst_GL(const std::string &path_root)
  : ui("/spacefri.ttf"), //FIXME make not static
    input(new Input(*this)),
    time_scalar(100000.0f),
    manifest_(),
    connection(manifest_),
    paused(true),
    stride(100),
    simulation_interval(200),
    show_ui(true),
    show_hud(true),
    fullscreen(false),
    stereo(false),
    scene_()
{

  /// DONT QUITE START THE NETWORK THREAD JUST YET
  //connection.start("127.0.0.1", "23232", "beau", "test");
  //net_thread = new boost::thread(boost::bind(&amethyst_gl::start_net, this));

  /// Create and add FPS widget to UI.
  //UI_Window_ptr win_fps(new UIW_FPS(ui));
  //ui.add(win_fps);

  /// Load Test UI modules and start it
  //if (module_manager.load("uiw_test"))
  //    module_manager.start("uiw_test", *this);

  if  (module_manager.load("uiw_fps"))
      module_manager.start("uiw_fps", *this);

  if  (module_manager.load("uiw_log"))
      module_manager.start("uiw_log", *this);

  if  (module_manager.load("uiw_shipstats"))
      module_manager.start("uiw_shipstats", *this);

  hud_setup();

  /// Setup Keyboard Shortcuts
  // Integration Control
  input->sig_kb[SDL_SCANCODE_SPACE].connect(bind(&Amethyst_GL::pause_toggle,this));
  input->sig_kb[SDL_SCANCODE_G].connect(bind(&Universe::toggle_gravity, &Global.universe));
  input->sig_kb[SDL_SCANCODE_4].connect(bind(&Universe::toggle_4thorder, &Global.universe));
  input->sig_kb[SDL_SCANCODE_EQUALS].connect(bind(&Amethyst_GL::simint_inc,this));
  input->sig_kb[SDL_SCANCODE_MINUS].connect(bind(&Amethyst_GL::simint_dec,this));
  input->sig_kb[SDL_SCANCODE_RIGHTBRACKET].connect(bind(&Amethyst_GL::stride_inc,this));
  input->sig_kb[SDL_SCANCODE_LEFTBRACKET].connect(bind(&Amethyst_GL::stride_dec,this));

  // Targeting Control
  input->sig_kb[SDL_SCANCODE_N].connect(bind(&Scene::control_ship_next,&scene_));
  input->sig_kb[SDL_SCANCODE_B].connect(bind(&Scene::select_object_next,&scene_));
  input->sig_kb[SDL_SCANCODE_T].connect(bind(&Scene::target_object_next,&scene_));
  input->sig_kb[SDL_SCANCODE_P].connect(bind(&Scene::toYAMLFile,&scene_,std::string("dump")));

  // GUI Control
  input->sig_kb[SDL_SCANCODE_F1].connect(bind(&Amethyst_GL::hud_toggle,this));
  input->sig_kb[SDL_SCANCODE_F2].connect(bind(&Amethyst_GL::ui_toggle,this));
  input->sig_kb_ctl[SDL_SCANCODE_F].connect(bind(&Amethyst_GL::fullscn_toggle,this));
  input->sig_kb_ctl[SDL_SCANCODE_3].connect(bind(&Amethyst_GL::stereo_toggle,this));

  // History Buffer
  input->sig_kb[SDL_SCANCODE_C].connect(bind(&Amethyst_GL::state_save, this));
  input->sig_kb[SDL_SCANCODE_V].connect(bind(&Amethyst_GL::state_recall, this));
}


Amethyst_GL::~Amethyst_GL()
{
  hud_shutdown();
  delete input;
}


void Amethyst_GL::resize(unsigned int width, unsigned int height)
{
  Global.screen_x = width;
  Global.screen_y = height;
  Global.renderer->resize(width, height);
}


void Amethyst_GL::main_loop()
{
  Universe &universe = Global.universe;
  while(1)
  {
    Global.next_time = SDL_GetTicks() + TICK_INTERVAL;

    // Process Inputs
    int status = input->process_events();
    if (status) return;

    
    
    // Iterate Physics Engine
    Global.time_interval = SDL_GetTicks() - Global.time_ticks;
    Global.time_ticks += Global.time_interval;

    if (Global.time_interval > 0 && !paused)
    {
      //double simulation_interval = Global.time_interval / 1000.0 * time_scalar;
      universe.iterate(simulation_interval, stride);

    }

#if 0
    // Place L-points at their actual spots.
    Object::sptr sol = universe.object_find("Sol");
    Object::sptr earth = universe.object_find("Earth");
    Object::sptr solearthl1 = universe.object_find("S-E L1");
    Object::sptr solearthl2 = universe.object_find("S-E L2");
    if (sol != NULL && earth != NULL && solearthl1 != NULL && solearthl2 != NULL)
    {
      lib::placement_L1(*sol, *earth, *solearthl1);
      lib::placement_L2(*sol, *earth, *solearthl2);
    }
#endif

    /* update the screen */
    render();
  }
}


void Amethyst_GL::render(Screenshot* screenshot)
{
  Renderer &renderer = *Global.renderer;

  if (!renderer.begin_frame())
    return;

  // Update Components Once
  if(show_ui)
    ui.update();

  unsigned int  maxeyes = (stereo)?2:1;
  //Render each perspective
  for (unsigned int  eyeframe = 0; eyeframe < maxeyes; eyeframe++)
  {
      // Bind frame and clear it
      renderer.begin_eye(eyeframe);

      // Set Perspective
      Eye eye = Eye::MONO;

      if(stereo)
        eye = (eyeframe)?Eye::LEFT:Eye::RIGHT;

      // Render Scene
      scene_.render(eye);

      sig_render_scene(Global.obj_view->location, scene_.get_camera().getMatrii(eye));

      // Show HUD and UI
      if(show_hud)
        hud_render(scene_.get_camera(), eye);

      if(show_ui)
        ui.render();
  }

  //Display SBS
  renderer.end_frame(stereo, screenshot);
}


void Amethyst_GL::start_net()
{
  Global.log.add("Net: Handing over control to Netwrok Thread...");
  Global.log.add("Thread: Starting Network Thread...");
  connection.run();
  Global.log.add("Thread: Network Thread Terminating, Nothing to do...");
}


void Amethyst_GL::pause_toggle()
{
  paused = !paused;
}


void Amethyst_GL::ui_toggle()
{
  show_ui = !show_ui;
}


void Amethyst_GL::hud_toggle()
{
  show_hud = !show_hud;
}


void Amethyst_GL::fullscn_toggle()
{
  if (fullscreen)
  {
    SDL_SetWindowFullscreen(Global.mainwindow, false);
    SDL_RestoreWindow(Global.mainwindow);
  }
  else
  { 
    //SDL_SetWindowFullscreen(Global.mainwindow, SDL_WINDOW_FULLSCREEN);
    SDL_MaximizeWindow(Global.mainwindow);
    SDL_SetWindowFullscreen(Global.mainwindow, true);
  }

  fullscreen = !fullscreen;
  
  std::cout << "Toggle Fullscreen: " << fullscreen << std::endl;
}


void Amethyst_GL::stereo_toggle()
{
    stereo = !stereo;
}


void Amethyst_GL::simint_inc()
{
  simulation_interval += 10.0;
  std::string log_msg = "Simulation Interval Increased to " + boost::lexical_cast<std::string>(simulation_interval) + " s";
  Global.log.add(log_msg);
}


void Amethyst_GL::simint_dec()
{
  simulation_interval -= 10.0;
  std::string log_msg = "Simulation Interval Decreased to " + boost::lexical_cast<std::string>(simulation_interval) + " s";
  Global.log.add(log_msg);
}


void Amethyst_GL::stride_inc()
{
  stride += 1;
  std::string log_msg = "Integration Stride Increased to " + boost::lexical_cast<std::string>(stride) + " iterations/run";
  Global.log.add(log_msg);
}


void Amethyst_GL::stride_dec()
{
  if (stride != 0) 
    stride -= 1;

  std::string log_msg = "Integration Stride Decreased to " + boost::lexical_cast<std::string>(stride) + " iterations/run";
  Global.log.add(log_msg);
}


void Amethyst_GL::state_save()
{
  if (!Global.universe.compute())
    return;

  Global.universe.history_store(0);
  Global.log.add("State saved.");
}


void Amethyst_GL::state_recall()
{
  if (!Global.universe.compute())
    return;

  Global.universe.history_restore(0);
  Global.log.add("State recalled.");
}


void Amethyst_GL::configure(YAML::Node& mconfig) {
 
    using namespace YAML;
    
    Node agl_yml = mconfig["amethyst-gl"];
    
    Node network = agl_yml["network"];
    if (network.IsMap()) {
        if (network["server"].IsScalar() && network["port"].IsScalar() && network["handle"].IsScalar()) {
            //TODO Remove global reference
            Global.net_server = network["server"].as<std::string>();
            Global.net_port = network["port"].as<int>();
            Global.net_handle = network["handle"].as<std::string>();
            std::cout << "Network Configured: " << Global.net_handle << "@" << Global.net_server << ":" << Global.net_port << std::endl;
        }
    }
    
    Node input = agl_yml["input"];
    if (input.IsMap()) {
        
        Node imapping = input["mapping"];
        if (imapping.IsMap()) {
            Node pitch = imapping["pitch"];
            if (pitch.IsSequence() && pitch.size() == 2) {
                std::cout << "Input pitch: " << pitch[0] << ":" << pitch[1] << std::endl;
                Global.axis_pitch.joystick = pitch[0].as<int>();
                Global.axis_pitch.axis     = pitch[1].as<int>();
            }
            Node roll = imapping["roll"];
            if (roll.IsSequence() && roll.size() == 2) {
                std::cout << "Input roll: " << roll[0] << ":" << roll[1] << std::endl;
                Global.axis_roll.joystick = roll[0].as<int>();
                Global.axis_roll.axis     = roll[1].as<int>();
            }
            Node yaw = imapping["yaw"];
            if (yaw.IsSequence() && yaw.size() == 2) {
                std::cout << "Input yaw: " << yaw[0] << ":" << yaw[1] << std::endl;
                Global.axis_yaw.joystick = yaw[0].as<int>();
                Global.axis_yaw.axis     = yaw[1].as<int>();
            }
            Node throttle = imapping["throttle"];
            if (throttle.IsSequence() && throttle.size() == 2) {
                std::cout << "Input throttle: " << throttle[0] << ":" << throttle[1] << std::endl;
                Global.axis_throttle.joystick = throttle[0].as<int>();
                Global.axis_throttle.axis     = throttle[1].as<int>();
            }
        }
    }
    
    Node scene = agl_yml["scene"];
    if (scene.IsScalar()) {
        //TODO Remove global reference
        Global.scene_name = scene.as<std::string>();
    }
    
}

Scene&
Amethyst_GL::get_scene() {
    
    return scene_;
}

const Scene&
Amethyst_GL::get_scene() const {
    
    return scene_;
}


} // namespace client
} // namespace amethyst







