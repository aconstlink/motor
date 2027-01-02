// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "gradient_noise.h"
#include "lattice_coordinate.hpp"

#include <motor/math/vector/vector2.hpp>
#include <motor/math/utility/fn.hpp>
#include <motor/math/utility/constants.hpp>

using namespace motor::noise;

//***********************************************************************************
gradient_noise::gradient_noise(
    uint_t const seed, uint_t const bit, uint_t const num_mixes ) noexcept
    : _pt( seed, bit, num_mixes )
{
    _noises.resize( this_t::get_num_entries() );

    uint_t const value_limit = _pt.get_upper_bound();

    for( uint_t i = 0; i < get_num_entries(); ++i )
    {
        uint_t const ptv = _pt.permute_at( i );

        float_t const z =
            -( (float_t)( ( ptv & value_limit ) / (double_t)value_limit ) ) * 2.0f + 1.0f;

        float_t const r = motor::math::fn< float_t >::sqrt( 1.0f - z * z );
        float_t const theta = 2.0f * motor::math::constants< float_t >::pi() *
                              ( (float_t)( ( ptv & value_limit ) / (double_t)value_limit ) );

        _noises[ i ] = motor::math::vec3f_t( r * motor::math::fn< float_t >::cos( theta ),
            r * motor::math::fn< float_t >::sin( theta ), z );
    }
}

//***********************************************************************************
gradient_noise::gradient_noise( this_rref_t rhv ) noexcept
    : _pt( std::move( rhv._pt ) ), _noises( std::move( rhv._noises ) )
{
}

//***********************************************************************************
gradient_noise::~gradient_noise( void_t ) noexcept {}

//***********************************************************************************
gradient_noise::this_ref_t gradient_noise::operator=( this_cref_t rhv ) noexcept
{
    _pt = rhv._pt;
    _noises = rhv._noises;

    return *this;
}

//***********************************************************************************
gradient_noise::this_ref_t gradient_noise::operator=( this_rref_t rhv ) noexcept
{
    _pt = std::move( rhv._pt );
    _noises = std::move( rhv._noises );

    return *this;
}

//***********************************************************************************
float_t gradient_noise::lattice( uint_t const i0, float_t const f1 ) const noexcept
{
    motor::math::vec3f_t const n = _noises[ _pt.permute_at( i0 ) ];
    return n.x() * f1;
}

//***********************************************************************************
float_t gradient_noise::lattice(
    uint_t const i0, uint_t const i1, float_t const f1, float_t const f2 ) const noexcept
{
    motor::math::vec3f_t const n = _noises[ _pt.permute_at( i0, i1 ) ];
    return n.x() * f1 + n.y() * f2;
}

//***********************************************************************************
float_t gradient_noise::lattice( uint_t const i0, uint_t const i1, uint_t const i2,
    float_t const f1, float_t const f2, float_t const f3 ) const noexcept
{
    motor::math::vec3f_t const n = _noises[ _pt.permute_at( i0, i1, i2 ) ];
    return n.x() * f1 + n.y() * f2 + n.z() * f3;
}

//***********************************************************************************
float_t gradient_noise::noise( motor::math::vec2f_cref_t p ) const noexcept
{
    return this_t::noise( p.x(), p.y() );
}

//***********************************************************************************
float_t gradient_noise::noise( motor::math::vec3f_cref_t p ) const noexcept
{
    return this_t::noise( p.x(), p.y(), p.z() );
}

//***********************************************************************************
float_t gradient_noise::noise( float_t const x ) const noexcept
{
    detail::lattice_coordinate const cx( x );

    float_t const fx0 = cx.fraction;

    float_t const fx1 = fx0 - 1.0f;

    float_t const wx = motor::math::fn< float_t >::smooth_step( fx0 );

    float_t const g00 = this_t::lattice( cx.index, fx0 );
    float_t const g10 = this_t::lattice( cx.index + 1u, fx1 );

    return motor::math::fn< float_t >::mix( wx, g00, g10 );
}

//***********************************************************************************
float_t gradient_noise::noise( float_t const x, float_t const y ) const noexcept
{
    detail::lattice_coordinate const cx( x );
    detail::lattice_coordinate const cy( y );

    float_t const fx0 = cx.fraction;
    float_t const fy0 = cy.fraction;

    float_t const fx1 = fx0 - 1.0f;
    float_t const fy1 = fy0 - 1.0f;

    float_t const wx = motor::math::fn< float_t >::smooth_step( fx0 );
    float_t const wy = motor::math::fn< float_t >::smooth_step( fy0 );

    float_t const g00 = this_t::lattice( cx.index, cy.index, fx0, fy0 );
    float_t const g10 = this_t::lattice( cx.index + 1u, cy.index, fx1, fy0 );
    float_t const g01 = this_t::lattice( cx.index, cy.index + 1u, fx0, fy1 );
    float_t const g11 = this_t::lattice( cx.index + 1u, cy.index + 1u, fx1, fy1 );

    float_t const l1 = motor::math::fn< float_t >::mix( wx, g00, g10 );
    float_t const l2 = motor::math::fn< float_t >::mix( wx, g01, g11 );
    return motor::math::fn< float_t >::mix( wy, l1, l2 );
}

//***********************************************************************************
float_t gradient_noise::noise( float_t const x, float_t const y, float_t const z ) const noexcept
{
    detail::lattice_coordinate const cx( x );
    detail::lattice_coordinate const cy( y );
    detail::lattice_coordinate const cz( z );

    float_t const fx0 = cx.fraction;
    float_t const fy0 = cy.fraction;
    float_t const fz0 = cz.fraction;

    float_t const fx1 = fx0 - 1.0f;
    float_t const fy1 = fy0 - 1.0f;
    float_t const fz1 = fz0 - 1.0f;

    float_t const wx = motor::math::fn< float_t >::smooth_step( fx0 );
    float_t const wy = motor::math::fn< float_t >::smooth_step( fy0 );
    float_t const wz = motor::math::fn< float_t >::smooth_step( fz0 );

    float_t const g000 = this_t::lattice( cx.index, cy.index, cz.index, fx0, fy0, fz0 );
    float_t const g100 = this_t::lattice( cx.index + 1u, cy.index, cz.index, fx1, fy0, fz0 );
    float_t const g010 = this_t::lattice( cx.index, cy.index + 1u, cz.index, fx0, fy1, fz0 );
    float_t const g110 = this_t::lattice( cx.index + 1u, cy.index + 1u, cz.index, fx1, fy1, fz0 );
    float_t const g001 = this_t::lattice( cx.index, cy.index, cz.index + 1u, fx0, fy0, fz1 );
    float_t const g101 = this_t::lattice( cx.index + 1u, cy.index, cz.index + 1u, fx1, fy0, fz1 );
    float_t const g011 = this_t::lattice( cx.index, cy.index + 1u, cz.index + 1u, fx0, fy1, fz1 );
    float_t const g111 =
        this_t::lattice( cx.index + 1u, cy.index + 1u, cz.index + 1u, fx1, fy1, fz1 );

    float_t const l1 = motor::math::fn< float_t >::mix( wx, g000, g100 );
    float_t const l2 = motor::math::fn< float_t >::mix( wx, g010, g110 );
    float_t const l3 = motor::math::fn< float_t >::mix( wx, g001, g101 );
    float_t const l4 = motor::math::fn< float_t >::mix( wx, g011, g111 );

    float_t const l5 = motor::math::fn< float_t >::mix( wy, l1, l2 );
    float_t const l6 = motor::math::fn< float_t >::mix( wy, l3, l4 );

    return motor::math::fn< float_t >::mix( wz, l5, l6 );
}

//***********************************************************************************
uint_t gradient_noise::get_num_entries( void_t ) const noexcept
{
    return _pt.get_num_entries();
}
