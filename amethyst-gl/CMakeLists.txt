
add_subdirectory(science)
add_subdirectory(shaders)
add_subdirectory(resources)
add_subdirectory(modules)

add_library(amethyst-glcore SHARED
  science/uiw_simstats.cpp
  science/uiw_view.cpp
  science/gravpotential.cpp
  camera.cpp
  debug.cpp
  font.cpp
  global.cpp
  hud.cpp
  hud_radial.cpp
  hud_orbit.cpp
  hud_objectnames.cpp
  input.cpp
  joystick.cpp
  log.cpp
  model.cpp
  model_manager.cpp
  module.cpp
  net.cpp
  primitive.cpp
  renderer.cpp
  scene.cpp
  scene_object.cpp
  sound.cpp
  stars.cpp
  texture.cpp
  thread.cpp
  timer.cpp
  ui.cpp
  ui_object.cpp
  ui_widget.cpp
  ui_textbox.cpp
  amethyst-gl.cpp
  ${amthyst-uiwindows}
)

target_link_libraries(amethyst-glcore
  amrc::science_cl
  amrc::shader_srcs
  amrc::res_srcs
  SDL3::SDL3
  ${CMAKE_DL_LIBS}
  libamethyst
  Freetype::Freetype
  yaml-cpp::yaml-cpp
)

# Graphics runtimes
if( AMETHYST_HAVE_OPENGL )
  target_sources(amethyst-glcore PRIVATE
    bufferobj.cpp
    framebuffer.cpp
    opengl.cpp
    renderbuffer.cpp
    renderer_gl.cpp
    shader.cpp
    shaderprog.cpp
    texture_gl.cpp
  )
  target_compile_definitions(amethyst-glcore PRIVATE AMETHYST_HAVE_OPENGL)
  target_link_libraries(amethyst-glcore OpenGL::GL)
endif()

if( AMETHYST_HAVE_VULKAN )
  target_sources(amethyst-glcore PRIVATE renderer_vk.cpp)
  target_compile_definitions(amethyst-glcore PRIVATE AMETHYST_HAVE_VULKAN)
  target_link_libraries(amethyst-glcore Vulkan::Vulkan)
  target_vulkan_shaders(amethyst-glcore
    shaders/baseline.vert
    shaders/baseline.frag
    shaders/hud.vert
    shaders/hud.frag
    shaders/model.vert
    shaders/model.frag
    shaders/ui.vert
    shaders/ui.frag
    shaders/uifont.vert
    shaders/uifont.frag
    science/fixed.vert
    science/colorizer.frag
  )
endif()

set_property(TARGET amethyst-glcore PROPERTY POSITION_INDEPENDENT_CODE ON)

add_executable(amethyst-gl
  bootstrap.cpp
)

target_link_libraries(amethyst-gl
  amethyst-glcore
)

install(TARGETS amethyst-gl DESTINATION bin)


add_executable(test_renderer
  test/test_renderer.cpp
)
target_compile_definitions(test_renderer PRIVATE $<TARGET_PROPERTY:amethyst-glcore,COMPILE_DEFINITIONS>)
target_link_libraries(test_renderer
  amethyst-glcore
  Boost::unit_test_framework
)
add_test(NAME test_renderer COMMAND test_renderer)
