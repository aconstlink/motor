// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "value_noise.h"
#include "lattice_coordinate.hpp"

#include "../permutation_table.h"

#include <motor/math/interpolation/interpolate.hpp>
#include <motor/math/utility/fn.hpp>

using namespace motor::noise;

//***********************************************************************************
value_noise::value_noise( void_t ) noexcept : _noises{ 0.0f } {}

//***********************************************************************************
value_noise::value_noise( uint_t const seed, uint_t const bit, uint_t const num_mixes ) noexcept
    : _pt( seed, bit, num_mixes )
{
    _noises.resize( this_t::get_num_entries() );

    uint_t const value_limit = _pt.get_upper_bound();

    for( uint_t i = 0; i < this_t::get_num_entries(); ++i )
    {
        uint_t const ptv = _pt.permute_at( i );

        _noises[ i ] = ( (float_t)( ( ptv & value_limit ) / (double_t)value_limit ) ) * 2.0f - 1.0f;
    }
}

//***********************************************************************************
value_noise::value_noise( this_rref_t rhv ) noexcept : _pt( std::move( rhv._pt ) )
{
    _noises = std::move( rhv._noises );
}

//***********************************************************************************
value_noise::~value_noise( void_t ) noexcept {}

//***********************************************************************************
value_noise::this_ref_t value_noise::operator=( this_cref_t rhv ) noexcept
{
    _pt = rhv._pt;
    _noises = rhv._noises;
    return *this;
}

//***********************************************************************************
value_noise::this_ref_t value_noise::operator=( this_rref_t rhv ) noexcept
{
    _pt = std::move( rhv._pt );
    _noises = std::move( rhv._noises );
    return *this;
}

//***********************************************************************************
float_t value_noise::lattice( uint_t const i0 ) const noexcept
{
    return _noises[ _pt.permute_at( i0 ) ];
}

//***********************************************************************************
float_t value_noise::lattice( uint_t const i0, uint_t const i1 ) const noexcept
{
    return _noises[ _pt.permute_at( i0, i1 ) ];
}

//***********************************************************************************
float_t value_noise::lattice( uint_t const i0, uint_t const i1, uint_t const i2 ) const noexcept
{
    return _noises[ _pt.permute_at( i0, i1, i2 ) ];
}

//***********************************************************************************
float_t value_noise::noise( motor::math::vec2f_cref_t p ) const noexcept
{
    return this_t::noise( p.x(), p.y() );
}

//***********************************************************************************
float_t value_noise::noise( motor::math::vec3f_cref_t p ) const noexcept
{
    return this_t::noise( p.x(), p.y(), p.z() );
}

//***********************************************************************************
float_t value_noise::noise( float_t const x ) const noexcept
{
    detail::lattice_coordinate const cx( x );
    auto const wx = motor::math::fn< float_t >::smooth_step( cx.fraction );

    return motor::math::interpolation< float_t >::linear(
        lattice( cx.index ), lattice( cx.index + 1u ), wx );
}

float_t value_noise::noise( float_t const x, float_t const y ) const noexcept
{
    detail::lattice_coordinate const cx( x );
    detail::lattice_coordinate const cy( y );

    auto const wx = motor::math::fn< float_t >::smooth_step( cx.fraction );
    auto const wy = motor::math::fn< float_t >::smooth_step( cy.fraction );

    using interpolation_t = motor::math::interpolation< float_t >;
    auto const lower = interpolation_t::linear(
        lattice( cx.index, cy.index ), lattice( cx.index + 1u, cy.index ), wx );
    auto const upper = interpolation_t::linear(
        lattice( cx.index, cy.index + 1u ), lattice( cx.index + 1u, cy.index + 1u ), wx );

    return interpolation_t::linear( lower, upper, wy );
}

float_t value_noise::noise( float_t const x, float_t const y, float_t const z ) const noexcept
{
    detail::lattice_coordinate const cx( x );
    detail::lattice_coordinate const cy( y );
    detail::lattice_coordinate const cz( z );

    auto const wx = motor::math::fn< float_t >::smooth_step( cx.fraction );
    auto const wy = motor::math::fn< float_t >::smooth_step( cy.fraction );
    auto const wz = motor::math::fn< float_t >::smooth_step( cz.fraction );

    // Interpolate the four corners of each XY plane, then blend the two planes along Z.
    using interpolation_t = motor::math::interpolation< float_t >;
    auto const plane = [ & ]( uint_t const iz ) noexcept
    {
        auto const lower = interpolation_t::linear(
            lattice( cx.index, cy.index, iz ), lattice( cx.index + 1u, cy.index, iz ), wx );
        auto const upper = interpolation_t::linear( lattice( cx.index, cy.index + 1u, iz ),
            lattice( cx.index + 1u, cy.index + 1u, iz ), wx );

        return interpolation_t::linear( lower, upper, wy );
    };

    return interpolation_t::linear( plane( cz.index ), plane( cz.index + 1u ), wz );
}

//***********************************************************************************
uint_t value_noise::get_num_entries( void_t ) const noexcept
{
    return _pt.get_num_entries();
}
