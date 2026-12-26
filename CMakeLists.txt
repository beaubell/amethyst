cmake_minimum_required(VERSION 3.16...3.30)

project(Amethyst LANGUAGES C CXX VERSION 0.1.0)

enable_testing()

set(CMAKE_CXX_STANDARD 23)
option(AMETHYST_GUI "Enable Graphical Frontend" ON)
option(AMETHYST_OPENGL "Enable the OpenGL runtime, if available" ON)
option(AMETHYST_OPENCL "Enable the OpenCL runtime, if available" ON)
option(AMETHYST_VULKAN "Enable the Vulkan runtime, if available" ON)

list(APPEND CMAKE_MODULE_PATH ${PROJECT_SOURCE_DIR}/CMake.local)
include(CMakeRC)

#set(Boost_USE_STATIC_LIBS ON)

find_package(SDL3)
find_package(Boost 1.71.0 COMPONENTS chrono date_time filesystem system thread timer iostreams unit_test_framework REQUIRED)
find_package(OpenGL)
find_package(GLEW)
find_package(OpenCL)
find_package(OpenAL)
find_package(Vulkan 1.3 COMPONENTS glslc)
find_package(Cuda)
find_package(Freetype)
find_package(HDF5 COMPONENTS C CXX REQUIRED)
find_package(ZLIB)
find_package(Threads)

if( AMETHYST_OPENCL AND TARGET OpenCL::OpenCL )
    set(AMETHYST_HAVE_OPENCL TRUE)
endif()
if( AMETHYST_VULKAN AND TARGET Vulkan::Vulkan AND TARGET Vulkan::glslc )
    set(AMETHYST_HAVE_VULKAN TRUE)
    include(CompileShaders)
endif()
if( AMETHYST_OPENGL AND TARGET OpenGL::GL )
    set(AMETHYST_HAVE_OPENGL TRUE)
endif()
message(STATUS "OpenCL: ${AMETHYST_HAVE_OPENCL}, Vulkan: ${AMETHYST_HAVE_VULKAN}, OpenGL: ${AMETHYST_HAVE_OPENGL}")

include(CheckIncludeFile)
check_include_file(execinfo.h HAVE_EXECINFO_H)

include(TestBigEndian)
TEST_BIG_ENDIAN(WORDS_BIGENDIAN)

configure_file(${CMAKE_CURRENT_SOURCE_DIR}/config.h.in ${CMAKE_CURRENT_BINARY_DIR}/config.h)

# Workaround for de-deprecated volitile handling in glm.  Remove when C++23 is properly supported.
if ( CMAKE_COMPILER_IS_GNUCC )
set(CMAKE_CXX_FLAGS  "${CMAKE_CXX_FLAGS} -Wno-volatile")
endif()
if ( MSVC )
#set(CMAKE_CXX_FLAGS  "${CMAKE_CXX_FLAGS}")
endif()

add_subdirectory(support)
add_subdirectory(lib)
add_subdirectory(server)

# Build only the server if no gui components exist
if( SDL3_FOUND AND AMETHYST_GUI AND TARGET Freetype::Freetype AND (AMETHYST_HAVE_OPENGL OR AMETHYST_HAVE_VULKAN) )
    add_subdirectory(amethyst-gl)
endif()

include(CPack)
