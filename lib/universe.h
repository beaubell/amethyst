#ifndef UNIVERSE_H
#define UNIVERSE_H

/***************************************************************************
 *   Copyright (C) 2004 by Beau V.C. Bellamy                               *
 *   beau@borealisbroadband.net                                            *
 ***************************************************************************/

#include <list>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "types.h"
#include "object.h"
#include "compute.h"

namespace amethyst::lib {

class Universe
{
  public:
    Universe(void);
    //~Universe(void);

    bool do_gravity_calc;
    bool gpu_rk4_4thorder;

    void object_add(      Object::sptr);
    void object_del(const Object::sptr);
    void object_del_all(void);

    Object::sptr object_find(const std::string &name);

    std::size_t object_count();

    void toggle_gravity();
    void toggle_4thorder();

    /// Advance by stride steps of dtime seconds each.
    void iterate(const double &dtime, unsigned int stride);
    void iterate_cpu(const double &time);

    /// Seconds simulated so far.
    [[nodiscard]] auto sim_time() const -> double { return _time; }

    /// Hand integration over to a compute backend, and send it the current objects.  Objects can't
    /// be added afterwards.  Until this is called iterate() uses the old 1st order CPU method.
    void compute_setup(ComputeRuntime runtime = ComputeRuntime::Auto, std::shared_ptr<VulkanContext> shared = nullptr);
    [[nodiscard]] auto compute() const -> ComputeBackend* { return _compute.get(); }
    void compute_release() { _compute.reset(); }
    void compute_upload();
    void compute_download();
    void compute_integrate();

    // History buffer, requires a compute backend
    [[nodiscard]] auto history_size() const -> std::size_t { return _timesteps; }
    void history_store(std::size_t index, std::optional<std::size_t> rotate_ref = std::nullopt);
    void history_restore(std::size_t index);
    void history_fill_distance();
    void history_load(const std::string &file);
    void history_save(const std::string &file);

    auto count_sig_objects() const -> std::size_t;
    void sort_objects();

    std::list<Object::sptr>& list(void);

  //private: //FIXME Temporary fix for science
    std::list<Object::sptr>  _object_list;

    std::vector<float_type> _object_mass;
    std::vector<Cartesian_Vector> _object_position;
    std::vector<Cartesian_Vector> _object_velocity;

    std::unique_ptr<ComputeBackend> _compute;
    double _time;

    // History Buffer
    unsigned int _timesteps;
    std::vector<double> _hist_time;

    // The amount of mass that is the threshold between gravitationally significant and insignificant.
    float_type mass_cutoff;

  private:
    [[nodiscard]] auto require_compute() const -> ComputeBackend&;
    void apply_controls(double dtime, unsigned int stride);
};


} // namespace amethyst::lib

#endif // UNIVERSE_H
