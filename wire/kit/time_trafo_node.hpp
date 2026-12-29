// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../node/node.h"
#include "../slot/port.hpp"

#include <motor/math/utility/fn.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

namespace motor::wire
{
class time_trafo_node : public motor::wire::funk_node_named_t
{
    using base_t = motor::wire::funk_node_named_t;
    motor_this_typedefs( time_trafo_node );

  public:

    motor_typedefs( motor::wire::input_slot< float_t >, time_is );
    motor_typedefs( motor::wire::output_slot< float_t >, time_os );
    motor_typedefs( motor::wire::output_slot< bool_t >, active_os );

    enum class time_mode
    {
        continuous,
        looped
    };

    // Times are in seconds. Keep the existing sheet names for dynamic access.
    struct : input_group
    {
        input< float_t > time = add( "time", 0.0f );
        input< float_t > start = add( "start", 0.0f );
        input< float_t > duration = add( "duration", 1.0f );
    } in{ inputs() };

    struct : output_group
    {
        output< float_t > local_time = add( "time_local", 0.0f );
        output< float_t > normalized_time = add( "time_normalized", 0.0f );
        output< bool_t > active = add( "active", false );
    } out{ outputs() };

  private:

    time_mode _time_mode = this_t::time_mode::continuous;

    void_t evaluate( void_t ) noexcept
    {
        using fn_t = motor::math::fn< float_t >;

        float_t const start = in.start.get_and_reset();
        float_t const duration = std::max(
            std::abs( in.duration.get_and_reset() ), std::numeric_limits< float_t >::epsilon() );

        float_t const time = in.time.get_and_reset();

        float_t const dist = ( time - start );

        float_t const local =
            _time_mode == this_t::time_mode::looped ? std::fmod( dist, duration ) : dist;

        float_t const normalized = fn_t::saturate( local / duration );

        out.local_time.set( local );
        out.normalized_time.set( normalized );

        float_t const s = fn_t::step( time, start );
        float_t const p = motor::math::fn< float_t >::pulse( local, 0.0f, duration );
        out.active.set( p * s > 0.0f );
    }

  public:

    explicit time_trafo_node( motor::string_in_t name = "time_trafo_node",
        this_t::time_mode const tm = this_t::time_mode::continuous ) noexcept
        : base_t( name, []( base_t * node ) { static_cast< this_t * >( node )->evaluate(); } ),
          _time_mode( tm )
    {
    }

    time_trafo_node( this_cref_t ) = delete;
    time_trafo_node( this_rref_t ) noexcept = default;

    void_t set_time_mode( this_t::time_mode const tm ) noexcept
    {
        _time_mode = tm;
    }
};
motor_typedef( time_trafo_node );
} // namespace motor::wire
