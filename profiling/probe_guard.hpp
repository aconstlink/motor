// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "global.h"

namespace motor
{
namespace profiling
{

class probe_guard
{
  private:

    // static probe id
    size_t _id;

    // run-time probe array idx
    size_t _idx;

  public:

    inline probe_guard( size_t const id ) noexcept : _id( id )
    {
#if MOTOR_PROFILING
        _idx = motor::profiling::global_t::manager().begin_probe( id );
#endif
    }

    inline ~probe_guard( void_t ) noexcept
    {
#if MOTOR_PROFILING
        motor::profiling::global_t::manager().end_probe( _idx );
#endif
    }
};

#if MOTOR_PROFILING
#define MOTOR_PROFILING_CAT_( a, b ) a##b##_
#define MOTOR_PROFILING_CAT( a, b ) MOTOR_PROFILING_CAT_( a, b )
#define MOTOR_PROFILING_VARNAME( Var ) MOTOR_PROFILING_CAT( Var, __LINE__ )

#define MOTOR_PROFILING_PROBE( category, name, kind )                                              \
    static size_t const MOTOR_PROFILING_VARNAME( _motor_probe_id_ ) =                              \
        ::motor::profiling::global_t::manager().gen_id(                                            \
            category, name, ::motor::profiling::probe_type::kind );                                \
    ::motor::profiling::probe_guard MOTOR_PROFILING_VARNAME( _motor_probe_guard_ )(                \
        MOTOR_PROFILING_VARNAME( _motor_probe_id_ ) );

#define MOTOR_PROBE_MARKER( category, name )                                                       \
    do                                                                                             \
    {                                                                                              \
        static size_t const MOTOR_PROFILING_VARNAME( _motor_marker_id_ ) =                         \
            ::motor::profiling::manager_t::gen_id(                                                 \
                category, name, ::motor::profiling::probe_type::marker );                          \
        ::motor::profiling::global_t::manager().mark(                                              \
            MOTOR_PROFILING_VARNAME( _motor_marker_id_ ) );                                        \
    } while( false )
#else
#define MOTOR_PROFILING_PROBE( category, name, kind )
#define MOTOR_PROBE_MARKER( category, name )
#endif

#define MOTOR_PROBE( category, name ) MOTOR_PROFILING_PROBE( category, name, scope )
#define MOTOR_PROBE_LOCK_ACQUIRE( category, name )                                                 \
    MOTOR_PROFILING_PROBE( category, name, lock_acquire )
#define MOTOR_PROBE_WAIT( category, name ) MOTOR_PROFILING_PROBE( category, name, wait )
#define MOTOR_PROBE_PHASE( category, name ) MOTOR_PROFILING_PROBE( category, name, phase )
#define MOTOR_PROBE_IDLE( category, name ) MOTOR_PROFILING_PROBE( category, name, idle )

} // namespace profiling
} // namespace motor
