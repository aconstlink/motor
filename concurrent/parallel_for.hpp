// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "range_1d.hpp"

#include "global.h"
#include "semaphore.hpp"

#include <functional>
#include <thread>

namespace motor
{
namespace concurrent
{
template < typename T >
using funk_t = std::function< void_t( motor::concurrent::range_1d< T > const & ) >;

template < typename T >
void_t parallel_for( range_1d< T > const & r, funk_t< T > const f )
{
    T const count = r.difference();
    size_t const num_splits = size_t( count ) < 100 ? 0 : std::thread::hardware_concurrency();

    if( num_splits == 0 )
    {
        f( r );
        return;
    }

    T const per_task = count / T( num_splits );
    T const remainder = count - per_task * T( num_splits );
    size_t const num_tasks = num_splits + ( remainder > 0 ? 1 : 0 );

    semaphore_t sem_counter( num_tasks );
    T start = r.begin();

    for( size_t i = 0; i < num_tasks; ++i )
    {
        T const end = i == num_splits ? r.end() : start + per_task;
        range_1d< T > const part( start, end );

        // Each task owns its range, including the optional remainder.
        auto const run = [ part, &f, &sem_counter ]( task_t::task_funk_param_in_t )
        {
            f( part );
            --sem_counter;
        };

        global_t::schedule( motor::shared( task_t( run ) ), schedule_type::pool );
        start = end;
    }

    global_t::yield( [ &sem_counter ]( void_t ) { return sem_counter != 0; } );

#if 0
            size_t const num_threads = std::thread::hardware_concurrency() ;

            motor_typedefs( motor::concurrent::job_1d<T>, job ) ;

            if( size_t( r.difference() ) < num_threads * 50 )
            {
                job_1d< T >( r, f ).execute() ;
                return ;
            }

            motor_typedefs( motor::concurrent::range_1d<T>, range ) ;
            motor_typedefs( motor::memory::experimental::arena< job_t >, job_arena ) ;

            static job_arena_t local_arena ;

            T const per_job = r.difference() / T( num_threads ) ;
            T const rest_job = r.difference() - per_job * T( num_threads ) ;

            T start = r.begin() ;

            motor::concurrent::mutex_t mtx ;
            motor::concurrent::condition_variable_t cv ;

            size_t num_jobs = num_threads + ( rest_job > 0 ? 1 : 0 ) ;

            // 1. issue number of threads jobs
            {
                for( size_t i = 0; i < num_threads; ++i )
                {
                    T end = start + per_job ;
                    range_t lr( start, end ) ;

                    job_ptr_t jptr = local_arena.alloc( job_t( lr, f ) ) ;

                    motor::concurrent::global::job_scheduler()->schedule( jptr, [&] ( motor::concurrent::ijob_ptr_t j )
                    {
                        {
                            motor::concurrent::lock_guard_t lk( mtx ) ;
                            --num_jobs ;
                        }
                        cv.notify_all() ;

                        local_arena.dealloc( static_cast< job_ptr_t >( j ) ) ;

                    } ) ;

                    start = end ;
                }
            }

            // 2. if required jobs do not divide equally, issue rest job
            {
                if( rest_job > 0 )
                {
                    T end = start + rest_job ;
                    range_t lr( start, end ) ;

                    job_ptr_t jptr = local_arena.alloc( job_t( lr, f ) ) ;

                    motor::concurrent::global::job_scheduler()->schedule( jptr, [&] ( motor::concurrent::ijob_ptr_t j )
                    {
                        {
                            motor::concurrent::lock_t lk( mtx ) ;
                            --num_jobs ;
                        }
                        cv.notify_all() ;

                        local_arena.dealloc( static_cast< job_ptr_t >( j ) ) ;

                    } ) ;
                }
            }

            // 3. wait for all jobs to be finished
            {
                motor::concurrent::lock_t lk( mtx ) ;
                while( num_jobs > 0 ) cv.wait( lk ) ;
            }

#endif
}

} // namespace concurrent
} // namespace motor
