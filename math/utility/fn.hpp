// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../typedefs.h"

#include <cmath>
#include <type_traits>

namespace motor
{
namespace math
{
template < typename type_t >
class fn
{
    typedef fn< type_t > this_t;
    typedef type_t const typec_t;

  public:

    static type_t abs( type_t x )
    {
        return x < type_t( 0 ) ? -x : x;
    }

    // Wrap into [0, |m|) without narrowing the quotient to an integer.
    static type_t mod( typec_t x, typec_t m )
    {
        if constexpr( std::is_floating_point_v< type_t > )
        {
            auto const period = std::abs( m );
            auto const remainder = std::fmod( x, period );
            if( remainder == type_t( 0 ) ) return type_t( 0 );
            if( remainder > type_t( 0 ) ) return remainder;

            // A tiny negative remainder may round back up to a full period.
            auto const wrapped = remainder + period;
            return wrapped == period ? type_t( 0 ) : wrapped;
        }
        else
        {
            if( m == 0 ) return x;

            if constexpr( std::is_signed_v< type_t > )
            {
                // The minimum signed value divided by -1 would overflow.
                if( m == -1 ) return 0;

                type_t const remainder = x % m;
                if( remainder < 0 ) return m > 0 ? remainder + m : remainder - m;
                return remainder;
            }

            return x % m;
        }
    }

  public:

    static int_t ceil( typec_t x )
    {
        // return (int)x + (int)( (x > T(0)) && ( (int)x != x ) ) ;
        // return x < type_t( 0 ) ? int_t( x ) : int_t( x + type_t( 1 ) );
        return int_t( std::ceil( x ) );
    }

    static type_t floor( typec_t x )
    {
        // return (int)x - (int)( (x < T(0)) && ( (int)x != x ) ) ;
        // return type_t( x > type_t(0) ? int_t(x) : int_t(x - type_t(1)) );
        return type_t( std::floor( x ) );
    }
    static type_t fract( type_t v )
    {
        return v - this_t::floor( v );
    }

    /// performs x^y
    static type_t pow( typec_t x, typec_t y )
    {
        return std::pow( x, y );
    }

    static type_t sqrt( typec_t x )
    {
        return type_t( std::sqrt( x ) );
    }

    static type_t sin( typec_t x )
    {
        return std::sin( x );
    }

    static type_t cos( typec_t x )
    {
        return std::cos( x );
    }

    static type_t acos( typec_t x )
    {
        return std::acos( x );
    }

  public:

    static type_t step( typec_t x, typec_t a )
    {
        return x < a ? type_t( 0 ) : type_t( 1 );
    }

    static type_t pulse( typec_t x, typec_t a, typec_t b )
    {
        return this_t::step( x, a ) - this_t::step( x, b );
    }

    static type_t clamp( typec_t x, typec_t a, typec_t b )
    {
        return x < a ? a : x > b ? b : x;
    }

    static type_t saturate( typec_t x )
    {
        return this_t::clamp( x, type_t( 0 ), type_t( 1 ) );
    }

    /// @precondition x in [a,b] && a < b
    static type_t box_step( typec_t x, typec_t a, typec_t b )
    {
        return this_t::clamp( ( x - a ) / ( b - a ), type_t( 0 ), type_t( 1 ) );
    }

    /// @precondition x in [0,1]
    /// return 3x^2-2*x^3
    static type_t smooth_step( typec_t x )
    {
        return ( x * x * ( type_t( 3 ) - ( x + x ) ) );
    }

    /// @precondition x in [a,b] && a < b
    /// if x is not in [a,b], use
    /// smooth_step( clamp(x, a, b), a, b )
    static type_t smooth_step( typec_t x, typec_t a, typec_t b )
    {
        return this_t::smooth_step( ( x - a ) / ( b - a ) );
    }

    /// @precondition x in [0,1]
    /// return 6x^5 - 15x^4 + 10t^3
    static type_t smooth_step_e5( typec_t x )
    {
        return x * x * x * ( x * ( x * type_t( 6 ) - type_t( 15 ) ) + type_t( 10 ) );
    }

    /// @precondition x in [a,b] && a < b
    /// if x is not in [a,b], use
    /// smooth_step2( clamp(x, a, b), a, b )
    static type_t smooth_step_e5( typec_t x, typec_t a, typec_t b )
    {
        return this_t::smooth_step_e5( ( x - a ) / ( b - a ) );
    }

    static type_t smooth_pulse( typec_t x, typec_t a, typec_t b )
    {
        return this_t::smooth_step( this_t::clamp( x, 0.0f, a ), 0.0f, a ) -
               this_t::smooth_step( this_t::clamp( x, b, 1.0f ), b, 1.0f );
    }

  public:

    /// @precondition x in [0,1]
    static type_t mix( typec_t x, typec_t a, typec_t b )
    {
        return a + x * ( b - a );
    }

    /// @precondition x in [0,1]
    static type_t lerp( typec_t x, typec_t a, typec_t b )
    {
        return this_t::mix( x, a, b );
    }

  public:

    static type_t sign( typec_t in_ )
    {
        return type_t( int_t( type_t( 0 ) < in_ ) - int_t( type_t( 0 ) > in_ ) );
    }

  public:

    /// negative normalized value to positive normalized value
    /// takes a value in [-1,1] to [0,1]
    static type_t nnv_to_pnv( typec_t v )
    {
        return v * type_t( 0.5 ) + type_t( 0.5 );
    }

    /// positive normalized value to negative normalized value
    /// takes a value in [0,1] to [-1,1]
    static type_t pnv_to_nnv( typec_t v )
    {
        return v * type_t( 2 ) - type_t( 1 );
    }
};
} // namespace math
} // namespace motor
