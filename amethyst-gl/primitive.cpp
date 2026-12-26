/***********************************************************************
 Amethyst-GL
  - OpenGL Primitive Object Handling implementations

 Authors (c):
 2016 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "primitive.h"

#include "global.h" //FIXME

#include "yaml-cpp/yaml.h"

namespace amethyst {
namespace client {

MaterialInfo::MaterialInfo(YAML::Node ymatinfo)
{
    const auto read_color = [&ymatinfo](const char* key, glm::vec3& color)
    {
        const YAML::Node node = ymatinfo[key];
        if (node.IsDefined() && node.IsSequence() && node.size() == 3)
            for (int i = 0; i < 3; i++)
                color[i] = node[i].as<float>();
    };
    read_color("ambient", Ka);
    read_color("diffuse", Kd);
    read_color("specular", Ks);

    const YAML::Node yshininess = ymatinfo["shininess"];
    if (yshininess.IsDefined() && yshininess.IsScalar())
        Shininess = yshininess.as<float>();
}


//
//
Primitive::Primitive(const std::string& name, Topology topology)
 : name_(name),
   topology_(topology)
{}

Primitive::~Primitive() = default;

void Primitive::setName(const std::string& name)
{
    name_ = name;
}

const std::string& Primitive::getName()
{
    return name_;
}

void Primitive::addVertex(const vertex_type &vertex, const texcoord_type &texcoord, const normal_type normal)
{
    _vertii.push_back(vertex);
    _texcoords.push_back(texcoord);
    _normals.push_back(normal);
}

void Primitive::setMaterial(const MaterialInfo& matinfo)
{
    matinfo_ = matinfo;
}

void Primitive::setTexture(Texture::sptr texturein)
{
    _texture = std::move(texturein);
}

void Primitive::upload()
{
    mesh_ = Global.renderer->create_mesh(Pipeline::Model, {_vertii, _normals, _texcoords});
}

void Primitive::clear()
{
    _vertii.clear();
    _texcoords.clear();
    _normals.clear();
}

void Primitive::render(const TransMatrix& m_proj, const TransMatrix& m_view, const TransMatrix& m_model)
{
    if (!mesh_)
        throw std::runtime_error("Vertices were not uploaded for primitive " + this->getName());

    const lib::Cartesian_Vector &reference = Global.obj_view->location;
    const TransMatrix m_modelview = m_view*m_model;

    ModelUniforms uniforms;
    uniforms.mvp        = Global.renderer->mvp(m_proj, m_modelview);
    uniforms.model_view = m_modelview;

    // TODO Dont hard code light to 0,0,0;
    uniforms.light_position  = m_modelview*glm::vec4(-reference.x, -reference.y, -reference.z, 1.0f);
    uniforms.light_intensity = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);

    uniforms.material_ambient  = glm::vec4(matinfo_.Ka, 1.0f);
    uniforms.material_diffuse  = glm::vec4(matinfo_.Kd, 1.0f);
    uniforms.material_specular = glm::vec4(matinfo_.Ks, matinfo_.Shininess);

    Global.renderer->draw(Pipeline::Model, topology_, *mesh_, uniforms, _texture.get());
}


//
//
Triangles::Triangles()
 : Primitive("Triangles", Topology::Triangles)
{}

TriangleStrip::TriangleStrip()
 : Primitive("TriangleStrip", Topology::TriangleStrip)
{}

} // namespace client
} // namespace amethyst
