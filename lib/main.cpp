/***********************************************************************
 Amethyst
  - Library Console CLI Interface

 Authors (c):
 2003-2020 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

// No great genius has ever existed without some touch of madness.
//                                                         - Aristotle

#include <string>
#include <iostream>
#include <iomanip>
#include <memory>

#include "console.h"
#include "console_io.h"
#include "test.h"             // for library test functions
#include "compute.h"
#include "universe.h"
#ifdef AMETHYST_HAVE_VULKAN
#include "compute_vulkan.h"
#endif


using namespace amethyst;

auto show_help(ConsoleIO& io, Console_Menu& menu) -> void;
auto test_vk(ConsoleIO& io) -> void;
auto usage(const char* name) -> void;

// Missing drivers and the like shouldn't take the console down.
template <typename F>
void report_errors(ConsoleIO& io, F&& f)
{
    try { f(); }
    catch (const std::exception& ex) { io.out << "ERROR: " << ex.what() << std::endl; }
}

int main(int argc, char** argv)
{
    auto runtime = lib::ComputeRuntime::Auto;

    try
    {
        for (int i = 1; i < argc; i++)
        {
            const std::string arg = argv[i];
            const std::string option = "--compute=";
            if (!arg.starts_with(option))
            {
                usage(argv[0]);
                return (arg == "--help") ? 0 : 1;
            }
            runtime = lib::compute_runtime_from_string(arg.substr(option.size()));
        }
    }
    catch (const std::invalid_argument& ex)
    {
        std::cerr << ex.what() << std::endl;
        return 1;
    }

    std::string  prompt("Amethyst> ");
    Console_Menu mainmenu;

    std::vector<std::string> history;

    std::cout << std::setprecision(1) << std::fixed;
    ConsoleIO io(std::cin, std::cout, std::cerr, true);
    ConsoleCLI cli(io, prompt, mainmenu, history);

    mainmenu.add("quit", [&cli](ConsoleIO& io, const std::string& cmd)-> void { cli.stop(); });
    mainmenu.add("clear", [](ConsoleIO& io, const std::string&)-> void { io.clear_screen(); });
    mainmenu.add("test", [](ConsoleIO& io, const std::string&)-> void { lib::full_test(io, false, false); });
    mainmenu.add("testrk4", [runtime](ConsoleIO& io, const std::string&)-> void { report_errors(io, [&]{ lib::test_rk4(io, runtime); }); });
    mainmenu.add("testvk", [](ConsoleIO& io, const std::string&)-> void { report_errors(io, [&]{ test_vk(io); }); });

    mainmenu.add("help", [&mainmenu](ConsoleIO& io, const std::string&) { show_help(io, mainmenu); });

    cli.start();
    return 0;
}

void show_help(ConsoleIO& io, Console_Menu& menu){
    io.out << std::endl;
    for (auto& [cmd, cmdv]: menu.getCommands()) {
        io.out << cmd << std::endl;
    }
}

void usage(const char* name)
{
    std::cout << "Usage: " << name << " [--compute=auto|cpu|opencl|vulkan]" << std::endl;
}

// Bring up Vulkan with validation enabled and integrate something with it.
void
test_vk(ConsoleIO& io) {
#ifdef AMETHYST_HAVE_VULKAN
    lib::VulkanContext::Options options;
    options.validation = true;
    auto context = std::make_shared<lib::VulkanContext>(options);

    lib::Universe universe;
    lib::test_solarsystem(universe);
    universe.compute_setup(lib::ComputeRuntime::Vulkan, context);
    universe.iterate(60.0, 60);

    for (const auto& object : universe.list())
        io.out << object->name << ": " << object->location << std::endl;

    io.out << "Validation: ";
    if (context->validation_enabled())
        io.out << context->validation_errors() << " errors" << std::endl;
    else
        io.out << "not available" << std::endl;
#else
    io.out << "Vulkan is not enabled in this build" << std::endl;
#endif
}
