/***************************************************************************
 *   Copyright (C) 2004 by Beau V.C. Bellamy                               *
 *   beau@borealisbroadband.net                                            *
 ***************************************************************************/

#include "universe.h"
#include "object.h"
#include "physics.h"
#include "utility.h"
#include "io_hdf5.h"

#include <list>
#include <iostream>
#include <stdexcept>

#include <boost/timer/timer.hpp>

namespace amethyst {
namespace lib {

/// Constants
static const std::string SectionName("Amethyst Library (Universe)");

Universe::Universe(void)
: do_gravity_calc(true),
  gpu_rk4_4thorder(true),
  _time(0.0),
  _timesteps(3125),
  mass_cutoff(1e5)
{

  _hist_time.resize(_timesteps);
}


void Universe::object_add(Object::sptr new_object)
{
  if (_compute)
    throw (std::runtime_error("Adding objects after the compute runtime is initialized is not supported!"));

  if (new_object)
    _object_list.push_back(new_object);

}


void Universe::object_del(const Object::sptr del_object)
{
  auto obj1 = _object_list.begin();

  do
  {
    if( (*obj1) == del_object )
    {
        _object_list.erase(obj1);
        break;
    }
    obj1++;
  }  while (obj1 != _object_list.end());
}


Object::sptr Universe::object_find(const std::string &name)
{
  if(!_object_list.empty())
  {
      auto obj1 = _object_list.begin();

      do
      {
        if(name == (*obj1)->name)
            return *obj1;

        obj1++;
      }  while (obj1 != _object_list.end());
  }
  return Object::sptr();
}


std::size_t Universe::object_count()
{
  return _object_list.size();
}


void Universe::toggle_gravity()
{
  do_gravity_calc = !do_gravity_calc;

  std::cout << "Gravity " << std::string((do_gravity_calc)?"Activated":"Deactivated") << std::string(".") << std::endl;
}


void Universe::toggle_4thorder()
{ 
  gpu_rk4_4thorder = !gpu_rk4_4thorder;

  std::cout << "Integration switched to " << std::string((gpu_rk4_4thorder)?"4th":"1st") << std::string(" order.") << std::endl;
 
}


void Universe::iterate(const double &dtime, unsigned int stride)
{
  if (!_compute)
  {
    for (unsigned int i = 0; i < stride; i++)
      iterate_cpu(dtime);
  }
  else if (stride > 0)
  {
    apply_controls(dtime, stride);
    _compute->step({.dt = dtime, .count = stride, .gravity = do_gravity_calc, .rk4 = gpu_rk4_4thorder});

    // Copy data back to linked list (XXX - Temporary - FIXME)
    compute_download();
  }

  _time += dtime*stride;
}


// Compute backends only know about gravity.  Rotation and thrust are applied here, once per call.
void Universe::apply_controls(double dtime, unsigned int stride)
{
  bool changed = false;

  for (auto &obj: _object_list)
  {
    obj->iterate_attitude(dtime);

    const Cartesian_Vector thrust = obj->thrust();
    if (thrust == Cartesian_Vector())
      continue;

    obj->velocity += thrust * (dtime*stride / obj->mass);
    changed = true;
  }

  if (changed)
    compute_upload();
}


// Old 1st Order CPU method for integrating the positions.
void Universe::iterate_cpu(const double &dtime)
{
  if(!_object_list.empty())
  {
    std::list<Object::sptr>::iterator obj1;
    std::list<Object::sptr>::iterator obj2;

    // Zero Forces out
    obj1 = _object_list.begin();
    do
    {
      (*obj1)->force_clear();

      obj1++;
    } while (obj1 != _object_list.end());

    // Do Gravity Calulation
    if (do_gravity_calc && (_object_list.size() > 1) ) {
      obj1 = _object_list.begin();
      obj2 = obj1;

      //std::cout << "Start" << std::endl;

      do
      {
        obj2 = obj1;

        do
        {
          obj2++;

          if (obj2 == _object_list.end()) break;

          //std::cout << (*obj1)->name <<  (*obj2)->name << std::endl;

          // Determine Vector
          Cartesian_Vector vector = phys_vector ((*obj1)->location, (*obj2)->location);

          // Convert to Spherical Vector
          Spherical_Vector sphr = phys_alias_transform (vector);;

          // Use radius value from spherical vector as distance
          double distance = sphr.r;

          // Replace radius with aggregate gravity force
          sphr.r = phys_gravity((*obj1)->mass, (*obj2)->mass, distance);

          // Add gravity as a force to first object
          (*obj1)->force_add(sphr);

          // Invert Spherical Vector for object 2
          sphr = phys_vector_invert(sphr);

          // Add inverted gravity vector as a force to second object
          (*obj2)->force_add(sphr);
        }  while (obj2 != _object_list.end());

        obj1++;
      }  while (obj1 != _object_list.end());
    }

    // Calculate Movement and Attitude
    obj1 = _object_list.begin();

    do
    {
      (*obj1)->iterate(dtime);

      obj1++;
    }  while (obj1 != _object_list.end());

  } // If
}

std::list<Object::sptr>& Universe::list(void)
{
  return _object_list;

}


auto Universe::require_compute() const -> ComputeBackend&
{
  if (!_compute)
    throw std::runtime_error("The compute runtime is not initialized");

  return *_compute;
}


void Universe::compute_setup(ComputeRuntime runtime, std::shared_ptr<VulkanContext> shared)
{
  const std::size_t objects = _object_list.size();

  if (objects == 0)
    throw std::runtime_error("Wtf! Initializing compute runtime with no objects?");

  const ComputeLayout layout = {.objects = objects, .significant = count_sig_objects(), .timesteps = _timesteps};

  auto backend = make_compute_backend(runtime, layout, std::move(shared));
  backend->allocate(layout);

  std::cout << SectionName << ": Integrating " << objects << " objects (" << layout.significant << " significant) with "
            << to_string(backend->runtime()) << " on " << backend->device_name() << std::endl;

  // Reserve space for transition vector objects.
  _object_mass.resize(objects);
  _object_position.resize(objects);
  _object_velocity.resize(objects);

  _compute = std::move(backend);
  compute_upload();
}


void Universe::compute_upload()
{
  auto& backend = require_compute();

  // Most massive first, which puts the significant objects ahead of the insignificant ones.
  sort_objects();

  std::size_t idx = 0;
  for (const auto &obj: _object_list)
  {
    _object_mass[idx]     = obj->mass;
    _object_position[idx] = obj->location;
    _object_velocity[idx] = obj->velocity;
    idx++;
  }

  backend.upload(_object_mass, _object_position, _object_velocity);
}


void Universe::compute_download()
{
  require_compute().download(_object_position, _object_velocity);

  if (_object_list.size() != _object_position.size())
    throw std::runtime_error("Object lists are inconsistent!");

  std::size_t idx = 0;
  for (auto &obj: _object_list)
  {
    obj->location = _object_position[idx];
    obj->velocity = _object_velocity[idx];
    idx++;
  }
}


//Performs an integration for the purpose of recording a history for data analysis.
void Universe::compute_integrate()
{
  const double dtime = 60.0; //seconds (1 min)
  const unsigned int stride = 180;
  const std::size_t reference = 1;  // FIXME Earth as reference - Hardcoded

  // Start timer.  Reports elapsed time when destroyed.
  boost::timer::auto_cpu_timer t;

  // Copy buffer to 1st row in history
  history_store(0, reference);

  // Fill in rest of history
  for (unsigned int i = 1; i < _timesteps; i++)
  {
    if (i % 100 == 0)
    {
      std::cout << ".";
      std::cout.flush();
    }

    _compute->step({.dt = dtime, .count = stride, .gravity = do_gravity_calc, .rk4 = gpu_rk4_4thorder});
    _time += dtime*stride;

    history_store(i, reference);
  }

  compute_download();
}


void Universe::history_store(std::size_t index, std::optional<std::size_t> rotate_ref)
{
  if (index >= _timesteps || (rotate_ref && *rotate_ref >= _object_list.size()))
    throw std::out_of_range("History index or reference object is out of range");

  require_compute().history_store(index, rotate_ref);
  _hist_time[index] = _time;
}


void Universe::history_restore(std::size_t index)
{
  if (index >= _timesteps)
    throw std::out_of_range("History index is out of range");

  require_compute().history_restore(index);
  _time = _hist_time[index];
  compute_download();
}


void Universe::history_fill_distance()
{
  require_compute().history_fill_distance();
}


// Loads history buffer from HDF5 file
void Universe::history_load(const std::string &file)
{
  auto& backend = require_compute();
  const std::size_t num_objects = _object_list.size();

  // Load Data
  HDF5 h5file(file, H5F_ACC_RDONLY);

  Am3DArrayD position_data(boost::extents[1][1][1]);
  Am3DArrayD velocity_data(boost::extents[1][1][1]);

  h5file.read_MDA_double(std::string("/History/Position"), position_data);
  h5file.read_MDA_double(std::string("/History/Velocity"), velocity_data);

  // Verify sizes
  for (const auto* data : {&position_data, &velocity_data})
    if (data->shape()[0] != _timesteps || data->shape()[1] != num_objects || data->shape()[2] != 4)
      throw std::runtime_error("Incoming history size doesn't match currently setup history size");

  static_assert(sizeof(Cartesian_Vector) == 4*sizeof(double));
  const std::size_t rows = _timesteps*num_objects;
  backend.history_write({reinterpret_cast<const Cartesian_Vector*>(position_data.data()), rows},
                        {reinterpret_cast<const Cartesian_Vector*>(velocity_data.data()), rows});

  h5file.read_1D_double(std::string("/History/Time"), _hist_time);

  h5file.close();
}


// Saves history buffer to HDF5 file
void Universe::history_save(const std::string &file)
{
  auto& backend = require_compute();
  const std::size_t num_objects = _object_list.size();

  Am3DArrayD position_data(boost::extents[_timesteps][num_objects][4]);
  Am3DArrayD velocity_data(boost::extents[_timesteps][num_objects][4]);
  Am2DArrayD distance_data(boost::extents[_timesteps][num_objects]);

  const std::size_t rows = _timesteps*num_objects;
  backend.history_read({reinterpret_cast<Cartesian_Vector*>(position_data.data()), rows},
                       {reinterpret_cast<Cartesian_Vector*>(velocity_data.data()), rows},
                       {distance_data.data(), rows});

  HDF5 h5file(file, H5F_ACC_TRUNC);
  h5file.createGroup(std::string("/History").c_str());

  h5file.write_1D_double(std::string("/History/Time"), _hist_time);
  h5file.write_MDA_double(std::string("/History/Position"), position_data);
  h5file.write_MDA_double(std::string("/History/Velocity"), velocity_data);
  h5file.write_MDA_double(std::string("/History/Distance"), distance_data);

  h5file.close();
}


auto
Universe::count_sig_objects() const -> std::size_t
{
  std::size_t count = 0;
  
  for (const auto & obj : _object_list)
  {
    if(obj->mass > mass_cutoff)
    count++;
  }

  return count;
}



bool PComp(const Object::sptr &a, const Object::sptr &b)
{
     return (*a).mass > (*b).mass;
}



void Universe::sort_objects()
{
  
  _object_list.sort(PComp);

}


} // namespace lib
} // namespace amethyst
