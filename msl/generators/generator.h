// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "generator_structs.hpp"
#include "../parser_structs.hpp"

#include <motor/std/vector>

namespace motor
{
namespace msl
{
// generator using api specific generators
// to generate the source code
class MOTOR_MSL_API generator
{
    motor_this_typedefs( generator );

  private:

    motor::msl::generatable_t _genable;

  public:

    generator( void_t ) noexcept {}
    generator( motor::msl::generatable_rref_t gen ) noexcept : _genable( std::move( gen ) ) {}
    generator( this_cref_t rhv ) noexcept : _genable( rhv._genable ) {}
    generator( this_rref_t rhv ) noexcept : _genable( std::move( rhv._genable ) ) {}
    ~generator( void_t ) noexcept {}

  private:

    motor::msl::variable_mappings_t generate_mappings( void_t ) const noexcept;

  public:

    motor::msl::variable_mappings_t generate( motor::msl::generated_code_inout_t ) noexcept;

    // e.g G = motor::msl::glsl::generator_t
    template < typename G >
    motor::msl::generated_code_t generate( void_t ) noexcept
    {
        motor::msl::generated_code_t genc;
        motor::msl::variable_mappings_t mappings = this_t::generate( genc );

        genc.shaders = G().generate( _genable, mappings );
        return genc;
    }
};
motor_typedef( generator );
} // namespace msl
} // namespace motor