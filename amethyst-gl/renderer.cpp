/***********************************************************************
 Amethyst-GL
  - Graphics runtime abstraction, runtime selection and shared parts

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "renderer.h"

#ifdef AMETHYST_HAVE_OPENGL
#include "renderer_gl.h"
#endif
#ifdef AMETHYST_HAVE_VULKAN
#include "renderer_vk.h"
#endif

#include <stdexcept>

namespace amethyst::client {

auto to_string(GraphicsRuntime runtime) -> std::string
{
    switch (runtime)
    {
        case GraphicsRuntime::OpenGL: return "opengl";
        case GraphicsRuntime::Vulkan: return "vulkan";
    }
    return "unknown";
}


auto graphics_runtime_from_string(const std::string& name) -> GraphicsRuntime
{
    for (const auto runtime : {GraphicsRuntime::OpenGL, GraphicsRuntime::Vulkan})
        if (name == to_string(runtime))
            return runtime;

    throw std::invalid_argument("Unknown graphics runtime \"" + name + "\", expected opengl or vulkan");
}


auto compiled_graphics_runtimes() -> std::vector<GraphicsRuntime>
{
    return {
#ifdef AMETHYST_HAVE_OPENGL
        GraphicsRuntime::OpenGL,
#endif
#ifdef AMETHYST_HAVE_VULKAN
        GraphicsRuntime::Vulkan,
#endif
    };
}


auto pipeline_info(Pipeline pipeline) -> const PipelineInfo&
{
    //                                   attributes   depth  cull   blend  textured
    static const PipelineInfo stars    = {{4, 4},     false, false, true,  false};
    static const PipelineInfo lines    = {{3, 3},     false, false, true,  false};
    static const PipelineInfo model    = {{3, 3, 2},  true,  true,  true,  true};
    static const PipelineInfo flat     = {{2},        false, false, true,  false};
    static const PipelineInfo text     = {{2, 2},     false, false, true,  true};
    static const PipelineInfo colormap = {{3, 2},     true,  false, false, true};

    switch (pipeline)
    {
        case Pipeline::Stars:    return stars;
        case Pipeline::Lines:    return lines;
        case Pipeline::Model:    return model;
        case Pipeline::Flat:     return flat;
        case Pipeline::Text:     return text;
        case Pipeline::Colormap: return colormap;
    }
    throw std::invalid_argument("Unknown pipeline");
}


RenderResource::RenderResource(Renderer& owner)
 : owner_(&owner)
{
    owner_->resources_.insert(this);
}


RenderResource::~RenderResource() = default;


void RenderResource::dispose()
{
    if (!owner_)
        return;

    owner_->resources_.erase(this);
    owner_ = nullptr;
    release();
}


void Renderer::release_resources()
{
    while (!resources_.empty())
        (*resources_.begin())->dispose();
}


auto Renderer::vertex_count(Pipeline pipeline, std::span<const VertexStream> streams) -> std::uint32_t
{
    const auto& attributes = pipeline_info(pipeline).attributes;
    if (streams.size() != attributes.size())
        throw std::invalid_argument("Wrong number of vertex attributes for this pipeline");

    const std::size_t count = streams[0].floats/attributes[0];
    for (std::size_t i = 0; i < streams.size(); i++)
        if (streams[i].floats != count*attributes[i])
            throw std::invalid_argument("Vertex attributes differ in length");

    return static_cast<std::uint32_t>(count);
}


auto make_renderer(GraphicsRuntime runtime, const std::string& title, unsigned int width, unsigned int height)
    -> std::unique_ptr<Renderer>
{
    switch (runtime)
    {
#ifdef AMETHYST_HAVE_OPENGL
        case GraphicsRuntime::OpenGL:
            return std::make_unique<RendererGL>(title, width, height);
#endif
#ifdef AMETHYST_HAVE_VULKAN
        case GraphicsRuntime::Vulkan:
            return std::make_unique<RendererVK>(title, width, height);
#endif
        default:
            throw std::runtime_error("This build doesn't include the " + to_string(runtime) + " graphics runtime");
    }
}

} // namespace amethyst::client
