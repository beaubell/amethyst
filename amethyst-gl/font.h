#pragma once
/***********************************************************************
 Amethyst-GL
  - Text layout, with glyphs from a texture

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "renderer.h"

#include <array>
#include <memory>
#include <string>
#include <vector>

struct FT_FaceRec_;
struct FT_LibraryRec_;

namespace amethyst::client {

/// Triangles for Pipeline::Text, starting at the top left of the text with y pointing down
struct TextGeometry
{
    std::vector<glm::vec2> positions;
    std::vector<glm::vec2> texcoords;
};

class Font
{
  public:
    /// Draws nothing if the file can't be loaded, check with loaded().
    Font(Renderer& renderer, const std::string& path, unsigned int size);
    ~Font();

    Font(const Font&) = delete;
    Font& operator=(const Font&) = delete;

    [[nodiscard]] auto loaded() const -> bool { return texture_ != nullptr; }
    [[nodiscard]] auto texture() const -> const Texture* { return texture_.get(); }

    /// Every byte is one Latin-1 character.
    [[nodiscard]] auto layout(const std::string& text) const -> TextGeometry;

  private:
    struct Glyph
    {
        unsigned int index = 0;  // In the font file
        glm::vec2    offset  = {};  // From the pen to the top left corner
        glm::vec2    size    = {};
        glm::vec2    uv_min  = {};
        glm::vec2    uv_max  = {};
        float        advance = 0.0f;
    };

    FT_LibraryRec_*          library_ = nullptr;
    FT_FaceRec_*             face_    = nullptr;
    std::array<Glyph, 256>   glyphs_;
    std::unique_ptr<Texture> texture_;
};

} // namespace amethyst::client
