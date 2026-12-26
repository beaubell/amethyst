#ifndef AMETHYST_LIB_SHIP_H
#define AMETHYST_LIB_SHIP_H

/***********************************************************************
 Amethyst-lib
  - Ship Object Class declarations

 Authors (c):
 2008-2008 Beau V.C. Bellamy (beau@stellarnetservices.net)
 ***********************************************************************/

#include "object.h"

#include <memory>

namespace amethyst::lib {


class Ship : public Object
{
   public:
    typedef std::shared_ptr<Ship> sptr;
    typedef std::weak_ptr<Ship>   wptr;

    Ship();
    ~Ship() override;

    void iterate(const double &time) override;
    void iterate_attitude(const double &time) override;
    Cartesian_Vector thrust() const override;

    void set_throttle(const float &position);
    void set_thrust_x(const float &position);
    void set_thrust_z(const float &position);

    void set_att_thrust_roll(const float &position);
    void set_att_thrust_pitch(const float &position);
    void set_att_thrust_yaw(const float &position);


   private:
    bool thruster_changed_;

    float throttle_pos_;
    float thrust_roll_pos_;
    float thrust_pitch_pos_;
    float thrust_yaw_pos_;
};

} // namespace amethyst::lib

#endif
