/***********************************************************************
 Amethyst-GL
  - Main client initialization

 Authors (c):
 2008-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "amethyst-gl.h"
#include "global.h"
#include "hud.h"
#include "stars.h"
#include "module.h"
#include "renderer.h"
#include "scene.h"
#include "model_manager.h"
#include "lib/utility.h"
#include "lib/physics.h"
#include "lib/resource.h"
#include "science/gravpotential.h"
#include "science/uiw_simstats.h"
#include "science/uiw_view.h"

#include "yaml-cpp/yaml.h"
#include <iostream>

#include <SDL3/SDL.h>

#ifdef WIN32
#define PROFILE_DIR_ENV "APPDATA"
#define PROJECT_DIR "Amethyst"
#else
#define PROFILE_DIR_ENV "HOME"
#define PROJECT_DIR ".amethyst"
#endif

#define _QUOTEME(x) #x
#define QUOTEME(x) _QUOTEME(x)

#ifdef AMETHYST_VERSTR
 #ifdef AMETHYST_WC_REVISION
#define AMETHYST_LONG_NAME  Amethyst Space Physics Simulator - AMETHYST_VERSTR (SVN: AMETHYST_WC_REVISION)
  #else
  #define AMETHYST_LONG_NAME  Amethyst Space Physics Simulator - AMETHYST_VERSTR
 #endif
 #else
 #define AMETHYST_LONG_NAME  Amethyst Space Physics Simulator
#endif

#define AMETHSYT_SHORT_NAME Amethyst-GL

DECLARE_RESOURCE(amethyst_gl_resources_config_yaml);
DECLARE_RESOURCE(amethyst_gl_resources_scn_Startup_yaml);

// bring some standard stuff into our namespace
using std::cout;
using std::endl;
using std::string;
using amethyst::lib::Resource;

static void usage(const char* name)
{
    cout << "Usage: " << name << " [options]" << endl
         << "  --graphics=opengl|vulkan           Draw with this runtime" << endl
         << "  --compute=auto|cpu|opencl|vulkan   Integrate with this runtime" << endl
         << "The defaults can be set in config.yml." << endl;
}


int main(int argc, char* argv[])
{
    using namespace amethyst;
    using namespace amethyst::client;

    std::cout << QUOTEME(AMETHSYT_SHORT_NAME) << " Starting..." << std::endl;
    std::cout << " * " << argc-1 << " arguments found on command line." << std::endl;

    Global.dir_home     = getenv (PROFILE_DIR_ENV);
    Global.dir_amethyst = Global.dir_home + "/" + PROJECT_DIR;
    Global.dir_scene    = Global.dir_amethyst + "/scene/";
    Global.dir_textures = Global.dir_amethyst + "/textures/";
    Global.dir_models   = Global.dir_amethyst + "/models/";
    Global.dir_shaders  = Global.dir_amethyst + "/shaders/";
    Global.dir_fonts    = Global.dir_amethyst + "/fonts";
    Global.dir_modules = Global.dir_amethyst + "/modules/";

    string config_file  = "config.yml";
    string stars_file   = "stars.csv";

    YAML::Node mainconfig;
    {
        Resource mainconfig_res = LOAD_RESOURCE(amethyst_gl_resources_config_yaml, Global.dir_amethyst, config_file);
        auto config_is_ptr = mainconfig_res.getIStreamPtr();
        mainconfig = YAML::Load(*config_is_ptr);
    }

    // Choose runtimes, the command line comes before the configuration file
    GraphicsRuntime graphics = compiled_graphics_runtimes().front();
    lib::ComputeRuntime compute = lib::ComputeRuntime::Auto;
    try {
        const YAML::Node agl_yml = mainconfig["amethyst-gl"];
        if (agl_yml && agl_yml["graphics"])
            graphics = graphics_runtime_from_string(agl_yml["graphics"].as<string>());
        if (agl_yml && agl_yml["compute"])
            compute = lib::compute_runtime_from_string(agl_yml["compute"].as<string>());

        const string graphics_option = "--graphics=";
        const string compute_option  = "--compute=";
        for (int i = 1; i < argc; i++) {
            const string arg = argv[i];
            if (arg.starts_with(graphics_option))
                graphics = graphics_runtime_from_string(arg.substr(graphics_option.size()));
            else if (arg.starts_with(compute_option))
                compute = lib::compute_runtime_from_string(arg.substr(compute_option.size()));
            else {
                usage(argv[0]);
                return (arg == "--help" || arg == "-h") ? EXIT_SUCCESS : EXIT_FAILURE;
            }
        }
    } catch (const std::exception& ex) {
        cout << ex.what() << endl;
        return EXIT_FAILURE;
    }

    cout << "Initializing SDL...";
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        cout << "Couldn't initialize SDL: " << SDL_GetError() << endl;
        return EXIT_FAILURE;
    }
    cout << "Success!" << endl;
    atexit(SDL_Quit);

    try {
        Global.renderer = make_renderer(graphics, QUOTEME(AMETHYST_LONG_NAME), WIDTH, HEIGHT);
    } catch (const std::exception& ex) {
        cout << "Starting " << to_string(graphics) << " failed: " << ex.what() << endl;
        return EXIT_FAILURE;
    }
    Global.mainwindow = Global.renderer->window();
    Global.screen_x = WIDTH;
    Global.screen_y = HEIGHT;
    cout << "Drawing with " << to_string(graphics) << " on " << Global.renderer->device_name() << endl;

    {
    // Create Instance of Amethyst Physics Engine
    Amethyst_GL client(Global.dir_amethyst);

    client.configure(mainconfig);

    // FIXME XXX network_setup();

    //hud_setup();

    //if  (module_manager.load("uiw_fps"))
    //    module_manager.start("uiw_fps", client);

    stars_load(Resource(Global.dir_amethyst, stars_file));

    // Load Scene
    std::string scenefn = std::string("scn_") + Global.scene_name + std::string(".yaml");
    Resource res = (Global.scene_name == "Startup")?LOAD_RESOURCE(amethyst_gl_resources_scn_Startup_yaml, Global.dir_scene, "scn_Startup.yaml")
                                                    :Resource(Global.dir_scene, scenefn);

    auto scene_is_ptr = res.getIStreamPtr();
    YAML::Node root = YAML::Load(*scene_is_ptr);

    YAML::Node scene = root["scene"];

    client.get_scene().fromYAML(scene);


#if 0
    // This was for the Interplanetary Transport Network experiment.
    //lib::gen_model_solarsystem(Global.universe);

    lib::Object::sptr p1 = Global.universe.object_find("S-E L1 Probe");

    unsigned int  r_step[3] = {1,1,1};
    unsigned int  v_step[3] = {7,7,1};
    int r_offset[3] = {0,0,0};
    int v_offset[3] = {3,3,0};


    lib::gen_object_variation(Global.universe,
                         (*p1),
                         lib::Cartesian_Vector(100.0, 100.0, 100.0),
                         lib::Cartesian_Vector(0.5, 0.5, 0.5),
                         r_step, v_step,
                         r_offset, v_offset);
#endif
    // Send Objects to GPU
    std::cout << "Size of Universe" << Global.universe.object_count() << std::endl;
    try {
        // Vulkan compute can use the same device as the graphics
        Global.universe.compute_setup(compute, Global.renderer->vulkan_context());
    } catch (std::exception& ex)
    {
        Global.log.add(std::string("Exception thrown during compute setup: ")+ ex.what());
    }

    GravPotential potential(client);

    // Create and add sim stats window
    UI_Window_ptr window = UI_Window_ptr(new UIW_SimStats(client, client.ui));
    client.ui.add(window);
    UI_Window_ptr window_view = UI_Window_ptr(new UIW_View(client, client.ui));
    client.ui.add(window_view);
    

    client.main_loop();

    modelmanager.clear();
    stars_free();

    //thread_stop_all();

    //module_manager.stop_all();

    module_manager.unload_all();
    }

    // Vulkan compute may be using the device of the renderer, which has to go before the window does
    Global.universe.compute_release();
    Global.renderer.reset();

    SDL_Quit ();
    return EXIT_SUCCESS;
}
