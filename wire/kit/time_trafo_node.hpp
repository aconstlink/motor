// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../node/node.h"

#include <motor/math/utility/fn.hpp>

#include <algorithm>
#include <cmath>
#include <utility>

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

  private:

    // The named slot sheets own the slots. Times are in seconds.
    time_is_mtr_t _time_is = nullptr;
    time_is_mtr_t _start_is = nullptr;
    time_is_mtr_t _duration_is = nullptr;
    time_os_mtr_t _time_local_os = nullptr;
    time_os_mtr_t _time_normalized_os = nullptr;
    active_os_mtr_t _active_os = nullptr;

    time_mode _time_mode = this_t::time_mode::continuous;

    void_t evaluate( void_t ) noexcept
    {
        using fn_t = motor::math::fn< float_t >;

        float_t const start = _start_is->get_value_and_reset();
        float_t const duration = std::max( std::abs( _duration_is->get_value_and_reset() ),
            std::numeric_limits< float_t >::epsilon() );

        float_t const time = _time_is->get_value_and_reset();

        float_t const dist = ( time - start );

        float_t const local =
            _time_mode == this_t::time_mode::looped ? std::fmod( dist, duration ) : dist;

        float_t const normalized = fn_t::saturate( local / duration );

        _time_local_os->set_value( local );
        _time_normalized_os->set_value( normalized );

        float_t const s = fn_t::step( time, start );
        float_t const p = motor::math::fn< float_t >::pulse( local, 0.0f, duration );
        _active_os->set_value( p * s > 0.0f );
    }

  public:

    explicit time_trafo_node( motor::string_in_t name = "time_trafo_node",
        this_t::time_mode const tm = this_t::time_mode::continuous ) noexcept
        : base_t( name, []( base_t * node ) { static_cast< this_t * >( node )->evaluate(); } ),
          _time_mode( tm )
    {
        _time_is = motor::shared( time_is_t( 0.0f ) );
        _start_is = motor::shared( time_is_t( 0.0f ) );
        _duration_is = motor::shared( time_is_t( 1.0f ) );
        _time_local_os = motor::shared( time_os_t( 0.0f ) );
        _time_normalized_os = motor::shared( time_os_t( 0.0f ) );
        _active_os = motor::shared( active_os_t( false ) );

        inputs().add( "time", motor::share_unsafe( _time_is ) );
        inputs().add( "start", motor::share_unsafe( _start_is ) );
        inputs().add( "duration", motor::share_unsafe( _duration_is ) );
        outputs().add( "time_local", motor::share_unsafe( _time_local_os ) );
        outputs().add( "time_normalized", motor::share_unsafe( _time_normalized_os ) );
        outputs().add( "active", motor::share_unsafe( _active_os ) );
    }

    time_trafo_node( this_cref_t ) = delete;
    time_trafo_node( this_rref_t rhv ) noexcept
        : base_t( std::move( rhv ) ), _time_is( motor::move( rhv._time_is ) ),
          _start_is( motor::move( rhv._start_is ) ),
          _duration_is( motor::move( rhv._duration_is ) ),
          _time_local_os( motor::move( rhv._time_local_os ) ),
          _time_normalized_os( motor::move( rhv._time_normalized_os ) ),
          _active_os( motor::move( rhv._active_os ) ), _time_mode( rhv._time_mode )
    {
    }

    void_t set_time_mode( this_t::time_mode const tm ) noexcept
    {
        _time_mode = tm;
    }

    time_is_mtr_t borrow_time_is( void_t ) noexcept
    {
        return _time_is;
    }

    time_is_mtr_safe_t get_time_is( void_t ) noexcept
    {
        return motor::share( _time_is );
    }

    time_is_mtr_t borrow_start_is( void_t ) noexcept
    {
        return _start_is;
    }

    time_is_mtr_safe_t get_start_is( void_t ) noexcept
    {
        return motor::share( _start_is );
    }

    time_is_mtr_t borrow_duration_is( void_t ) noexcept
    {
        return _duration_is;
    }

    time_is_mtr_safe_t get_duration_is( void_t ) noexcept
    {
        return motor::share( _duration_is );
    }

    time_os_mtr_t borrow_time_local_os( void_t ) noexcept
    {
        return _time_local_os;
    }

    time_os_mtr_safe_t get_time_local_os( void_t ) noexcept
    {
        return motor::share( _time_local_os );
    }

    time_os_mtr_t borrow_time_normalized_os( void_t ) noexcept
    {
        return _time_normalized_os;
    }

    time_os_mtr_safe_t get_time_normalized_os( void_t ) noexcept
    {
        return motor::share( _time_normalized_os );
    }

    active_os_mtr_t borrow_active_os( void_t ) noexcept
    {
        return _active_os;
    }

    active_os_mtr_safe_t get_active_os( void_t ) noexcept
    {
        return motor::share( _active_os );
    }
};
motor_typedef( time_trafo_node );
} // namespace motor::wire
