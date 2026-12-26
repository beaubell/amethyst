#pragma once
/***********************************************************************
 Amethyst-GL
  - Graphics runtime abstraction

 A Renderer owns the window and draws meshes to it with a small, fixed set
 of pipelines.  Everything else in the client is written against this
 interface, only the implementations talk to OpenGL or Vulkan.

 Matrices follow OpenGL conventions (y up, z from -w to w).  Pass them
 through Renderer::mvp() to get what the shaders of each runtime expect.

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include <glm/glm.hpp>

#include <cstddef>
#include <cstdint>
#include <initializer_list>
#include <memory>
#include <span>
#include <string>
#include <unordered_set>
#include <vector>

struct SDL_Window;

namespace amethyst::lib {
class VulkanContext;
}

namespace amethyst::client {

enum class GraphicsRuntime
{
    OpenGL,
    Vulkan,
};

auto to_string(GraphicsRuntime runtime) -> std::string;

/// Parse "opengl" or "vulkan".  Throws std::invalid_argument.
auto graphics_runtime_from_string(const std::string& name) -> GraphicsRuntime;

/// Runtimes that were compiled in.  They may still be unusable on this machine.
auto compiled_graphics_runtimes() -> std::vector<GraphicsRuntime>;


enum class Topology
{
    Points,
    Lines,
    LineStrip,
    Triangles,
    TriangleStrip,
};

/// A pair of shaders with the state to use them.  The comments list the vertex attributes, by location.
enum class Pipeline
{
    Stars,     // vec4 position, vec4 color
    Lines,     // vec3 position, vec3 color
    Model,     // vec3 position, vec3 normal, vec2 texcoord
    Flat,      // vec2 position
    Text,      // vec2 position, vec2 texcoord
    Colormap,  // vec3 position, vec2 texcoord
};

struct PipelineInfo
{
    std::vector<unsigned int> attributes;  // Number of floats in each
    bool depth;                            // Test and write depth
    bool cull;                             // Skip clockwise triangles
    bool blend;
    bool textured;
};

auto pipeline_info(Pipeline pipeline) -> const PipelineInfo&;


// Uniform blocks, laid out as std140

struct StarUniforms
{
    glm::mat4 mvp;
};

struct alignas(16) LineUniforms
{
    glm::mat4 mvp;
    glm::vec4 fog_color;
    float     fog_start;
    float     fog_end;
};

struct ModelUniforms
{
    glm::mat4 mvp;
    glm::mat4 model_view;
    glm::vec4 light_position;     // In view space
    glm::vec4 light_intensity;
    glm::vec4 material_ambient;
    glm::vec4 material_diffuse;
    glm::vec4 material_specular;  // w is the shininess
};

/// For both Flat and Text
struct FlatUniforms
{
    glm::mat4 mvp;
    glm::vec4 color;
};

struct alignas(16) ColormapUniforms
{
    glm::mat4 mvp;
    float     data_min;
    float     data_max;
};

/// Upper bound on the size of a uniform block
constexpr std::size_t MAX_UNIFORM_SIZE = 256;


enum class TextureFormat
{
    R8,
    RGBA8,
    R32F,  // Not filtered
};


class Renderer;

/// Something owned by the caller which lives on the device.  May outlive the renderer, but is then unusable.
class RenderResource
{
  public:
    virtual ~RenderResource();

    RenderResource(const RenderResource&) = delete;
    RenderResource& operator=(const RenderResource&) = delete;

  protected:
    explicit RenderResource(Renderer& owner);

    /// Free device objects, called once.  Destructors of derived classes must call dispose().
    virtual void release() = 0;
    void dispose();

  private:
    friend class Renderer;
    Renderer* owner_;
};

class Mesh : public RenderResource
{
  protected:
    using RenderResource::RenderResource;
};

class Texture : public RenderResource
{
  public:
    typedef std::shared_ptr<Texture> sptr;
    typedef std::weak_ptr<Texture>   wptr;

  protected:
    using RenderResource::RenderResource;
};


/// One vertex attribute, tightly packed.
struct VertexStream
{
    const float* data;
    std::size_t  floats;

    template <class T>
    VertexStream(const std::vector<T>& vertices)
        : data(reinterpret_cast<const float*>(vertices.data())),
          floats(vertices.size()*sizeof(T)/sizeof(float))
    {
        static_assert(sizeof(T) % sizeof(float) == 0);
    }

    [[nodiscard]] auto bytes() const -> std::size_t { return floats*sizeof(float); }
};

struct Screenshot
{
    unsigned int              width  = 0;
    unsigned int              height = 0;
    std::vector<std::uint8_t> rgba;  // Top row first
};


class Renderer
{
  public:
    virtual ~Renderer() = default;

    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    [[nodiscard]] virtual auto runtime() const -> GraphicsRuntime = 0;
    [[nodiscard]] virtual auto device_name() const -> std::string = 0;
    [[nodiscard]] virtual auto window() const -> SDL_Window* = 0;

    /// The device used, so that compute can share it.  Null when not using Vulkan.
    [[nodiscard]] virtual auto vulkan_context() const -> std::shared_ptr<lib::VulkanContext> { return nullptr; }

    /// Upload vertices that don't change.  There must be one stream for each attribute of the pipeline.
    virtual auto create_mesh(Pipeline pipeline, std::initializer_list<VertexStream> streams) -> std::unique_ptr<Mesh> = 0;

    /// Rows are tightly packed, first row at texture coordinate 0.
    virtual auto create_texture(TextureFormat format, unsigned int width, unsigned int height,
                                const void* data, bool mipmaps) -> std::unique_ptr<Texture> = 0;

    /// The window changed size
    virtual void resize(unsigned int width, unsigned int height) = 0;

    /// Returns false if nothing can be shown, such as when minimized.  Skip the frame in that case.
    virtual auto begin_frame() -> bool = 0;

    /// Clear and draw to one of the two eyes.  Only use the first one when not in stereo.
    virtual void begin_eye(unsigned int eye) = 0;

    /// Show the frame.  In stereo, the first eye goes in the top half of the window.
    virtual void end_frame(bool stereo, Screenshot* screenshot = nullptr) = 0;

    template <class Uniforms>
    void draw(Pipeline pipeline, Topology topology, const Mesh& mesh, const Uniforms& uniforms, const Texture* texture = nullptr)
    {
        static_assert(sizeof(Uniforms) <= MAX_UNIFORM_SIZE);
        draw_mesh(pipeline, topology, mesh, std::as_bytes(std::span(&uniforms, 1)), texture);
    }

    /// Draw vertices that are only used once
    template <class Uniforms>
    void draw(Pipeline pipeline, Topology topology, std::initializer_list<VertexStream> streams, const Uniforms& uniforms,
              const Texture* texture = nullptr)
    {
        static_assert(sizeof(Uniforms) <= MAX_UNIFORM_SIZE);
        draw_streams(pipeline, topology, streams, std::as_bytes(std::span(&uniforms, 1)), texture);
    }

    /// Combine projection and model view matrices
    [[nodiscard]] auto mvp(const glm::dmat4& projection, const glm::dmat4& model_view) const -> glm::mat4
    {
        return glm::mat4(clip_*projection*model_view);
    }

  protected:
    explicit Renderer(const glm::dmat4& clip) : clip_(clip) {}

    virtual void draw_mesh(Pipeline pipeline, Topology topology, const Mesh& mesh, std::span<const std::byte> uniforms,
                           const Texture* texture) = 0;
    virtual void draw_streams(Pipeline pipeline, Topology topology, std::span<const VertexStream> streams,
                              std::span<const std::byte> uniforms, const Texture* texture) = 0;

    /// Free everything that still exists.  Destructors of derived classes must call this.
    void release_resources();

    /// Number of vertices in streams.  Throws std::invalid_argument if they don't fit the pipeline.
    static auto vertex_count(Pipeline pipeline, std::span<const VertexStream> streams) -> std::uint32_t;

  private:
    friend class RenderResource;
    const glm::dmat4 clip_;  // From OpenGL clip space to the one used by the runtime
    std::unordered_set<RenderResource*> resources_;
};


/// Open a window and start drawing with the chosen runtime.  Throws std::runtime_error if that's not possible.
auto make_renderer(GraphicsRuntime runtime, const std::string& title, unsigned int width, unsigned int height)
    -> std::unique_ptr<Renderer>;

} // namespace amethyst::client
