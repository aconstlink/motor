// SPDX-FileCopyrightText: 2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include <motor/std/hash_map>
#include <motor/std/vector>

#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <set>
#include <type_traits>
#include <utility>

namespace motor::core
{

// will init with the first state of S
template < typename S >
class timed_state_machine
{
    static_assert( std::is_enum_v< S >, "State must be an enum type" );

    motor_this_typedefs( timed_state_machine< S > );

  public:

    using time_ms_t = std::uint64_t;
    using action_t = std::function< void_t( void_t ) >;
    using state_t = S;

  private:

    struct action_data
    {
        state_t state;
        action_t action;
    };
    using actions_t = motor::vector< action_data >;
    actions_t _actions;

    struct timed_state
    {
        state_t s;
        time_ms_t dur;
    };
    using timed_state_t = timed_state;
    using timed_states_t = motor::vector< timed_state_t >;
    timed_states_t _timed_states;

    // a -> b
    // stays in t for dur
    struct transition
    {
        state_t a;
        state_t b;
    };
    using transition_t = transition;
    using transitions_t = motor::vector< transition_t >;
    transitions_t _transitions;

    time_ms_t _now;
    time_ms_t _entered_at;

    size_t _state_id = size_t( -1 );

  private:

    void change_state( state_t const state ) noexcept
    {
        {
            size_t i = size_t( -1 );
            while( ++i < _timed_states.size() && _timed_states[ i ].s != state );
            assert( i != _timed_states.size() && "state must exist" );

            _state_id = i;
        }

        _entered_at = _now;

        size_t i = size_t( -1 );
        while( ++i < _actions.size() && _actions[ i ].state != state );

        if( i == _actions.size() ) return;

        _actions[ i ].action();
    }

    this_t::time_ms_t duration( void_t ) const noexcept
    {
        assert( _state_id < _timed_states.size() && "no states added" );
        return _timed_states[ _state_id ].dur;
    }

  public:

    void_t reset_hard_to( state_t const s ) noexcept
    {
        _state_id = 0;
        _now = 0;
        _entered_at = 0;
    }

    // attach an action to a state. if the state is changed to,
    // the action is executed.
    void_t attach_action( state_t const state, action_t action ) noexcept
    {
        size_t i = size_t( -1 );
        while( ++i < _actions.size() && _actions[ i ].state != state );

        if( i == _actions.size() )
        {
            _actions.emplace_back( { state, action } );
            return;
        }

        _actions[ i ].action = action;
    }

    // the first state added is the init state
    void_t add_state( state_t const s, time_ms_t const dur ) noexcept
    {
        size_t i = size_t( -1 );
        while( ++i < _timed_states.size() && s != _timed_states[ i ].s );
        if( i == _timed_states.size() )
        {
            if( i == 0 ) _state_id = 0;
            _timed_states.emplace_back( this_t::timed_state{ s, dur } );
            return;
        }

        _timed_states[ i ].dur = dur;
    }

    void_t add_transition( state_t const from, state_t const to ) noexcept
    {
        size_t i = size_t( -1 );
        while( ++i < _transitions.size() &&
               !( _transitions[ i ].a == from && _transitions[ i ].b == to ) );

        if( i != _transitions.size() ) return;

        _transitions.emplace_back( this_t::transition_t{ from, to } );
    }

    state_t state( void_t ) const noexcept
    {
        assert( _state_id != size_t( -1 ) && "init state first, use add_state for example" );
        return _timed_states[ _state_id ].s;
    }

    // A requested transition starts at the last known scene time.
    bool_t transition_state_to( state_t const target ) noexcept
    {
        if( ( _now - _entered_at ) <= this_t::duration() ) return false;
        if( this_t::state() == target ) return false;

        size_t i = size_t( -1 );
        while( ++i < _transitions.size() &&
               !( _transitions[ i ].a == this_t::state() && _transitions[ i ].b == target ) );

        if( i == _transitions.size() )
        {
            motor::log::global_t::warning( "[timed_state_manager] : transition does not exist" );
            return false;
        }

        this_t::change_state( target );

        return true;
    }

    // At most one timeout per advancing tick, so a new clip gets its full duration.
    void_t update( time_ms_t const scene_ms ) noexcept
    {
        if( _entered_at > scene_ms )
        {
            _entered_at = scene_ms;
        }
        _now = scene_ms;
    }
};
} // namespace motor::core
