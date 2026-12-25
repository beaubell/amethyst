#pragma once
/***********************************************************************
 Amethyst-GL
  - OpenGL 3.3 graphics runtime

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "renderer.h"

#include <SDL3/SDL_video.h>

namespace amethyst::client {

class RendererGL final : public Renderer
{
  public:
    RendererGL(const std::string& title, unsigned int width, unsigned int height);
    ~RendererGL() override;

    [[nodiscard]] auto runtime() const -> GraphicsRuntime override { return GraphicsRuntime::OpenGL; }
    [[nodiscard]] auto device_name() const -> std::string override;
    [[nodiscard]] auto window() const -> SDL_Window* override { return window_; }

    auto create_mesh(Pipeline pipeline, std::initializer_list<VertexStream> streams) -> std::unique_ptr<Mesh> override;
    auto create_texture(TextureFormat format, unsigned int width, unsigned int height,
                        const void* data, bool mipmaps) -> std::unique_ptr<Texture> override;

    void resize(unsigned int width, unsigned int height) override;
    auto begin_frame() -> bool override;
    void begin_eye(unsigned int eye) override;
    void end_frame(bool stereo, Screenshot* screenshot) override;

  protected:
    void draw_mesh(Pipeline pipeline, Topology topology, const Mesh& mesh, std::span<const std::byte> uniforms,
                   const Texture* texture) override;
    void draw_streams(Pipeline pipeline, Topology topology, std::span<const VertexStream> streams,
                      std::span<const std::byte> uniforms, const Texture* texture) override;

  private:
    struct Objects;

    void destroy();
    void use(Pipeline pipeline, std::span<const std::byte> uniforms, const Texture* texture);

    SDL_Window*  window_  = nullptr;
    SDL_GLContext context_ = nullptr;
    unsigned int width_   = 0;
    unsigned int height_  = 0;

    std::unique_ptr<Objects> gl_;  // Everything that needs a current context to be created
};

} // namespace amethyst::client
