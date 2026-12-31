// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "node.h"

#include <motor/log/global.h>

using namespace motor::wire;

//*****************************************************
inode::inode( motor::string_in_t n, motor::concurrent::task_mtr_t t ) noexcept
    : _task( motor::move( t ) ), _name( n )
{
}

//*****************************************************
inode::inode( this_rref_t rhv ) noexcept
    : _task( motor::move( rhv._task ) ), _incoming( std::move( rhv._incoming ) ),
      _outgoing( std::move( rhv._outgoing ) ), _name( std::move( rhv._name ) )

{
}

//*****************************************************
inode::~inode( void_t ) noexcept
{
#if 0
    if( _task != nullptr )
    {
        assert( !_task->is_executing() && 
            "The task is still in the loop. So releasing the node needs to wait."
            "The solution right now is to wait for all taks to be full executed in the scheduler."
            "Second solution would be to insert a sync_object in the task so other instances could wait for it." ) ;

        motor::log::global_t::critical( "[inode::~inode] : task did not finished executing." ) ;

        // _task->wait_for_sync() ;
    }
#elif 1
    // the task could still be in the loop. So before deleting the node,
    // be sure to wait for the task which has a captured this pointer.
    // @see make_task_funk
    if( _task != nullptr ) _task->wait_until_executed();
#endif

    motor::memory::release_ptr( _task );
    for( auto ptr : _incoming ) motor::memory::release_ptr( ptr );
    for( auto ptr : _outgoing ) motor::memory::release_ptr( ptr );
}

//*****************************************************
inode::inode( motor::concurrent::task_mtr_t t ) noexcept : _task( motor::move( t ) ) {}

//*****************************************************
inode::this_mtr_t inode::then( this_mtr_safe_t other ) noexcept
{
    if( this_t::add_outgoing( other ) )
    {
        other->add_incoming( this );
        _task->then( motor::share( other->task() ) );
    }

    // The outgoing edge retains the target even when it already existed.
    auto * const next = other.mtr();
    motor::release( other );

    return next;
}

//*****************************************************
motor::concurrent::task_mtr_safe_t inode::get_task( void_t ) noexcept
{
    return motor::share( _task );
}

//*****************************************************
void_t inode::disconnect( void_t ) noexcept
{
    // disconnect task
    {
        _task->disconnect();
    }

    // handle incoming
    // need to remove this from their outgoing
    {
        motor::concurrent::mrsw_t::writer_lock_t lk( _mtx_in );
        for( auto * ptr : _incoming )
        {
            ptr->remove_outgoing( this );
            motor::memory::release_ptr( ptr );
        }
        _incoming.clear();
    }

    // handle outgoing
    // need to remove this from their incoming
    {
        motor::concurrent::mrsw_t::writer_lock_t lk( _mtx_out );
        for( auto * ptr : _outgoing )
        {
            ptr->remove_incoming( this );
            motor::memory::release_ptr( ptr );
        }
        _outgoing.clear();
    }
}

//*****************************************************
void_t inode::disconnect( this_ptr_t const other ) noexcept
{
    // Keep the removed reference until both the task and wire edges are gone.
    auto const detach = [ other ]( nodes_t & nodes, motor::concurrent::mrsw_t & mtx )
    {
        motor::concurrent::mrsw_t::writer_lock_t lk( mtx );
        auto const iter = std::find( nodes.begin(), nodes.end(), other );
        if( iter == nodes.end() ) return false;

        nodes.erase( iter );
        return true;
    };

    if( detach( _incoming, _mtx_in ) )
    {
        auto const removed = _task->disconnect_incoming( other->_task );
        assert( removed && "Missing incoming task dependency" );
        other->remove_outgoing( this );
        motor::memory::release_ptr( other );
    }
    else if( detach( _outgoing, _mtx_out ) )
    {
        auto const removed = _task->disconnect_outgoing( other->_task );
        assert( removed && "Missing outgoing task dependency" );
        other->remove_incoming( this );
        motor::memory::release_ptr( other );
    }
}

//*****************************************************
void_t inode::disconnect_checked( this_ptr_t nptr ) noexcept
{
    if( nptr ) nptr->disconnect();
}

//*****************************************************
motor::string_cref_t inode::name( void_t ) const noexcept
{
    return _name;
}

//*****************************************************
void_t inode::set_name( motor::string_cref_t name ) noexcept
{
    _name = name;
}

//*****************************************************
void_t inode::add_incoming( this_ptr_t other ) noexcept
{
    motor::concurrent::mrsw_t::writer_lock_t lk( _mtx_in );
    auto iter = std::find( _incoming.begin(), _incoming.end(), other );
    if( iter != _incoming.end() ) return;

    _incoming.push_back( motor::share( other ) );
}

//*****************************************************
void_t inode::remove_incoming( this_ptr_t other ) noexcept
{
    motor::concurrent::mrsw_t::writer_lock_t lk( _mtx_in );
    auto iter = std::find( _incoming.begin(), _incoming.end(), other );
    if( iter == _incoming.end() ) return;

    motor::memory::release_ptr( *iter );
    _incoming.erase( iter );
}

//*****************************************************
bool_t inode::add_outgoing( this_ptr_t other ) noexcept
{
    motor::concurrent::mrsw_t::writer_lock_t lk( _mtx_out );
    auto iter = std::find( _outgoing.begin(), _outgoing.end(), other );
    if( iter != _outgoing.end() ) return false;

    _outgoing.push_back( motor::share( other ) );

    return true;
}

//*****************************************************
void_t inode::remove_outgoing( this_ptr_t other ) noexcept
{
    motor::concurrent::mrsw_t::writer_lock_t lk( _mtx_out );
    auto iter = std::find( _outgoing.begin(), _outgoing.end(), other );
    if( iter == _outgoing.end() ) return;

    motor::memory::release_ptr( *iter );
    _outgoing.erase( iter );
}

//*****************************************************
motor::concurrent::task_ptr_t inode::task( void_t ) noexcept
{
    return _task;
}
