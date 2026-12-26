/***********************************************************************
 Amethyst-GL
  - Texture loading and processing function implimentations

 Authors (c):
 2006      Jason A. Guild    (aguild@gmail.com)
 2006-2026 Beau V.C. Bellamy (beau@bellamy.beau@gmail.com)
 ***********************************************************************/

#include "texture.h"

#include "global.h"

#include <iostream>
#include <stdexcept>
#include <unordered_map>
#include <vector>

namespace amethyst::client {

using lib::Resource;

static std::unordered_map<std::string, Texture::wptr> textures;


/// Convert a BMP file to RGBA
static std::vector<std::uint8_t> load_bmp(const Resource& res, unsigned int& width, unsigned int& height)
{
    const size_t BMP_DATA_OFF = 10;
    const size_t BMP_WIDTH_OFF = 18;
    const size_t BMP_HEIGHT_OFF = 22;
    const size_t BMP_NPLANES_OFF = 26;
    const size_t BMP_NBPP_OFF = 28;
    const size_t BMP_HEADER_SIZE = 54;

    if (res.size() < BMP_HEADER_SIZE || res[0] != 'B' || res[1] != 'M')
        throw std::runtime_error(res.name() + " is not a BMP file");

    // Parse Header
    const size_t offset = SDL_Swap32LE(res.getUInt32(BMP_DATA_OFF));
    const unsigned int planes = SDL_Swap16LE(res.getUInt16(BMP_NPLANES_OFF));
    const unsigned int bpp = SDL_Swap16LE(res.getUInt16(BMP_NBPP_OFF));
    width = SDL_Swap32LE(res.getUInt32(BMP_WIDTH_OFF));
    height = SDL_Swap32LE(res.getUInt32(BMP_HEIGHT_OFF));

    if (planes != 1 || bpp != 24)
        throw std::runtime_error(res.name() + " is not a 24 bit BMP file");

    // Rows are padded to a multiple of 4 bytes
    const size_t stride = (static_cast<size_t>(width)*3 + 3) & ~static_cast<size_t>(3);
    if (width == 0 || height == 0 || width > 65536 || height > 65536 || res.size() < offset + stride*height)
        throw std::runtime_error(res.name() + " is damaged, or not a bottom-up BMP file");

    std::vector<std::uint8_t> pixels;
    pixels.reserve(static_cast<size_t>(width)*height*4);
    for (size_t y = 0; y < height; y++)
        for (size_t x = 0; x < width; x++)
        {
            const char* bgr = &res[offset + y*stride + x*3];
            pixels.insert(pixels.end(), {static_cast<std::uint8_t>(bgr[2]), static_cast<std::uint8_t>(bgr[1]),
                                         static_cast<std::uint8_t>(bgr[0]), 255});
        }

    std::cout << "Loaded BMP " << bpp << "bit (" << width << "x" << height << "): " << res.name() << std::endl;
    return pixels;
}


Texture::sptr texture_load(const std::string &texture_name)
{
    if (auto texture = textures[texture_name].lock())
        return texture;

    unsigned int width = 0, height = 0;
    const auto pixels = load_bmp(Resource(Global.dir_textures, texture_name), width, height);

    Texture::sptr texture = Global.renderer->create_texture(TextureFormat::RGBA8, width, height, pixels.data(), true);
    textures[texture_name] = texture;
    return texture;
}

} // namespace amethyst::client
