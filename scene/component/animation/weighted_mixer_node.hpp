// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "animation_mix_mode.hpp"

#include <motor/math/utility/3d/trs.hpp>
#include <motor/math/utility/fn.hpp>
#include <motor/math/interpolation/interpolate.hpp>
#include <motor/math/interpolation/slerp.hpp>

#include <motor/std/vector>
#include <motor/wire/node/node.h>

#include <cmath>
#include <initializer_list>

namespace motor::scene
{
// Mixes complete local TRS poses.
class weighted_mixer_node : public motor::wire::funk_node_named_t
{
    using base_t = motor::wire::funk_node_named_t;
    motor_this_typedefs( weighted_mixer_node );

  public:

    using mix_mode = motor::scene::animation_mix_mode;

    using pose_t = motor::math::trs3f_t;
    motor_typedefs( motor::wire::output_slot< pose_t >, pose_os );

    using trafo_t = motor::math::m3d::trafof_t;
    motor_typedefs( motor::wire::output_slot< trafo_t >, trafo_os );
    motor_typedefs( motor::wire::output_slot< float_t >, weight_os );
    motor_typedefs( motor::wire::output_slot< mix_mode >, mix_mode_os );

  private:

    using vec3_t = motor::math::vec3f_t;
    motor_typedefs( motor::wire::input_slot< pose_t >, pose_is );
    motor_typedefs( motor::wire::input_slot< float_t >, weight_is );
    motor_typedefs( motor::wire::input_slot< mix_mode >, mix_mode_is );

    struct layer
    {
        pose_is_mtr_t pose;
        weight_is_mtr_t weight;
        mix_mode_is_mtr_t mode;
    };

    pose_t _rest;
    motor::vector< layer > _layers; // pointers borrowed from the slot sheets
    trafo_os_mtr_t _out;

  public:

    explicit weighted_mixer_node( motor::string_in_t name, pose_t const & rest = pose_t{} ) noexcept
        : base_t( name, []( base_t * n ) { static_cast< this_t * >( n )->mix(); } ), _rest( rest ),
          _out( motor::shared( trafo_os_t( rest.to_transformation() ) ) )
    {
        outputs().add( "trafo", motor::share_unsafe( _out ) );
    }

    weighted_mixer_node( this_cref_t ) = delete;
    weighted_mixer_node( this_rref_t rhv ) noexcept
        : base_t( std::move( rhv ) ), _rest( rhv._rest ), _layers( std::move( rhv._layers ) ),
          _out( motor::move( rhv._out ) )
    {
    }

    // Wire one layer's data. Execution edges are owned by the caller.
    bool_t add_input( pose_os_mtr_safe_t pose, weight_os_mtr_safe_t weight,
        motor::string_in_t name = "", mix_mode const mm = mix_mode::blend ) noexcept
    {
        if( pose == nullptr || weight == nullptr || inputs().borrow( name + ".trafo" ) ||
            inputs().borrow( name + ".weight" ) || inputs().borrow( name + ".mix_mode" ) )
        {
            motor::release( motor::move( pose ) );
            motor::release( motor::move( weight ) );
            return false;
        }

        layer p{ motor::shared( pose_is_t( pose_t{} ) ), motor::shared( weight_is_t( 0.0f ) ),
            motor::shared( mix_mode_is_t( mm ) ) };

        inputs().add( name + ".trafo", motor::share_unsafe( p.pose ) );
        inputs().add( name + ".weight", motor::share_unsafe( p.weight ) );
        inputs().add( name + ".mix_mode", motor::share_unsafe( p.mode ) );

        p.pose->connect( motor::move( pose ) );
        p.weight->connect( motor::move( weight ) );

        _layers.emplace_back( p );

        return true;
    }

    bool_t add_input( pose_os_mtr_safe_t pose, weight_os_mtr_safe_t weight, motor::string_in_t name,
        mix_mode_os_mtr_safe_t mode ) noexcept
    {
        if( !this_t::add_input( motor::move( pose ), motor::move( weight ), name ) )
        {
            motor::release( motor::move( mode ) );
            return false;
        }
        return mode == nullptr || _layers.back().mode->connect( motor::move( mode ) );
    }

    void_t set_rest( pose_t const & rest ) noexcept
    {
        _rest = rest;
        _out->set_value( rest.to_transformation() );
    }

    void_t set_mix_mode( this_t::mix_mode const mm ) noexcept {}

    trafo_os_mtr_t borrow_trafo_os() noexcept
    {
        return _out;
    }
    trafo_os_mtr_safe_t get_trafo_os() noexcept
    {
        return motor::share( _out );
    }

  private:

    void_t mix() noexcept
    {
        pose_t result = _rest;

        // Only blend layers share the base pose. The rest pose fills any unused weight.
        float_t blend_weight = 0.0f;
        for( auto const & p : _layers )
        {
            p.weight->pull_data();
            if( p.mode->get_value() == mix_mode::blend )
                blend_weight += std::abs( p.weight->get_value() );
        }
        float_t accumulated = motor::math::fn< float_t >::saturate( 1.0f - blend_weight );

        // Build the base pose first. Preserve insertion order within each pass.
        for( auto const pass : { mix_mode::blend, mix_mode::additive } )
        {
            for( auto const & p : _layers )
            {
                if( p.mode->get_value() != pass ) continue;
                p.mode->get_value_and_reset();

                float_t const w = std::abs( p.weight->get_value_and_reset() );

                p.pose->pull_data();
                auto const & pose = p.pose->get_value_and_reset();
                if( w == 0.0f ) continue;

                if( pass == mix_mode::blend )
                {
                    // The running pose represents all weight accumulated so far.
                    accumulated += w;
                    float_t const t = w / accumulated;

                    result.translation =
                        motor::math::interpolation< pose_t::translation_t >::linear(
                            result.translation, pose.translation, t );

                    result.rotation = motor::math::interpolation< pose_t::rotation_t >::linear(
                        result.rotation, pose.rotation, t );

                    result.scale = motor::math::interpolation< pose_t::scale_t >::linear(
                        result.scale, pose.scale, t );
                }
                else
                {
                    // Weight the local change from rest, not the absolute pose.
                    pose_t const identity{};
                    result.translation +=
                        motor::math::interpolation< pose_t::translation_t >::linear(
                            identity.translation, pose.translation - _rest.translation, w );

                    result.rotation *= motor::math::interpolation< pose_t::rotation_t >::linear(
                        identity.rotation, _rest.rotation.conjugated() * pose.rotation, w );

                    // A zero rest scale has no ratio; leave that axis unchanged.
                    auto scale_ratio = identity.scale;
                    for( size_t i = 0; i < 3; ++i )
                    {
                        if( _rest.scale[ i ] != 0.0f )
                            scale_ratio[ i ] = pose.scale[ i ] / _rest.scale[ i ];
                    }
                    result.scale *= motor::math::interpolation< pose_t::scale_t >::linear(
                        identity.scale, scale_ratio, w );
                }
            }
        }
        _out->set_value( result.to_transformation() );
    }
};
motor_typedef( weighted_mixer_node );
} // namespace motor::scene
