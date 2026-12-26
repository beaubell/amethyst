/***********************************************************************
 Amethyst-GL
  - OpenGL 3.3 graphics runtime

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "renderer_gl.h"

#include "bufferobj.h"
#include "framebuffer.h"
#include "global.h"
#include "opengl.h"
#include "renderbuffer.h"
#include "shaderprog.h"
#include "texture_gl.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>

DECLARE_RESOURCE(amethyst_gl_shaders_baseline_vert);
DECLARE_RESOURCE(amethyst_gl_shaders_baseline_frag);
DECLARE_RESOURCE(amethyst_gl_shaders_hud_vert);
DECLARE_RESOURCE(amethyst_gl_shaders_hud_frag);
DECLARE_RESOURCE(amethyst_gl_shaders_model_vert);
DECLARE_RESOURCE(amethyst_gl_shaders_model_frag);
DECLARE_RESOURCE(amethyst_gl_shaders_ui_vert);
DECLARE_RESOURCE(amethyst_gl_shaders_ui_frag);
DECLARE_RESOURCE(amethyst_gl_shaders_uifont_vert);
DECLARE_RESOURCE(amethyst_gl_shaders_uifont_frag);
DECLARE_RESOURCE(amethyst_gl_shaders_fb_vert);
DECLARE_RESOURCE(amethyst_gl_shaders_fb_frag);
DECLARE_RESOURCE(amethyst_gl_science_fixed_vert);
DECLARE_RESOURCE(amethyst_gl_science_colorizer_frag);

namespace amethyst::client {

namespace {

constexpr std::size_t MAX_ATTRIBUTES = 3;

struct MeshGL final : public Mesh
{
    explicit MeshGL(Renderer& owner) : Mesh(owner), vao(std::make_unique<VertexArray>()) {}
    ~MeshGL() override { dispose(); }

    void release() override
    {
        vao.reset();
        buffers.clear();
    }

    std::unique_ptr<VertexArray>              vao;
    std::vector<std::unique_ptr<ArrayBuffer>> buffers;
    GLsizei                                   count = 0;
};

struct TextureGL final : public Texture
{
    explicit TextureGL(Renderer& owner) : Texture(owner), texture(std::make_unique<GLTexture>()) {}
    ~TextureGL() override { dispose(); }

    void release() override { texture.reset(); }

    std::unique_ptr<GLTexture> texture;
};

struct EyeTarget
{
    explicit EyeTarget(const std::string& name) : framebuffer(name) {}

    FrameBuffer  framebuffer;
    GLTexture    color;
    RenderBuffer depth;
};

struct Program
{
    Program(const lib::Resource& vert, const lib::Resource& frag) : shaders(vert, frag)
    {
        shaders.bindUniformBlock("Draw", 0);
    }

    ShaderProgram shaders;
};

auto gl_topology(Topology topology) -> GLenum
{
    switch (topology)
    {
        case Topology::Points:        return GL_POINTS;
        case Topology::Lines:         return GL_LINES;
        case Topology::LineStrip:     return GL_LINE_STRIP;
        case Topology::Triangles:     return GL_TRIANGLES;
        case Topology::TriangleStrip: return GL_TRIANGLE_STRIP;
    }
    throw std::invalid_argument("Unknown topology");
}

void set_capability(GLenum capability, bool enable)
{
    if (enable)
        glEnable(capability);
    else
        glDisable(capability);
}

} // namespace


struct RendererGL::Objects
{
    Objects()
     : eyes{EyeTarget("left"), EyeTarget("right")},
       stars(LOAD_RESOURCE(amethyst_gl_shaders_baseline_vert, Global.dir_shaders, "baseline.vert"),
             LOAD_RESOURCE(amethyst_gl_shaders_baseline_frag, Global.dir_shaders, "baseline.frag")),
       lines(LOAD_RESOURCE(amethyst_gl_shaders_hud_vert, Global.dir_shaders, "hud.vert"),
             LOAD_RESOURCE(amethyst_gl_shaders_hud_frag, Global.dir_shaders, "hud.frag")),
       model(LOAD_RESOURCE(amethyst_gl_shaders_model_vert, Global.dir_shaders, "model.vert"),
             LOAD_RESOURCE(amethyst_gl_shaders_model_frag, Global.dir_shaders, "model.frag")),
       flat(LOAD_RESOURCE(amethyst_gl_shaders_ui_vert, Global.dir_shaders, "ui.vert"),
            LOAD_RESOURCE(amethyst_gl_shaders_ui_frag, Global.dir_shaders, "ui.frag")),
       text(LOAD_RESOURCE(amethyst_gl_shaders_uifont_vert, Global.dir_shaders, "uifont.vert"),
            LOAD_RESOURCE(amethyst_gl_shaders_uifont_frag, Global.dir_shaders, "uifont.frag")),
       colormap(LOAD_RESOURCE(amethyst_gl_science_fixed_vert, Global.dir_shaders, "fixed.vert"),
                LOAD_RESOURCE(amethyst_gl_science_colorizer_frag, Global.dir_shaders, "colorizer.frag")),
       screen(LOAD_RESOURCE(amethyst_gl_shaders_fb_vert, Global.dir_shaders, "fb.vert"),
              LOAD_RESOURCE(amethyst_gl_shaders_fb_frag, Global.dir_shaders, "fb.frag")),
       screen_eye(screen.GetUniformLocation("eye"))
    {
        glGenBuffers(1, &uniforms);
        glBindBufferBase(GL_UNIFORM_BUFFER, 0, uniforms);

        // Two triangles covering the window
        static const std::array<GLfloat, 18> quad = {
            -1.0f, -1.0f, 0.0f,
             1.0f, -1.0f, 0.0f,
            -1.0f,  1.0f, 0.0f,
            -1.0f,  1.0f, 0.0f,
             1.0f, -1.0f, 0.0f,
             1.0f,  1.0f, 0.0f,
        };
        screen_vao.bind();
        screen_vertices.data(sizeof(quad), quad.data(), GL_STATIC_DRAW);
        glEnableVertexAttribArray(0);
        glVertexAttribPointer(0, 3, GL_FLOAT, 0, 0, nullptr);

        const std::uint32_t pixel = 0xffffffff;
        white.image2D(0, GL_RGBA8, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, &pixel);
        white.filter(GL_NEAREST, GL_NEAREST);
    }

    ~Objects()
    {
        glDeleteBuffers(1, &uniforms);
    }

    auto program(Pipeline pipeline) -> ShaderProgram&
    {
        switch (pipeline)
        {
            case Pipeline::Stars:    return stars.shaders;
            case Pipeline::Lines:    return lines.shaders;
            case Pipeline::Model:    return model.shaders;
            case Pipeline::Flat:     return flat.shaders;
            case Pipeline::Text:     return text.shaders;
            case Pipeline::Colormap: return colormap.shaders;
        }
        throw std::invalid_argument("Unknown pipeline");
    }

    std::array<EyeTarget, 2> eyes;

    Program stars, lines, model, flat, text, colormap;

    ShaderProgram             screen;
    ShaderProgram::UniformHDL screen_eye;
    VertexArray               screen_vao;
    ArrayBuffer               screen_vertices;

    // Vertices that are only used once
    VertexArray                             stream_vao;
    std::array<ArrayBuffer, MAX_ATTRIBUTES> stream_buffers;

    GLuint    uniforms = 0;
    GLTexture white;  // For models without a texture
};


RendererGL::RendererGL(const std::string& title, unsigned int width, unsigned int height)
 : Renderer(glm::dmat4(1.0))
{
    // Request opengl 3.3 context.
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, SDL_GL_CONTEXT_DEBUG_FLAG);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);

    // Set the minimum requirements for the OpenGL window
    SDL_GL_SetAttribute( SDL_GL_RED_SIZE, 8 );
    SDL_GL_SetAttribute( SDL_GL_GREEN_SIZE, 8 );
    SDL_GL_SetAttribute( SDL_GL_BLUE_SIZE, 8 );
    SDL_GL_SetAttribute( SDL_GL_ALPHA_SIZE, 8 );
    SDL_GL_SetAttribute( SDL_GL_BUFFER_SIZE, 24 );
    SDL_GL_SetAttribute( SDL_GL_DEPTH_SIZE, 24 );
    SDL_GL_SetAttribute( SDL_GL_DOUBLEBUFFER, 1 );
    SDL_GL_SetAttribute( SDL_GL_MULTISAMPLEBUFFERS, 1);
    SDL_GL_SetAttribute( SDL_GL_MULTISAMPLESAMPLES, 4);

    // The destructor doesn't run if we throw.
    try
    {
        window_ = SDL_CreateWindow(title.c_str(), static_cast<int>(width), static_cast<int>(height), SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE);
        if (!window_)
            throw std::runtime_error(std::string("Couldn't open an OpenGL window: ") + SDL_GetError());

        context_ = SDL_GL_CreateContext(window_);
        if (!context_)
            throw std::runtime_error(std::string("Couldn't create an OpenGL 3.3 context: ") + SDL_GetError());

        opengl_setup();
        gl_ = std::make_unique<Objects>();
        resize(width, height);
        opengl_check_errors("renderer setup");
    }
    catch (...)
    {
        destroy();
        throw;
    }
}


RendererGL::~RendererGL()
{
    destroy();
}


void RendererGL::destroy()
{
    release_resources();
    gl_.reset();
    if (context_)
        SDL_GL_DestroyContext(context_);
    if (window_)
        SDL_DestroyWindow(window_);
}


auto RendererGL::device_name() const -> std::string
{
    return reinterpret_cast<const char*>(glGetString(GL_RENDERER));
}


auto RendererGL::create_mesh(Pipeline pipeline, std::initializer_list<VertexStream> streams) -> std::unique_ptr<Mesh>
{
    auto mesh = std::make_unique<MeshGL>(*this);
    mesh->count = static_cast<GLsizei>(vertex_count(pipeline, streams));
    mesh->vao->bind();

    const auto& attributes = pipeline_info(pipeline).attributes;
    for (GLuint i = 0; const auto& stream : streams)
    {
        const auto& buffer = mesh->buffers.emplace_back(std::make_unique<ArrayBuffer>());
        buffer->data(stream.bytes(), stream.data, GL_STATIC_DRAW);
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, static_cast<GLint>(attributes[i]), GL_FLOAT, GL_FALSE, 0, nullptr);
        i++;
    }
    return mesh;
}


auto RendererGL::create_texture(TextureFormat format, unsigned int width, unsigned int height,
                                const void* data, bool mipmaps) -> std::unique_ptr<Texture>
{
    auto result = std::make_unique<TextureGL>(*this);
    const GLTexture& texture = *result->texture;

    switch (format)
    {
        case TextureFormat::R8:    texture.image2D(0, GL_R8, width, height, GL_RED, GL_UNSIGNED_BYTE, data); break;
        case TextureFormat::RGBA8: texture.image2D(0, GL_RGBA8, width, height, GL_RGBA, GL_UNSIGNED_BYTE, data); break;
        case TextureFormat::R32F:  texture.image2D(0, GL_R32F, width, height, GL_RED, GL_FLOAT, data); break;
    }

    const GLint filter = (format == TextureFormat::R32F) ? GL_NEAREST : GL_LINEAR;
    texture.filter(mipmaps ? GL_LINEAR_MIPMAP_LINEAR : filter, filter);
    if (mipmaps)
        glGenerateMipmap(GL_TEXTURE_2D);

    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return result;
}


void RendererGL::resize(unsigned int width, unsigned int height)
{
    width_  = std::max(width, 1u);
    height_ = std::max(height, 1u);
    opengl_change_aspect(static_cast<GLsizei>(width_), static_cast<GLsizei>(height_));

    for (auto& eye : gl_->eyes)
    {
        eye.framebuffer.bind();

        eye.color.image2D(0, GL_RGBA, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_), GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
        eye.color.filter(GL_LINEAR, GL_LINEAR);  // Keeps thin lines when stereo halves the height

        eye.depth.bind();
        eye.depth.setStorage(GL_DEPTH_COMPONENT, width_, height_);

        eye.framebuffer.attachDepth(eye.depth);
        eye.framebuffer.attachColor0(eye.color, 0);
    }

    // Set Framebuffer back to screen
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}


auto RendererGL::begin_frame() -> bool
{
    return true;
}


void RendererGL::begin_eye(unsigned int eye)
{
    gl_->eyes.at(eye).framebuffer.bind();

    // Clear the window with current clearing color.  Depth is only cleared when it can be written.
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
}


void RendererGL::use(Pipeline pipeline, std::span<const std::byte> uniforms, const Texture* texture)
{
    const PipelineInfo& info = pipeline_info(pipeline);
    set_capability(GL_DEPTH_TEST, info.depth);
    set_capability(GL_CULL_FACE, info.cull);
    set_capability(GL_BLEND, info.blend);

    gl_->program(pipeline).use();

    glBindBuffer(GL_UNIFORM_BUFFER, gl_->uniforms);
    glBufferData(GL_UNIFORM_BUFFER, static_cast<GLsizeiptr>(uniforms.size()), uniforms.data(), GL_STREAM_DRAW);

    if (info.textured)
    {
        glActiveTexture(GL_TEXTURE0);
        (texture ? *static_cast<const TextureGL*>(texture)->texture : gl_->white).bind();
    }

    if (pipeline == Pipeline::Stars)
        glPointSize(2);
}


void RendererGL::draw_mesh(Pipeline pipeline, Topology topology, const Mesh& mesh, std::span<const std::byte> uniforms,
                           const Texture* texture)
{
    const auto& gl_mesh = static_cast<const MeshGL&>(mesh);
    use(pipeline, uniforms, texture);
    gl_mesh.vao->bind();
    glDrawArrays(gl_topology(topology), 0, gl_mesh.count);
}


void RendererGL::draw_streams(Pipeline pipeline, Topology topology, std::span<const VertexStream> streams,
                              std::span<const std::byte> uniforms, const Texture* texture)
{
    const auto count = static_cast<GLsizei>(vertex_count(pipeline, streams));
    if (count == 0)
        return;

    use(pipeline, uniforms, texture);
    gl_->stream_vao.bind();

    const auto& attributes = pipeline_info(pipeline).attributes;
    for (GLuint i = 0; i < MAX_ATTRIBUTES; i++)
    {
        if (i >= streams.size())
        {
            glDisableVertexAttribArray(i);
            continue;
        }
        gl_->stream_buffers[i].data(streams[i].bytes(), streams[i].data, GL_STREAM_DRAW);
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, static_cast<GLint>(attributes[i]), GL_FLOAT, GL_FALSE, 0, nullptr);
    }
    glDrawArrays(gl_topology(topology), 0, count);
}


void RendererGL::end_frame(bool stereo, Screenshot* screenshot)
{
    // Display SBS
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDepthMask(GL_TRUE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);

    gl_->screen.use();
    gl_->screen_vao.bind();
    glActiveTexture(GL_TEXTURE0);

    const glm::vec2 CTR(0.0f, 0.0f);
    const glm::vec2 TOP(0.0f, 1.0f);
    const glm::vec2 BOT(0.0f,-1.0f);

    gl_->screen.Uniform2f(gl_->screen_eye, stereo ? TOP : CTR);
    gl_->eyes[0].color.bind();
    glDrawArrays(GL_TRIANGLES, 0, 6);

    if (stereo)
    {
        gl_->screen.Uniform2f(gl_->screen_eye, BOT);
        gl_->eyes[1].color.bind();
        glDrawArrays(GL_TRIANGLES, 0, 6);
    }

    if (screenshot)
    {
        const std::size_t row = std::size_t{width_}*4;
        screenshot->width  = width_;
        screenshot->height = height_;
        screenshot->rgba.resize(row*height_);

        std::vector<std::uint8_t> pixels(row*height_);
        glPixelStorei(GL_PACK_ALIGNMENT, 1);
        glReadPixels(0, 0, static_cast<GLsizei>(width_), static_cast<GLsizei>(height_), GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        for (std::size_t y = 0; y < height_; y++)  // OpenGL starts at the bottom
            std::ranges::copy_n(pixels.begin() + static_cast<std::ptrdiff_t>((height_ - 1 - y)*row), static_cast<std::ptrdiff_t>(row),
                                screenshot->rgba.begin() + static_cast<std::ptrdiff_t>(y*row));
    }

    // Do the buffer Swap
    SDL_GL_SwapWindow(window_);

    while (const GLenum error = glGetError())
        Global.log.add("OpenGL Error Detected: " + std::to_string(error));
}

} // namespace amethyst::client
