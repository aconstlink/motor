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

template < typename S, typename R >
class timed_state_machine
{
    static_assert( std::is_enum_v< S >, "State must be an enum type" );
    static_assert( std::is_enum_v< R >, "Result must be an enum type" );

    using this_t_ = timed_state_machine< S, R >;
    motor_this_typedefs( this_t_ );

  public:

    using time_ms_t = std::uint64_t;
    using action_t = std::function< void_t( void_t ) >;
    using state_t = S;
    using result_t = R;

  public:

    enum class call_state
    {
        enter,
        leave,

        // designed to be used with
        // timeline scratching. if the time
        // goes backwards via a timeline, the
        // next state may not be reachable anymore.
        // so this will become == true
        // this basically means, go to your failed
        // state
        abort
    };

    struct state_funk_params
    {
        state_t cur_state;
        call_state call_type;
    };
    using state_funk_t = std::function< result_t( state_funk_params const & ) >;

  private:

    struct timed_state
    {
        state_t s;
        time_ms_t dur;
        bool_t is_entered;
    };
    using timed_state_t = timed_state;
    using timed_states_t = motor::vector< timed_state_t >;
    timed_states_t _states;

    // a -> b
    // if result is met and duration
    // of current state has passed
    struct transition
    {
        state_t a;
        state_t b;
        result_t r;
    };
    using transition_t = transition;
    using transitions_t = motor::vector< transition_t >;
    transitions_t _transitions;

    time_ms_t _now = 0;
    time_ms_t _entered_at = 0;

    time_ms_t _beg_ms = 0;
    time_ms_t _max_ms = 0;

    size_t _state_id = size_t( 0 );

    bool_t _is_state_initialized = false;

  public:

    timed_state_machine( time_ms_t const begin_ms = 0 ) noexcept : _beg_ms( begin_ms ) {}

    // the first state added is the init state
    // the funk is called per call_state. @see call_state
    // it goes like so: enter -> update -> leave
    // the result is always checked if a transition is met
    // if no transition exists, the state machine stays in its current state
    void_t add_state( state_t const s, time_ms_t const dur ) noexcept
    {
        size_t i = size_t( -1 );
        while( ++i < _states.size() && s != _states[ i ].s );
        if( i == _states.size() )
        {
            if( i == 0 ) _state_id = 0;
            _states.emplace_back( this_t::timed_state{ s, dur, false } );
            return;
        }
        _states[ i ].dur = dur;
        _max_ms += dur;
    }

    // this transition is made if the user function returns res on leave.
    void_t add_transition( state_t const from, state_t const to, result_t const res ) noexcept
    {
        size_t i = size_t( -1 );
        while( ++i < _transitions.size() &&
               !( _transitions[ i ].a == from && _transitions[ i ].b == to &&
                   _transitions[ i ].r == res ) );

        if( i != _transitions.size() ) return;

        _transitions.emplace_back( this_t::transition_t{ from, to, res } );
    }

    // At most one timeout per advancing tick, so a new clip gets its full duration.
    void_t update( time_ms_t const now, state_funk_t funk ) noexcept
    {
        while( this_t::do_state_change( now, funk ) );
    }

  private:

    bool_t entered( void_t ) const noexcept
    {
        assert( _state_id < _states.size() && "no states added" );
        return _states[ _state_id ].is_entered;
    }

    this_t::time_ms_t duration( void_t ) const noexcept
    {
        assert( _state_id < _states.size() && "no states added" );
        return _states[ _state_id ].dur;
    }

    this_t::timed_state const & get_timed_state( void_t ) const noexcept
    {
        assert( _state_id != size_t( -1 ) && "init state first, use add_state for example" );
        return _states[ _state_id ];
    }

    this_t::timed_state & get_timed_state( void_t ) noexcept
    {
        assert( _state_id != size_t( -1 ) && "init state first, use add_state for example" );
        return _states[ _state_id ];
    }

    state_t state( void_t ) const noexcept
    {
        assert( _state_id != size_t( -1 ) && "init state first, use add_state for example" );
        return _states[ _state_id ].s;
    }

    bool_t do_state_change( this_t::time_ms_t const now, this_t::state_funk_t funk ) noexcept
    {
        assert( _state_id < _states.size() && "no state was added" );

        if( !this_t::entered() )
        {
            funk( { .cur_state = this_t::state(), .call_type = this_t::call_state::enter } );
            _states[ _state_id ].is_entered = true;
        }

        bool_t const stay_in_state = _entered_at + this_t::duration() > now;
        bool_t const abort_proc = now < _entered_at;

        auto const ct = abort_proc ? this_t::call_state::abort : this_t::call_state::leave;

        if( stay_in_state && !abort_proc ) return false;

        result_t const res = funk( { .cur_state = this_t::state(), .call_type = ct } );

        state_t new_state;

        // find new state
        {
            size_t i = size_t( -1 );
            while( ++i < _transitions.size() &&
                   !( _transitions[ i ].a == this_t::state() && _transitions[ i ].r == res ) );

            if( i == _transitions.size() ) return false;

            new_state = _transitions[ i ].b;
        }

        size_t old_state_id = _state_id;
        size_t new_state_id = _state_id;

        // find if state exists
        {
            size_t j = size_t( -1 );
            while( ++j < _states.size() && _states[ j ].s != new_state );

            if( j == _states.size() ) return false;

            new_state_id = j;
        }

        {
            _states[ old_state_id ].is_entered = false;
            _states[ new_state_id ].is_entered = true;
            _state_id = new_state_id;
            _entered_at += _states[ old_state_id ].dur;
        }

        if( ct == this_t::call_state::abort ) _entered_at = 0;

        if( old_state_id != new_state_id )
        {
            funk( { .cur_state = this_t::state(), .call_type = this_t::call_state::enter } );
            return true;
        }

        return false;
    }
};
} // namespace motor::core
