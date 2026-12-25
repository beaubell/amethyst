/***********************************************************************
 Amethyst-GL
  - Text layout, with glyphs from a texture

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "font.h"

#include <ft2build.h>
#include FT_FREETYPE_H

#include <algorithm>
#include <bit>
#include <iostream>

namespace amethyst::client {

namespace {
constexpr unsigned int ATLAS_WIDTH = 512;
constexpr unsigned int PADDING     = 3;     // Keeps filtering from reaching the neighbours
constexpr float        BASELINE    = 9.0f;  // FIXME, should depend on the size of the font
}


Font::Font(Renderer& renderer, const std::string& path, unsigned int size)
{
    if (FT_Init_FreeType(&library_) || FT_New_Face(library_, path.c_str(), 0, &face_) || FT_Set_Char_Size(face_, 0, size*64, 0, 0))
    {
        std::cout << "Font: " << path << " did not load!!" << std::endl;
        return;
    }

    // Pack the glyphs in rows, from left to right
    std::vector<std::uint8_t> atlas;
    unsigned int x = PADDING, y = PADDING, row_height = 0;
    for (unsigned int c = 0; c < glyphs_.size(); c++)
    {
        Glyph& glyph = glyphs_[c];
        glyph.index = FT_Get_Char_Index(face_, c);
        if (FT_Load_Glyph(face_, glyph.index, FT_LOAD_NO_HINTING | FT_LOAD_RENDER))
            continue;

        const FT_GlyphSlot slot = face_->glyph;
        const FT_Bitmap& bitmap = slot->bitmap;
        glyph.advance = static_cast<float>(slot->advance.x)/64.0f;

        if (bitmap.pixel_mode != FT_PIXEL_MODE_GRAY || bitmap.width + 2*PADDING > ATLAS_WIDTH)
            continue;

        if (x + bitmap.width + PADDING > ATLAS_WIDTH)
        {
            x = PADDING;
            y += row_height + PADDING;
            row_height = 0;
        }
        row_height = std::max(row_height, bitmap.rows);
        atlas.resize(std::max<std::size_t>(atlas.size(), std::size_t{ATLAS_WIDTH}*(y + bitmap.rows + PADDING)));

        for (unsigned int row = 0; row < bitmap.rows; row++)
            std::copy_n(bitmap.buffer + static_cast<std::ptrdiff_t>(row)*bitmap.pitch, bitmap.width,
                        atlas.begin() + static_cast<std::ptrdiff_t>((y + row)*ATLAS_WIDTH + x));

        glyph.offset = {slot->bitmap_left, BASELINE - static_cast<float>(slot->bitmap_top)};
        glyph.size   = {bitmap.width, bitmap.rows};
        glyph.uv_min = {x, y};
        glyph.uv_max = glyph.uv_min + glyph.size;
        x += bitmap.width + PADDING;
    }

    const auto height = std::bit_ceil(static_cast<unsigned int>(atlas.size()/ATLAS_WIDTH));
    atlas.resize(std::size_t{ATLAS_WIDTH}*height);
    for (auto& glyph : glyphs_)
    {
        glyph.uv_min /= glm::vec2(ATLAS_WIDTH, height);
        glyph.uv_max /= glm::vec2(ATLAS_WIDTH, height);
    }

    texture_ = renderer.create_texture(TextureFormat::R8, ATLAS_WIDTH, height, atlas.data(), false);
    std::cout << "Font: " << path << " loaded" << std::endl;
}


Font::~Font()
{
    if (face_)
        FT_Done_Face(face_);
    if (library_)
        FT_Done_FreeType(library_);
}


auto Font::layout(const std::string& text) const -> TextGeometry
{
    TextGeometry result;
    if (!loaded())
        return result;

    result.positions.reserve(text.size()*6);
    result.texcoords.reserve(text.size()*6);

    float pen = 0.0f;
    for (std::size_t i = 0; i < text.size(); i++)
    {
        const Glyph& glyph = glyphs_[static_cast<unsigned char>(text[i])];

        if (glyph.size.x > 0.0f)
        {
            const glm::vec2 min = glm::vec2(pen, 0.0f) + glyph.offset;
            const glm::vec2 max = min + glyph.size;

            for (const glm::vec2 corner : {glm::vec2(0, 0), glm::vec2(0, 1), glm::vec2(1, 0),
                                           glm::vec2(0, 1), glm::vec2(1, 1), glm::vec2(1, 0)})
            {
                result.positions.push_back(glm::mix(min, max, corner));
                result.texcoords.push_back(glm::mix(glyph.uv_min, glyph.uv_max, corner));
            }
        }

        pen += glyph.advance;
        if (i + 1 < text.size() && FT_HAS_KERNING(face_))
        {
            FT_Vector kerning = {};
            FT_Get_Kerning(face_, glyph.index, glyphs_[static_cast<unsigned char>(text[i + 1])].index, FT_KERNING_UNFITTED, &kerning);
            pen += static_cast<float>(kerning.x)/64.0f;
        }
    }
    return result;
}

} // namespace amethyst::client
