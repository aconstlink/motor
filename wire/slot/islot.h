// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../api.h"
#include "../typedefs.h"
#include "../release.hpp"

namespace motor
{
namespace wire
{
class MOTOR_WIRE_API islot
{
    motor_this_typedefs( islot );

  public:

    islot( void_t ) noexcept {}
    islot( this_cref_t ) = delete;

    virtual ~islot( void_t ) noexcept;

  public:

    virtual bool_t exchange( void_t ) noexcept = 0;
    virtual void_t disconnect( bool_t const propagate = true ) noexcept = 0;
};

class MOTOR_WIRE_API ioutput_slot : public islot
{
    motor_this_typedefs( ioutput_slot );

  public:

    virtual ~ioutput_slot( void_t ) noexcept;

  public:

    virtual bool_t exchange( void_t ) noexcept = 0;
    virtual void_t disconnect( bool_t const propagate = true ) noexcept = 0;
    virtual void_t disconnect(
        motor::wire::iinput_slot_ptr_t, bool_t const propagate = true ) noexcept = 0;
    virtual bool_t connect(
        motor::wire::iinput_slot_mtr_safe_t, bool_t const propagate = true ) noexcept = 0;

    // connects to all connected input slots
    virtual bool_t connect_to_inputs( motor::core::mtr_safe< ioutput_slot > ) noexcept = 0;

    virtual size_t num_inputs( void_t ) const noexcept
    {
        return 0;
    }
};
motor_typedef( ioutput_slot );

class MOTOR_WIRE_API iinput_slot : public islot
{
    motor_this_typedefs( iinput_slot );

  public:

    virtual ~iinput_slot( void_t ) noexcept;

  public:

    virtual bool_t exchange( void_t ) noexcept = 0;
    virtual void_t disconnect( bool_t const propagate = true ) noexcept = 0;
    virtual void_t disconnect(
        motor::wire::ioutput_slot_ptr_t, bool_t const propagate = true ) noexcept = 0;
    virtual bool_t connect(
        motor::wire::ioutput_slot_mtr_safe_t, bool_t const propagate = true ) noexcept = 0;

    // Only borrow for inspection while the graph topology is stable.
    virtual ioutput_slot_cptr_t borrow_output( void_t ) const noexcept
    {
        return nullptr;
    }
};
motor_typedef( iinput_slot );

} // namespace wire
} // namespace motor