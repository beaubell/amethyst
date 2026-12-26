# target_vulkan_shaders(<target> <shader>...)
#
# Compile GLSL to SPIR-V, as "<name>.inc" files of comma separated words that the target can
# #include into an array.
function(target_vulkan_shaders target)
  set(outdir "${CMAKE_CURRENT_BINARY_DIR}/${target}_spirv")
  file(MAKE_DIRECTORY "${outdir}")
  foreach(shader IN LISTS ARGN)
    get_filename_component(name "${shader}" NAME)
    set(output "${outdir}/${name}.inc")
    add_custom_command(
      OUTPUT "${output}"
      COMMAND Vulkan::glslc --target-env=vulkan1.3 -O -mfmt=num -MD -MF "${output}.d" -o "${output}" "${CMAKE_CURRENT_SOURCE_DIR}/${shader}"
      DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/${shader}"
      DEPFILE "${output}.d"
      COMMENT "Compiling ${shader} to SPIR-V"
      VERBATIM
    )
    target_sources(${target} PRIVATE "${output}")
  endforeach()
  target_include_directories(${target} PRIVATE "${outdir}")
endfunction()
