/***********************************************************************
 Amethyst-GL
  - Starfield rendering implementation

 Authors (c):
 2006-2020 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "stars.h"
#include "global.h"

#include "lib/physics.h"
#include "renderer.h"

#include "glm/glm.hpp"
#include "glm/gtc/matrix_transform.hpp"

#include <errno.h>  //
#include <iostream>
#include <string>
#include <cmath>
#include <memory>
#include <vector>

namespace amethyst {
namespace client {

using lib::Cartesian_Vector;
using lib::Spherical_Vector;
using lib::Resource;

typedef struct
{
    float ra;
    float de;
    float bt;
    float vt;
    float x,y,z;
    unsigned char type;
    float alpha;
} _star_data;

// Storage object for starlist
static std::unique_ptr<Mesh> star_mesh;

static const float spectral_class[7][4] =
{   {'O',0.61,0.69,1.00}, // 30,000 - 60,000 K - Blue
    {'B',0.67,0.74,1.00},
    {'A',0.80,0.83,1.00},
    {'F',1.00,0.96,1.00},
    {'G',1.00,0.96,0.93},
    {'K',1.00,0.82,0.64},
    {'M',1.00,0.80,0.41}
};

void stars_load(const Resource &res)
{
    float V, BV;
    unsigned int entries = 0;

    auto sptr = res.getIStreamPtr();

    std::string line;
    std::getline(*sptr, line);

    sscanf(line.c_str(), "%d\n", &entries);

    std::vector<_star_data> star(entries);

    unsigned int i;

    for (i = 0; std::getline(*sptr, line) && i<entries; i++)
    {
        sscanf(line.c_str(), "%f,%f,%f,%f\n", &star[i].ra, &star[i].de, &star[i].bt, &star[i].vt);

        //printf("%f,%f,%f,%f\n", star[i].ra, star[i].de, star[i].bt, star[i].vt);

        // Determine Brightness from Magnitude Data
        V  = star[i].vt - 0.090f * ( star[i].bt - star[i].vt );
        star[i].alpha = 1.0f - ( (V-0.2f) /6.0f);

        // Determine Spectral Class from Magnitude Data
        BV = 0.850f * (star[i].bt-star[i].vt);
        if( BV < -0.30)      // O
            star[i].type = 0;
        else if (BV < 0.0)   // B
            star[i].type = 1;
        else if (BV < 0.31)  // A
            star[i].type = 2;
        else if (BV < 0.59)  // F
            star[i].type = 3;
        else if (BV < 0.82)  // G
            star[i].type = 4;
        else if (BV < 1.41)  // K
            star[i].type = 5;
        else star[i].type = 6; // M
    }

    if (i != entries) {
        printf("ERROR: Star file appears corrupted: Got (%i), expected (%i)\n", i, entries);
        entries = i;
    }

    printf("Loaded %d stars from file: %s\n", entries, res.name().c_str());

    //Create Display List
    std::vector<glm::vec4> star_vertex(entries);
    std::vector<glm::vec4> star_color(entries);

    for (unsigned int i = 0; i<entries; i++)
    {
        const Cartesian_Vector temp = lib::phys_alias_transform (Spherical_Vector(star[i].ra*M_PI/180.0, (star[i].de + 90.0)*M_PI/180.0, 10000.0));

        const float *color = spectral_class[star[i].type];
        star_color[i] = glm::vec4(color[1], color[2], color[3], star[i].alpha);
        star_vertex[i] = glm::vec4(temp.x, temp.y, temp.z, 1.0);
    }

    star_mesh = Global.renderer->create_mesh(Pipeline::Stars, {star_vertex, star_color});
}


void stars_free(void)
{
    star_mesh.reset();
}


void stars_render(const glm::dmat4 &projMatrix, const glm::dmat4 &viewMatrix)
{
    if (!star_mesh)
        return;

    const StarUniforms uniforms = {Global.renderer->mvp(projMatrix, viewMatrix)};
    Global.renderer->draw(Pipeline::Stars, Topology::Points, *star_mesh, uniforms);
}

} // namespace client
} // namespace amethyst
