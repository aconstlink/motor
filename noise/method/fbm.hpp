// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../typedefs.h"

#include <motor/math/utility/fn.hpp>

#include <motor/math/vector/vector2.hpp>
#include <motor/math/vector/vector3.hpp>

namespace motor::noise
{
template < typename noise_method_t >
class fbm
{
    motor_typedefs( noise_method_t, noise );

    using type_t = typename noise_t::type_t;

    motor_typedefs( motor::math::vector2< type_t >, vec2 );
    motor_typedefs( motor::math::vector3< type_t >, vec3 );

    using math_t = motor::math::fn< type_t >;

    template < typename Point, typename Sample >
    static type_t sum( Point point, type_t const h, type_t const lacunarity, type_t const octaves,
        Sample const & sample )
    {
        if( octaves <= type_t( 0 ) ) return type_t( 0 );

        int_t const whole = int_t( math_t::floor( octaves ) );
        type_t const remainder = octaves - type_t( whole );
        type_t value = type_t( 0 );

        for( int_t i = 0; i < whole; ++i )
        {
            value += sample( point ) * math_t::pow( lacunarity, -h * type_t( i ) );
            point *= lacunarity;
        }

        if( remainder > type_t( 0 ) )
        {
            value += remainder * sample( point ) * math_t::pow( lacunarity, -h * type_t( whole ) );
        }

        return value;
    }

  public:

    static type_t noise( type_t const point, type_t const h, type_t const lacunarity,
        type_t const octaves, noise_cref_t source )
    {
        return sum( point, h, lacunarity, octaves,
            [ &source ]( type_t const x ) { return source.noise( x ); } );
    }

    static type_t noise( vec2_cref_t point, type_t const h, type_t const lacunarity,
        type_t const octaves, noise_cref_t source )
    {
        return sum( point, h, lacunarity, octaves,
            [ &source ]( vec2_cref_t p ) { return source.noise( p.x(), p.y() ); } );
    }

    static type_t noise( vec3_cref_t point, type_t const h, type_t const lacunarity,
        type_t const octaves, noise_cref_t source )
    {
        return sum( point, h, lacunarity, octaves,
            [ &source ]( vec3_cref_t p ) { return source.noise( p.x(), p.y(), p.z() ); } );
    }

    static type_t noise2( vec2_cref_t point, type_t const h, type_t const lacunarity,
        type_t const lac_shift, type_t const value_damp, type_t const octaves, noise_cref_t source )
    {
        if( octaves <= type_t( 0 ) ) return type_t( 0 );

        int_t const whole = int_t( math_t::floor( octaves ) );
        type_t const remainder = octaves - type_t( whole );
        type_t value = type_t( 0 );
        vec2_t p = point;

        for( int_t i = 0; i < whole; ++i )
        {
            value += source.noise( p.x(), p.y() ) *
                     math_t::pow( lacunarity + lac_shift, -h * type_t( i ) );
            value *= value_damp;

            p = ( p + vec2_t( 0.72356f, -0.12324f ) ) * lacunarity;
        }

        if( remainder > type_t( 0 ) )
        {
            value += remainder * source.noise( p.x(), p.y() ) *
                     math_t::pow( lacunarity, -h * type_t( whole ) );
        }

        return value;
    }

    static type_t noise2( vec3_cref_t point, type_t const h, type_t const lacunarity,
        type_t const lac_shift, type_t const value_damp, type_t const octaves, noise_cref_t source )
    {
        if( octaves <= type_t( 0 ) ) return type_t( 0 );

        int_t const whole = int_t( math_t::floor( octaves ) );
        type_t const remainder = octaves - type_t( whole );
        type_t value = type_t( 0 );
        vec3_t p = point;

        for( int_t i = 0; i < whole; ++i )
        {
            value += source.noise( p.x(), p.y(), p.z() ) *
                     math_t::pow( lacunarity + lac_shift, -h * type_t( i ) );
            value *= value_damp;

            p = ( p + vec3_t( 0.72356f, -0.12324f, 1.29764f ) ) * lacunarity;
        }

        if( remainder > type_t( 0 ) )
        {
            value += remainder * source.noise( p.x(), p.y(), p.z() ) *
                     math_t::pow( lacunarity, -h * type_t( whole ) );
        }

        return value;
    }
};
} // namespace motor::noise
