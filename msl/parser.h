// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "api.h"
#include "typedefs.h"
#include "parser_structs.hpp"
#include <motor/std/vector>

namespace motor
{
namespace msl
{
class MOTOR_MSL_API parser
{
    motor_this_typedefs( parser );

  private:

    motor::string_t _name;

  public:

    motor_typedefs( motor::vector< motor::string_t >, statements );

    parser( motor::string_cref_t name ) : _name( name ) {}
    ~parser( void_t ) {}

    motor::msl::post_parse::document_t process( motor::string_cref_t file ) noexcept;
    motor::msl::post_parse::document_t process( motor::string_rref_t file ) noexcept;
};
motor_typedef( parser );
} // namespace msl
} // namespace motor
