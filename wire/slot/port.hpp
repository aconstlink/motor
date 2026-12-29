// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include <motor/memory/global.h>
#include "sheet.hpp"

#include <cassert>
#include <exception>
#include <utility>

namespace motor::wire
{
namespace detail
{
// The named sheet owns each fixed slot. Keep its entry for the node's lifetime.
// Reconnect a port by changing its source, leaving the slot object in place.
template < typename T, template < typename > class Slot, typename Sheet >
class port
{
    Slot< T > * _slot;

  public:

    port( Sheet & sheet, motor::string_in_t name, T const & initial ) noexcept
    {
        auto slot = motor::shared( Slot< T >( initial ) );
        _slot = slot.mtr();

        if( !sheet.add( name, std::move( slot ) ) )
        {
            assert( false && "Duplicate wire port name" );
            std::terminate();
        }
    }

    port( port const & ) = delete;
    port( port && other ) noexcept : _slot( std::exchange( other._slot, nullptr ) ) {}

    Slot< T > * borrow( void_t ) const noexcept
    {
        return _slot;
    }
    motor::core::mtr_safe< Slot< T > > share( void_t ) const noexcept
    {
        return motor::share( _slot );
    }

    T const & get( void_t ) const noexcept
    {
        return _slot->get_value();
    }
    void_t set( T const & value ) noexcept
    {
        _slot->set_value( value );
    }
    void_t disconnect( void_t ) noexcept
    {
        _slot->disconnect();
    }
};

// Initialize the base once with inputs() or outputs(). Only member initializers
// use add(). On a move the base node transfers the sheets and the ports keep
// their slot addresses, so neither group should retain the old sheet address.
template < typename Sheet, template < typename > class Port >
class port_group
{
    Sheet * _registration_sheet;

  public:

    port_group( Sheet & sheet ) noexcept : _registration_sheet( &sheet ) {}
    port_group( port_group const & ) = delete;
    port_group( port_group && other ) noexcept : _registration_sheet( nullptr )
    {
        other._registration_sheet = nullptr;
    }

  protected:

    template < typename T >
    Port< T > add( motor::string_in_t name, T const & initial ) noexcept
    {
        assert( _registration_sheet != nullptr );
        return { *_registration_sheet, name, initial };
    }
};
} // namespace detail

template < typename T >
struct output : detail::port< T, output_slot, named_outputs_t >
{
    using base_t = detail::port< T, output_slot, named_outputs_t >;
    using base_t::base_t;

    // Normal node execution exchanges the whole output sheet after the kernel.
    bool_t exchange( void_t ) noexcept
    {
        return this->borrow()->exchange();
    }
};

template < typename T >
struct input : detail::port< T, input_slot, named_inputs_t >
{
    using base_t = detail::port< T, input_slot, named_inputs_t >;
    using base_t::base_t;

    bool_t from( output< T > const & source ) noexcept
    {
        return this->from( source.borrow() );
    }

    // Also accept a borrowed, motor-managed output from an existing node.
    bool_t from( output_slot< T > * const source ) noexcept
    {
        return source != nullptr && source->connect( this->share() );
    }

    bool_t from( motor::core::mtr_safe< output_slot< T > > ) = delete;

    bool_t has_changed( void_t ) const noexcept
    {
        return this->borrow()->has_changed();
    }
    T const & get_and_reset( void_t ) noexcept
    {
        return this->borrow()->get_value_and_reset();
    }
};

using input_group = detail::port_group< named_inputs_t, input >;
using output_group = detail::port_group< named_outputs_t, output >;
} // namespace motor::wire
