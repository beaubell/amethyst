/***********************************************************************
 Amethyst-lib
  - CPU compute backend

 Authors (c):
 2026 Beau V.C. Bellamy (bellamy.beau@gmail.com)
 ***********************************************************************/

#include "compute_cpu.h"
#include "physics.h"

#include <algorithm>
#include <cmath>
#include <stdexcept>

namespace amethyst::lib {

void ComputeCPU::allocate(const ComputeLayout& layout)
{
    layout_ = layout;
    mass_.assign(layout.objects, 0.0);
    for (State* s : {&current_, &k1_, &k2_, &k3_, &k4_, &tmp_})
    {
        s->position.assign(layout.objects, {});
        s->velocity.assign(layout.objects, {});
    }
    history_.position.assign(layout.objects * layout.timesteps, {});
    history_.velocity.assign(layout.objects * layout.timesteps, {});
    hist_distance_.assign(layout.objects * layout.timesteps, 0.0);
}


void ComputeCPU::upload(std::span<const double> mass,
                        std::span<const Cartesian_Vector> position,
                        std::span<const Cartesian_Vector> velocity)
{
    std::ranges::copy(mass, mass_.begin());
    std::ranges::copy(position, current_.position.begin());
    std::ranges::copy(velocity, current_.velocity.begin());
}


void ComputeCPU::download(std::span<Cartesian_Vector> position, std::span<Cartesian_Vector> velocity)
{
    std::ranges::copy(current_.position, position.begin());
    std::ranges::copy(current_.velocity, velocity.begin());
}


void ComputeCPU::derivative(const State& state, double dt, bool gravity, State& k) const
{
    for (std::size_t i = 0; i < layout_.objects; i++)
    {
        const auto& p = state.position[i];
        double ax = 0.0, ay = 0.0, az = 0.0;

        for (std::size_t j = 0; gravity && j < layout_.significant; j++)
        {
            if (i == j)
                continue;

            const double dx = state.position[j].x - p.x;
            const double dy = state.position[j].y - p.y;
            const double dz = state.position[j].z - p.z;
            const double r2 = dx*dx + dy*dy + dz*dz;
            const double s  = mass_[j] / (r2 * std::sqrt(r2));
            ax += dx*s;
            ay += dy*s;
            az += dz*s;
        }

        k.position[i] = state.velocity[i] * dt;
        k.velocity[i] = Cartesian_Vector(ax, ay, az) * (G * dt);
    }
}


void ComputeCPU::step(const StepParams& params)
{
    const std::size_t n = layout_.objects;

    // out = current + k*scale
    auto advance = [&](const State& k, double scale, State& out)
    {
        for (std::size_t i = 0; i < n; i++)
        {
            out.position[i] = current_.position[i] + k.position[i] * scale;
            out.velocity[i] = current_.velocity[i] + k.velocity[i] * scale;
        }
    };

    for (unsigned int s = 0; s < params.count; s++)
    {
        derivative(current_, params.dt, params.gravity, k1_);

        // Without gravity velocity is constant and a single stage is exact.
        if (!params.rk4 || !params.gravity)
        {
            advance(k1_, 1.0, current_);
            continue;
        }

        advance(k1_, 0.5, tmp_);
        derivative(tmp_, params.dt, true, k2_);
        advance(k2_, 0.5, tmp_);
        derivative(tmp_, params.dt, true, k3_);
        advance(k3_, 1.0, tmp_);
        derivative(tmp_, params.dt, true, k4_);

        for (std::size_t i = 0; i < n; i++)
        {
            current_.position[i] += (k1_.position[i] + k2_.position[i]*2.0 + k3_.position[i]*2.0 + k4_.position[i]) / 6.0;
            current_.velocity[i] += (k1_.velocity[i] + k2_.velocity[i]*2.0 + k3_.velocity[i]*2.0 + k4_.velocity[i]) / 6.0;
        }
    }
}


void ComputeCPU::history_store(std::size_t index, std::optional<std::size_t> rotate_ref)
{
    const std::size_t row = index * layout_.objects;

    double c = 1.0, s = 0.0;
    if (rotate_ref)
    {
        const auto& ref = current_.position.at(*rotate_ref);
        const double r = std::hypot(ref.x, ref.y);
        if (r > 0.0)
        {
            c = ref.y / r;
            s = ref.x / r;
        }
    }

    for (std::size_t i = 0; i < layout_.objects; i++)
    {
        const auto& p = current_.position[i];
        history_.position[row + i] = Cartesian_Vector(p.x*c - p.y*s, p.x*s + p.y*c, p.z);
        history_.velocity[row + i] = current_.velocity[i];
    }
}


void ComputeCPU::history_restore(std::size_t index)
{
    const auto row = static_cast<std::ptrdiff_t>(index * layout_.objects);
    std::copy_n(history_.position.begin() + row, layout_.objects, current_.position.begin());
    std::copy_n(history_.velocity.begin() + row, layout_.objects, current_.velocity.begin());
}


void ComputeCPU::history_fill_distance()
{
    for (std::size_t t = 0; t < layout_.timesteps; t++)
        for (std::size_t i = 0; i < layout_.objects; i++)
            hist_distance_[t*layout_.objects + i] = phys_distance(history_.position[i], history_.position[t*layout_.objects + i]);
}


void ComputeCPU::history_write(std::span<const Cartesian_Vector> position, std::span<const Cartesian_Vector> velocity)
{
    std::ranges::copy(position, history_.position.begin());
    std::ranges::copy(velocity, history_.velocity.begin());
}


void ComputeCPU::history_read(std::span<Cartesian_Vector> position,
                              std::span<Cartesian_Vector> velocity,
                              std::span<double> distance)
{
    std::ranges::copy(history_.position, position.begin());
    std::ranges::copy(history_.velocity, velocity.begin());
    std::ranges::copy(hist_distance_, distance.begin());
}


void ComputeCPU::potential(const PotentialPlane& plane, std::span<float> out)
{
    const auto mix = [](const Cartesian_Vector& a, const Cartesian_Vector& b, double t) { return a*(1.0 - t) + b*t; };

    for (std::uint32_t y = 0; y < plane.height; y++)
    {
        const double v = (y + 0.5) / plane.height;
        for (std::uint32_t x = 0; x < plane.width; x++)
        {
            const double u = (x + 0.5) / plane.width;
            const auto   p = mix(mix(plane.corners[0], plane.corners[1], u), mix(plane.corners[3], plane.corners[2], u), v);

            double sum = 0.0;
            for (std::size_t i = 0; i < layout_.objects; i++)
            {
                const Cartesian_Vector& object = current_.position[i];
                const double dx = object.x - p.x, dy = object.y - p.y, dz = object.z - p.z;
                sum += mass_[i] / std::sqrt(dx*dx + dy*dy + dz*dz);
            }

            out[static_cast<std::size_t>(y)*plane.width + x] = static_cast<float>(G*sum);
        }
    }
}

} // namespace amethyst::lib
