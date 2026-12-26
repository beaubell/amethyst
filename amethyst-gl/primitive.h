#pragma once

/***********************************************************************
 Amethyst-GL
  - OpenGL Primitive Object Handling declaration

 Authors (c):
 2016 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "renderer.h"
#include "texture.h"

#include "lib/types.h"        //TransMatrix

#include "yaml-cpp/node/node.h"

#include <memory>
#include <string>
#include <vector>

namespace amethyst {
namespace client {

class MaterialInfo {
  public:
    glm::vec3 Ka = glm::vec3(0.0f, 0.0f, 0.0f);
    glm::vec3 Kd = glm::vec3(1.0f, 1.0f, 1.0f);
    glm::vec3 Ks = glm::vec3(1.0f, 1.0f, 1.0f);
    float Shininess = 100.0f;

    MaterialInfo() = default;
    MaterialInfo(YAML::Node ymatinfo);
};


class Primitive
{
  public:
    typedef std::shared_ptr<Primitive> sptr;
    typedef std::weak_ptr<Primitive>   wptr;

    typedef glm::vec3 vertex_type;
    typedef glm::vec2 texcoord_type;
    typedef glm::vec3 normal_type;

    Primitive(const std::string& name, Topology topology);
    virtual ~Primitive();
    void render(const TransMatrix& m_proj, const TransMatrix& m_view, const TransMatrix& m_model);

    /// Send the vertices to the GPU.  Call this after adding all of them.
    void upload();
    void clear();

    void setName(const std::string& name);
    const std::string& getName();

    void addVertex(const vertex_type &vertex, const texcoord_type &texcoord, const normal_type normal);
    void setMaterial(const MaterialInfo& matinfo);
    void setTexture(Texture::sptr texturein);

  private:
    std::string name_;
    Topology topology_;

    std::vector<vertex_type> _vertii;
    std::vector<texcoord_type> _texcoords;
    std::vector<normal_type> _normals;

    MaterialInfo matinfo_;
    Texture::sptr _texture;
    std::unique_ptr<Mesh> mesh_;
};


class Triangles : public Primitive
{
  public:
    typedef std::shared_ptr<Triangles> sptr;
    typedef std::weak_ptr<Triangles>   wptr;

    Triangles();
};


class TriangleStrip : public Primitive
{
  public:
    typedef std::shared_ptr<TriangleStrip> sptr;
    typedef std::weak_ptr<TriangleStrip>   wptr;

    TriangleStrip();
};


} // namespace client
} // namsspace amethyst
