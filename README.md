# Introduction

This is my pet project to explore iterative integration and visualization techniques. My dream was to turn this into a game or multiplayer simulator with realistic physics, but I've since decided to put this out there as an example of a working gravity simulator with high-precision with other goodies.

This project draws with OpenGL 3.3 Core or Vulkan 1.3 and is (was, currently untested) multi-platform. While I was a student at the University of Alaska Fairbanks (UAF) studying physics, I made an extensive overhaul to the engine to use Runge-Kutta 4th order integration as well as make use of GPGPU hardware. I used this as a tool for my undergraduate research project to explore the Interplanetary Transport Network (ITN) which is a set of pathways throughout our solar system that allow travel using little to no energy, that is, if time is not an issue.

It supports module loading, bmp texture loading, custom shaders, stereoscopic display, loading and saving state via YAML and HDF5, offloading O(n^2) gravity calculation to GPU via OpenCL or Vulkan, and multiplayer (currently broken).  There are a few modules that can be loaded to show more science-related visuals, such as gravimetric potential (wells) over the whole system.

![Screenshot with overlay modules installed](/docs/screenshot.png?raw=true "Screenshot")

A screenshot showing U/D stereoscopic visual suitable for some 3D televisions.

![Screenshot showing 3D Stereo](/docs/screenshot-stereo.png?raw=true "Stereoscopic Demo")

Demo of Gravimetric Potential Plane visualization module.

![Gravimetric Potential](/docs/potplane_3.png?raw=true "Gravimetric Potential Plane")

# Build Requirements

- [ ] Boost
- [ ] Simple DirectMedia Layer v3 (libSDL3)
- [ ] FreeType
- [ ] OpenGL (optional)
- [ ] OpenCL (optional)
- [ ] Vulkan 1.3 and glslc (optional)
- [ ] OpenAL
- [ ] yaml-cpp (as a git subproject)
- [ ] GLEW
- [ ] GLUT
- [ ] HDF5

If GUI components (SDL3, FreeType, and at least one of OpenGL and Vulkan) are missing during build, only the library, server, and commandline utilities will be built.

## on Fedora
`dnf install boost-devel boost-static freetype-devel SDL3-devel SDL3-static glew-devel hdf5-devel ocl-icd-devel openal-soft-devel glut-devel vulkan-loader-devel vulkan-headers vulkan-validation-layers glslc`

# Building
`mkdir build && cd build`

`cmake ..`

`cmake --build .`

`ctest`

Each runtime is included when its requirements are found.  Leave one out with `-DAMETHYST_OPENGL=OFF`, `-DAMETHYST_OPENCL=OFF` or `-DAMETHYST_VULKAN=OFF`.

# Choosing a runtime
Graphics and integration are chosen separately, when starting:

`amethyst-gl --graphics=opengl|vulkan --compute=auto|cpu|opencl|vulkan`

`amethystcmd --compute=auto|cpu|opencl|vulkan`

For `amethyst-gl` the defaults can also be set in `config.yml`.  The command line wins.

```yaml
amethyst-gl:
  graphics: vulkan
  compute: auto
```

OpenGL is the default for graphics if it was built.  `auto` integrates small systems on the CPU, where the overhead of a GPU isn't worth it.

| Environment variable | |
| --- | --- |
| `AMETHYST_VULKAN_DEVICE` | Use the Vulkan device with this in its name |
| `AMETHYST_VULKAN_VALIDATION=1` | Enable the Vulkan validation layer |
| `AMETHYST_TEST_REQUIRE_ALL=1` | Fail tests for runtimes that can't be started, instead of skipping them |

OpenCL needs double precision.  Mesa's OpenCL (rusticl) has to be told to offer it, for example with `RUSTICL_ENABLE=radeonsi RUSTICL_FEATURES=fp64` on AMD.

Custom shaders in `~/.amethyst/shaders` only apply to OpenGL.  Vulkan's are compiled into the program.

# Gravimetric potential plane
| Key | |
| --- | --- |
| Z | Calculate and show it, for the current positions and camera |
| X | Show or hide |
| W/S, Q/A, E/D | Adjust the color scale |

# Prepping for first run
## Populate resource directory in your home directory. ( Ex. ~/.amethyst/)
TODO - the resources that are used in the screenshots are not distributable.  I'm working a solution for that.
## Move modules into home directory
