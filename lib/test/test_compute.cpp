//Link to Boost
#define BOOST_TEST_DYN_LINK

//Define our Module name (prints at testing)
#define BOOST_TEST_MODULE "ComputeBackendTests"

//VERY IMPORTANT - include this last
#include <boost/test/unit_test.hpp>
#include <boost/test/data/test_case.hpp>

#include "lib/compute.h"
#include "lib/physics.h"
#include "lib/ship.h"
#include "lib/test.h"
#include "lib/universe.h"
#ifdef AMETHYST_HAVE_VULKAN
#include "lib/compute_vulkan.h"
#endif

#include <cmath>
#include <cstdlib>
#include <random>

using namespace amethyst::lib;
namespace data = boost::unit_test::data;

namespace amethyst::lib {
std::ostream& boost_test_print_type(std::ostream& os, ComputeRuntime runtime) { return os << to_string(runtime); }
}

namespace compute_tests {

struct Bodies
{
    std::vector<double>           mass;
    std::vector<Cartesian_Vector> position;
    std::vector<Cartesian_Vector> velocity;
    std::size_t                   significant = 0;

    [[nodiscard]] auto size() const { return mass.size(); }
};

// A heavy central body, some planets, and massless probes.  More than one workgroup's worth.
auto make_system(std::size_t planets = 20, std::size_t probes = 180) -> Bodies
{
    std::mt19937_64 rng(42);
    std::uniform_real_distribution<double> radius(5.0e10, 5.0e11), angle(0.0, 2.0*M_PI), mass(1.0e23, 1.0e27), z(-1.0e9, 1.0e9);

    const double sun = 1.9891e30;
    Bodies b;
    b.significant = planets + 1;
    b.mass = {sun};
    b.position = {{}};
    b.velocity = {{}};
    for (std::size_t i = 0; i < planets + probes; i++)
    {
        const double r = radius(rng), a = angle(rng), v = std::sqrt(G*sun/r);
        b.mass.push_back(i < planets ? mass(rng) : 1.0);
        b.position.emplace_back(r*std::cos(a), r*std::sin(a), z(rng));
        b.velocity.emplace_back(-v*std::sin(a), v*std::cos(a), 0.0);
    }
    return b;
}

// Largest distance between corresponding vectors, relative to the largest vector.
auto relative_error(const std::vector<Cartesian_Vector>& a, const std::vector<Cartesian_Vector>& b) -> double
{
    double error = 0.0, scale = 0.0;
    for (std::size_t i = 0; i < a.size(); i++)
    {
        const double e = (a[i] - b[i]).magnitude();
        if (!(e <= error))  // NaN ends up here too
            error = e;
        if (std::isnan(e))
            return e;
        scale = std::max(scale, b[i].magnitude());
    }
    return scale > 0.0 ? error/scale : error;
}

// Creates the runtime under test, or skips if this machine has no driver for it.
struct Fixture
{
    std::unique_ptr<ComputeBackend> backend;

    explicit Fixture(ComputeRuntime runtime)
    {
        try
        {
            backend = make_compute_backend(runtime);
        }
        catch (const std::exception& ex)
        {
            const char* required = std::getenv("AMETHYST_TEST_REQUIRE_ALL");
            if (required && *required)
                BOOST_FAIL(to_string(runtime) << " is not usable: " << ex.what());
            BOOST_TEST_MESSAGE("SKIPPED, " << to_string(runtime) << " is not usable: " << ex.what());
        }
    }

    ~Fixture()
    {
#ifdef AMETHYST_HAVE_VULKAN
        if (const auto* vulkan = dynamic_cast<ComputeVulkan*>(backend.get()))
            BOOST_CHECK_EQUAL(vulkan->context().validation_errors(), 0);
#endif
    }

    explicit operator bool() const { return backend != nullptr; }
    auto operator->() const { return backend.get(); }

    void load(const Bodies& b, std::size_t timesteps = 4) const
    {
        backend->allocate({.objects = b.size(), .significant = b.significant, .timesteps = timesteps});
        backend->upload(b.mass, b.position, b.velocity);
    }

    auto state(const Bodies& b) const -> Bodies
    {
        Bodies out = b;
        backend->download(out.position, out.velocity);
        return out;
    }
};

auto run(ComputeBackend& backend, const Bodies& b, const StepParams& params) -> Bodies
{
    backend.allocate({.objects = b.size(), .significant = b.significant, .timesteps = 1});
    backend.upload(b.mass, b.position, b.velocity);
    backend.step(params);
    Bodies out = b;
    backend.download(out.position, out.velocity);
    return out;
}

const auto runtimes = data::make(compiled_compute_runtimes());

} // namespace compute_tests

using namespace compute_tests;


// ------------- Tests Follow --------------
BOOST_DATA_TEST_CASE ( test_transfer, runtimes, runtime )
{
    const Fixture backend(runtime);
    if (!backend) return;

    const Bodies in = make_system();
    backend.load(in);
    const Bodies out = backend.state(in);
    BOOST_CHECK_EQUAL(relative_error(out.position, in.position), 0.0);
    BOOST_CHECK_EQUAL(relative_error(out.velocity, in.velocity), 0.0);
}

BOOST_DATA_TEST_CASE ( test_matches_cpu, runtimes * data::make({false, true}), runtime, rk4 )
{
    const Fixture backend(runtime);
    if (!backend) return;

    const Bodies     in     = make_system();
    const StepParams params = {.dt = 600.0, .count = 200, .gravity = true, .rk4 = rk4};

    const Bodies out       = run(*backend.backend, in, params);
    const Bodies reference = run(*make_compute_backend(ComputeRuntime::CPU), in, params);

    BOOST_CHECK_GT(relative_error(reference.position, in.position), 1e-3);  // It did something
    BOOST_CHECK_SMALL(relative_error(out.position, reference.position), 1e-12);
    BOOST_CHECK_SMALL(relative_error(out.velocity, reference.velocity), 1e-12);
}

// A circular orbit returns to where it started, and with this step size RK4 should be precise.
BOOST_DATA_TEST_CASE ( test_circular_orbit, runtimes, runtime )
{
    const Fixture backend(runtime);
    if (!backend) return;

    const double r = 149.598e9, sun = 1.9891e30, v = std::sqrt(G*sun/r), period = 2.0*M_PI*r/v;
    Bodies in;
    in.mass = {sun, 1.0};
    in.position = {{}, {r, 0.0, 0.0}};
    in.velocity = {{}, {0.0, v, 0.0}};
    in.significant = 1;

    const unsigned int steps = 2000;
    const Bodies out = run(*backend.backend, in, {.dt = period/steps, .count = steps});
    BOOST_CHECK_SMALL(relative_error(out.position, in.position), 1e-9);
}

// Used to keep applying the last accelerations, or move at 1/6 speed if there weren't any.
BOOST_DATA_TEST_CASE ( test_gravity_off, runtimes * data::make({false, true}), runtime, warm )
{
    const Fixture backend(runtime);
    if (!backend) return;

    const Bodies in = make_system();
    backend.load(in);
    if (warm)
        backend->step({.dt = 60.0, .count = 10});
    const Bodies before = backend.state(in);

    backend->step({.dt = 60.0, .count = 100, .gravity = false});
    const Bodies after = backend.state(in);

    auto expected = before.position;
    for (std::size_t i = 0; i < in.size(); i++)
        expected[i] += before.velocity[i] * 6000.0;

    BOOST_CHECK_EQUAL(relative_error(after.velocity, before.velocity), 0.0);
    BOOST_CHECK_SMALL(relative_error(after.position, expected), 1e-13);
}

BOOST_DATA_TEST_CASE ( test_insignificant_objects, runtimes, runtime )
{
    const Fixture backend(runtime);
    if (!backend) return;

    // Heavy, but not counted as significant, so nothing may move
    Bodies in = make_system(4, 4);
    in.significant = 0;
    for (auto& v : in.velocity)
        v = {};

    const Bodies out = run(*backend.backend, in, {.dt = 600.0, .count = 10});
    BOOST_CHECK_EQUAL(relative_error(out.position, in.position), 0.0);
}

BOOST_DATA_TEST_CASE ( test_history_restore, runtimes, runtime )
{
    const Fixture backend(runtime);
    if (!backend) return;

    const Bodies in = make_system();
    backend.load(in);
    backend->history_store(2, std::nullopt);
    backend->step({.dt = 600.0, .count = 10});
    BOOST_CHECK_GT(relative_error(backend.state(in).position, in.position), 0.0);

    backend->history_restore(2);
    const Bodies out = backend.state(in);
    BOOST_CHECK_EQUAL(relative_error(out.position, in.position), 0.0);
    BOOST_CHECK_EQUAL(relative_error(out.velocity, in.velocity), 0.0);
}

BOOST_DATA_TEST_CASE ( test_history_rotation, runtimes, runtime )
{
    const Fixture backend(runtime);
    if (!backend) return;

    const std::size_t timesteps = 4, ref = 1;
    const Bodies in = make_system();
    const std::size_t n = in.size(), rows = n*timesteps;

    const auto record = [&](ComputeBackend& b, auto& history, std::vector<double>& distance)
    {
        b.allocate({.objects = n, .significant = in.significant, .timesteps = timesteps});
        b.upload(in.mass, in.position, in.velocity);
        for (std::size_t t = 0; t < timesteps; t++)
        {
            b.history_store(t, ref);
            b.step({.dt = 3600.0, .count = 20});
        }
        b.history_fill_distance();

        history.position.resize(rows);
        history.velocity.resize(rows);
        distance.resize(rows);
        b.history_read(history.position, history.velocity, distance);
    };

    Bodies out, reference;
    std::vector<double> out_distance, reference_distance;
    record(*backend.backend, out, out_distance);
    record(*make_compute_backend(ComputeRuntime::CPU), reference, reference_distance);

    // Looser than the integration itself, since OpenCL rotates using the driver's sin(), cos() and atan2()
    BOOST_CHECK_SMALL(relative_error(out.position, reference.position), 1e-10);
    BOOST_CHECK_SMALL(relative_error(out.velocity, reference.velocity), 1e-12);
    for (std::size_t i = 0; i < rows; i++)
        BOOST_REQUIRE_SMALL(std::abs(out_distance[i] - reference_distance[i]), 1e-7*5.0e11);  // OpenCL's distance() may be imprecise

    // The reference stays on the +y axis
    for (std::size_t t = 0; t < timesteps; t++)
    {
        const auto& p = out.position[t*n + ref];
        BOOST_CHECK_SMALL(p.x/p.y, 1e-10);
        BOOST_CHECK_GT(p.y, 0.0);
    }

    // Reading back what was written
    backend->history_write(reference.position, reference.velocity);
    backend->history_read(out.position, out.velocity, out_distance);
    BOOST_CHECK_EQUAL(relative_error(out.position, reference.position), 0.0);
    BOOST_CHECK_EQUAL(relative_error(out.velocity, reference.velocity), 0.0);
}

BOOST_DATA_TEST_CASE ( test_potential, runtimes, runtime )
{
    const Fixture backend(runtime);
    if (!backend) return;

    const Bodies in = make_system();
    // Not square, not a multiple of the workgroup size, and not touching any object
    const PotentialPlane plane = {.corners = {{{1.5e12, 1.5e12, 1.0e10}, {-1.5e12, 1.5e12, 1.0e10}, {-1.5e12, -1.5e12, 1.0e10}, {1.5e12, -1.5e12, 1.0e10}}},
                                  .width = 131, .height = 75};
    std::vector<float> out(plane.width*plane.height), reference(out.size());

    backend.load(in);
    backend->potential(plane, out);

    const auto cpu = make_compute_backend(ComputeRuntime::CPU);
    cpu->allocate({.objects = in.size(), .significant = in.significant, .timesteps = 1});
    cpu->upload(in.mass, in.position, in.velocity);
    cpu->potential(plane, reference);

    for (std::size_t i = 0; i < out.size(); i++)
        BOOST_REQUIRE_CLOSE_FRACTION(out[i], reference[i], 1e-6f);
}

BOOST_DATA_TEST_CASE ( test_universe, runtimes, runtime )
{
    if (!Fixture(runtime)) return;

    Universe universe;
    test_solarsystem(universe);
    const auto earth = universe.object_find("Object 2 (Earth)");
    universe.compute_setup(runtime);

    // Save and recall used to mix rotated positions with unrotated velocities
    const auto position = earth->location, velocity = earth->velocity;
    universe.history_store(0);
    universe.iterate(60.0, 100);
    BOOST_CHECK_EQUAL(universe.sim_time(), 6000.0);
    BOOST_CHECK_GT((earth->location - position).magnitude(), 1.0e8);
    universe.history_restore(0);
    BOOST_CHECK(earth->location == position);
    BOOST_CHECK(earth->velocity == velocity);
    BOOST_CHECK_EQUAL(universe.sim_time(), 0.0);
}

BOOST_AUTO_TEST_CASE ( test_auto_selection )
{
    BOOST_CHECK(make_compute_backend(ComputeRuntime::Auto, {.objects = 10, .significant = 10})->runtime() == ComputeRuntime::CPU);
    BOOST_CHECK(make_compute_backend(ComputeRuntime::Auto, {.objects = 5000, .significant = 5000}) != nullptr);
    BOOST_CHECK(compute_runtime_from_string("vulkan") == ComputeRuntime::Vulkan);
    BOOST_CHECK_THROW(compute_runtime_from_string("cuda"), std::invalid_argument);
}

// Controls are applied outside of the backend.
BOOST_AUTO_TEST_CASE ( test_ship_thrust )
{
    Universe universe;
    const auto ship = std::make_shared<Ship>();
    ship->mass = 1000.0;
    universe.object_add(ship);
    universe.compute_setup(ComputeRuntime::CPU);

    universe.iterate(1.0, 10);
    BOOST_CHECK_SMALL(ship->velocity.magnitude(), 1e-12);

    ship->set_throttle(0.5f);
    universe.iterate(1.0, 10);
    BOOST_CHECK_CLOSE_FRACTION(ship->velocity.y, 0.5*1e5/1000.0*10.0, 1e-9);
}
