#pragma once
/***********************************************************************
 Amethyst-GL
  - OpenGL texture wrapper

 Authors (c):
 2006-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "opengl.h"

namespace amethyst::client {

class GLTexture
{
  public:
    typedef unsigned int TextureHDL;
    typedef unsigned int TextureType;

    explicit GLTexture(TextureType type = GL_TEXTURE_2D);
    ~GLTexture();

    GLTexture(const GLTexture&) = delete;
    GLTexture& operator=(const GLTexture&) = delete;

    TextureHDL operator ()() const;

    void bind() const;
    void filter(GLint min, GLint mag) const;
    void image2D(GLint level, GLint internalFormat, GLsizei width, GLsizei height, GLenum format, GLenum type, const GLvoid* data) const;

  private:
    // Texture handle
    TextureHDL texture_;

    // GLenum type
    TextureType type_;
};

} // namespace amethyst::client
