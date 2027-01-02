// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../typedefs.h"

#include <cmath>
#include <limits>

namespace motor::noise::detail
{
struct lattice_coordinate
{
    uint_t index = 0;
    float_t fraction;

    explicit lattice_coordinate( float_t const position ) noexcept
    {
        auto const origin = std::floor( position );
        fraction = position - origin;

        // Convert negative cells to a signed integer before the permutation masks the index.
        constexpr float_t limit = -float_t( std::numeric_limits< int_t >::lowest() );
        if( origin >= -limit && origin < limit )
        {
            index = uint_t( int_t( origin ) );
        }
        else if( std::isfinite( origin ) )
        {
            // All supported table sizes are powers of two that divide this limit.
            index = uint_t( int_t( std::fmod( origin, limit ) ) );
        }
    }
};
} // namespace motor::noise::detail
