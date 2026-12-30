// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include <motor/wire/node/node.h>

#include <atomic>
#include <utility>

namespace motor::wire
{
// Connect this terminal node after the last join of a reusable graph.
// One update thread calls try_begin() before changing inputs or edges.
// On success, schedule exactly one run that reaches this node.
class update_sync_node : public motor::wire::unnamed_slots_node_t
{
    using base_t = motor::wire::unnamed_slots_node_t;
    motor_this_typedefs( update_sync_node );

    std::atomic< bool_t > _pending = false;

  public:

    explicit update_sync_node( motor::string_in_t name = "update sync" ) noexcept : base_t( name )
    {
    }

    update_sync_node( this_cref_t ) = delete;
    update_sync_node( this_rref_t other ) noexcept
        : base_t( std::move( other ) ), _pending( other._pending.load() )
    {
    }

    bool_t try_begin( void_t ) noexcept
    {
        // The task still resets its input count after execute() returns.
        if( _pending || this->borrow_task()->is_executing() ) return false;

        _pending = true;
        return true;
    }

    void_t execute( void_t ) noexcept override
    {
        _pending = false;
    }
};
motor_typedef( update_sync_node );
} // namespace motor::wire
