// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "animation_mix_mode.hpp"

#include <motor/math/typedefs.h>
#include <motor/wire/node/node.h>
#include <motor/math/vector/vector2.hpp>

namespace motor::scene
{
class animation_clip_node : public motor::wire::funk_node_named_t
{
    using base_t = motor::wire::funk_node_named_t;
    motor_this_typedefs( animation_clip_node );

  public:

    motor_typedefs( motor::wire::input_slot< motor::math::float_t >, time_sec_is );
    motor_typedefs( motor::wire::output_slot< motor::math::float_t >, time_sec_os );
    motor_typedefs( motor::wire::input_slot< motor::math::time_ms_t >, time_ms_is );
    motor_typedefs( motor::wire::output_slot< motor::math::time_ms_t >, time_ms_os );
    motor_typedefs( motor::wire::input_slot< float_t >, weight_is );
    motor_typedefs( motor::wire::output_slot< float_t >, weight_os );
    using mix_mode = motor::scene::animation_mix_mode;
    motor_typedefs( motor::wire::input_slot< mix_mode >, mix_mode_is );
    motor_typedefs( motor::wire::output_slot< mix_mode >, mix_mode_os );

    using time_range_t = motor::math::vector2< motor::math::time_ms_t >;

    enum class input_mode
    {
        unchanged, // -> secs
        normalized // -> [0;1]
    };

  private:

    // input mode for the seconds input slot
    input_mode _im_sec_is = input_mode::unchanged;

    // The named slot sheets own the slots; these pointers are borrowed.
    time_sec_is_mtr_t _time_sec_is = nullptr;
    time_sec_os_mtr_t _time_sec_os = nullptr;
    time_ms_is_mtr_t _time_ms_is = nullptr;
    time_ms_os_mtr_t _time_ms_os = nullptr;
    weight_is_mtr_t _weight_is = nullptr;
    weight_os_mtr_t _weight_os = nullptr;
    mix_mode_is_mtr_t _mix_mode_is = nullptr;
    mix_mode_os_mtr_t _mix_mode_os = nullptr;

    // the min/max time range of all animation data
    // this clip groups together.
    time_range_t _time_range = { std::numeric_limits< motor::math::time_ms_t >::max(), 0 };

  public:

    explicit animation_clip_node(
        motor::string_in_t name, mix_mode const mode = mix_mode::blend ) noexcept
        : base_t( name, []( base_t * node )
    {
        auto * self = static_cast< this_t * >( node );

        if( self->_time_sec_is->has_changed() )
        {
            auto value = self->_time_sec_is->get_value_and_reset();

            if( self->_im_sec_is == input_mode::normalized )
            {
                auto const beg_end = motor::math::vector2< double_t >( self->_time_range ) / 1000.0;
                value = float_t( ( beg_end.y() - beg_end.x() ) * value + beg_end.x() );
            }

            self->_time_sec_os->set_value( value );
            self->_time_ms_os->set_value(
                motor::math::time_ms_t( std::ceil( double_t( value ) * 1000.0 ) ) );
        }
        else if( self->_time_ms_is->has_changed() )
        {
            auto const v = self->_time_ms_is->get_value_and_reset() ;
            self->_time_sec_os->set_value( v / 1000.0f );
            self->_time_ms_os->set_value( v );
        }

        if( self->_weight_is->has_changed() )
        {
            self->_weight_os->set_value( self->_weight_is->get_value_and_reset() );
        }

        if( self->_mix_mode_is->has_changed() )
        {
            self->_mix_mode_os->set_value( self->_mix_mode_is->get_value_and_reset() );
        }
    } )
    {
        _time_ms_is = motor::shared( time_ms_is_t( 0 ) );
        _time_ms_os = motor::shared( time_ms_os_t( 0 ) );
        _time_sec_is = motor::shared( time_sec_is_t( 0.0f ) );
        _time_sec_os = motor::shared( time_sec_os_t( 0.0f ) );
        _weight_is = motor::shared( weight_is_t( 1.0f ) );
        _weight_os = motor::shared( weight_os_t( 1.0f ) );
        _mix_mode_is = motor::shared( mix_mode_is_t( mode ) );
        _mix_mode_os = motor::shared( mix_mode_os_t( mode ) );

        inputs().add( "time_sec", motor::share_unsafe( _time_sec_is ) );
        inputs().add( "time_ms", motor::share_unsafe( _time_ms_is ) );
        inputs().add( "weight", motor::share_unsafe( _weight_is ) );
        inputs().add( "mix_mode", motor::share_unsafe( _mix_mode_is ) );
        outputs().add( "time_ms", motor::share_unsafe( _time_ms_os ) );
        outputs().add( "time_sec", motor::share_unsafe( _time_sec_os ) );
        outputs().add( "weight", motor::share_unsafe( _weight_os ) );
        outputs().add( "mix_mode", motor::share_unsafe( _mix_mode_os ) );
    }

    animation_clip_node( this_cref_t ) = delete;
    animation_clip_node( this_rref_t rhv ) noexcept
        : base_t( std::move( rhv ) ), _im_sec_is( rhv._im_sec_is ),
          _time_sec_is( motor::move( rhv._time_sec_is ) ),
          _time_sec_os( motor::move( rhv._time_sec_os ) ),
          _time_ms_is( motor::move( rhv._time_ms_is ) ),
          _time_ms_os( motor::move( rhv._time_ms_os ) ),
          _weight_is( motor::move( rhv._weight_is ) ), _weight_os( motor::move( rhv._weight_os ) ),
          _mix_mode_is( motor::move( rhv._mix_mode_is ) ),
          _mix_mode_os( motor::move( rhv._mix_mode_os ) ),
          _time_range( std::move( rhv._time_range ) )
    {
    }

    // connect only one time input, so there could be not
    // false connectivity in the timings
    void_t connect_time_is( this_t::time_ms_os_mtr_safe_t os ) noexcept
    {
        _time_sec_is->disconnect();
        _time_ms_is->disconnect();
        _time_sec_is->get_value_and_reset();
        _time_ms_is->get_value_and_reset();

        _time_ms_is->connect( motor::move( os ) );
    }

    void_t set_input_mode_sec_is( this_t::input_mode const im ) noexcept
    {
        _im_sec_is = im;
    }

    // connect only one time input, so there could be not
    // false connectivity in the timings
    void_t connect_time_is( this_t::time_sec_os_mtr_safe_t os ) noexcept
    {
        _time_sec_is->disconnect();
        _time_ms_is->disconnect();

        _time_sec_is->connect( motor::move( os ) );
    }

    weight_is_mtr_t borrow_weight_is() noexcept
    {
        return _weight_is;
    }

    weight_os_mtr_t borrow_weight_os() noexcept
    {
        return _weight_os;
    }

    time_ms_os_mtr_safe_t get_time_ms_os() noexcept
    {
        return motor::share( _time_ms_os );
    }

    time_sec_os_mtr_safe_t get_time_sec_os() noexcept
    {
        return motor::share( _time_sec_os );
    }

    weight_is_mtr_safe_t get_weight_is() noexcept
    {
        return motor::share( _weight_is );
    }
    weight_os_mtr_safe_t get_weight_os() noexcept
    {
        return motor::share( _weight_os );
    }

    mix_mode_is_mtr_t borrow_mix_mode_is() noexcept
    {
        return _mix_mode_is;
    }

    mix_mode_os_mtr_t borrow_mix_mode_os() noexcept
    {
        return _mix_mode_os;
    }

    mix_mode_is_mtr_safe_t get_mix_mode_is() noexcept
    {
        return motor::share( _mix_mode_is );
    }

    mix_mode_os_mtr_safe_t get_mix_mode_os() noexcept
    {
        return motor::share( _mix_mode_os );
    }

    void_t update_time_range( this_t::time_range_t const & tr ) noexcept
    {
        _time_range.x( std::min( _time_range.x(), tr.x() ) );
        _time_range.y( std::max( _time_range.y(), tr.y() ) );
    }

    time_range_t get_time_range( void_t ) const noexcept
    {
        if( _time_range.x() == std::numeric_limits< motor::math::time_ms_t >::max() )
            return { 0, 0 };
        return _time_range;
    }

    std::pair< motor::math::time_ms_t, motor::math::time_ms_t > get_time_range_as_pair(
        void_t ) const noexcept
    {
        return std::make_pair( _time_range.x(), _time_range.y() );
    }

    // in milli seconds
    time_ms_os_mtr_t borrow_time_ms_os() noexcept
    {
        return _time_ms_os;
    }

    // in seconds
    time_sec_os_mtr_t borrow_time_sec_os() noexcept
    {
        return _time_sec_os;
    }

  private:

    // in milli seconds
    time_ms_is_mtr_t borrow_time_ms_is() noexcept
    {
        return _time_ms_is;
    }

    // in seconds
    time_sec_is_mtr_t borrow_time_sec_is() noexcept
    {
        return _time_sec_is;
    }

    time_ms_is_mtr_safe_t get_time_ms_is() noexcept
    {
        return motor::share( _time_ms_is );
    }

    time_sec_is_mtr_safe_t get_time_sec_is() noexcept
    {
        return motor::share( _time_sec_is );
    }
};
motor_typedef( animation_clip_node );
} // namespace motor::scene
