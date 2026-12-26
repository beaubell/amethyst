/***********************************************************************
 Amethyst-GL
  - OpenGL texture wrapper

 Authors (c):
 2006-2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "texture_gl.h"

namespace amethyst::client {

GLTexture::GLTexture(TextureType type)
 : texture_(0),
   type_(type)
{
    glGenTextures(1, &texture_);
}


GLTexture::~GLTexture()
{
    glDeleteTextures(1, &texture_);
}


GLTexture::TextureHDL GLTexture::operator ()() const
{
    return texture_;
}


void GLTexture::bind() const
{
    glBindTexture(type_, texture_);
}


void GLTexture::filter(GLint min, GLint mag) const
{
    bind();
    glTexParameteri(type_, GL_TEXTURE_MIN_FILTER, min);
    glTexParameteri(type_, GL_TEXTURE_MAG_FILTER, mag);
}


void GLTexture::image2D(GLint level, GLint internalFormat, GLsizei width, GLsizei height, GLenum format, GLenum type, const GLvoid* data) const
{
    bind();
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    glTexImage2D(type_, level, internalFormat, width, height, 0, format, type, data);
}

} // namespace amethyst::client
