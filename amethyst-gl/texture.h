#pragma once

/***********************************************************************
 Amethyst-GL
  - Texture loading and processing function prototypes

 Authors (c):
 2006      Jason A. Guild    (aguild@gmail.com)
 2006-2020 Beau V.C. Bellamy (beau@bellamy.beau@gmail.com)
 ***********************************************************************/

#include "renderer.h"
#include "lib/resource.h"

#include <string>

namespace amethyst::client {

/// Load a 24 bit BMP file from the textures directory.  Textures that are still in use are shared.
Texture::sptr texture_load(const std::string &texture_name);

} // namespace amethyst::client
