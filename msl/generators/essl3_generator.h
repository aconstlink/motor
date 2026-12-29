// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../typedefs.h"
#include "../parser_structs.hpp"
#include "generator_structs.hpp"

#include <motor/std/vector>

namespace motor
{
namespace msl
{
namespace essl
{
// OpenGL ES profile of the shared GLSL generator.
class MOTOR_MSL_API essl3_generator
{
    motor_this_typedefs( essl3_generator );

  public:

    essl3_generator( void_t ) noexcept {}
    essl3_generator( this_cref_t ) noexcept {}
    essl3_generator( this_rref_t ) noexcept {}
    ~essl3_generator( void_t ) {}

  public:

    // 1. filter
    // 2. make variable names
    // 3. generate code
    motor::msl::generated_code_t::shaders_t generate( motor::msl::generatable_cref_t genable_,
        motor::msl::variable_mappings_cref_t var_map_ ) noexcept;

    motor::msl::generated_code_t::code_t generate( motor::msl::generatable_cref_t genable,
        motor::msl::post_parse::config_t::shader_cref_t s,
        motor::msl::variable_mappings_cref_t var_mappings,
        motor::msl::api_type const type ) noexcept;
};
motor_typedef( essl3_generator );
} // namespace essl
} // namespace msl
} // namespace motor
