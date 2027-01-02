// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../../render_engine.hpp"
#include "../ifrontend.h"
#include "../../backend/gen4/backend.h"

#include "../command_status.hpp"

#include <algorithm>

namespace motor
{
namespace graphics
{
namespace gen4
{
class frontend : public motor::graphics::ifrontend
{
    motor_this_typedefs( frontend );

  private:

    motor::graphics::render_engine_ptr_t _re;
    motor::graphics::gen4::backend_ptr_t _be;

    // Release normally runs in the update phase, ahead of all draws. Keep releases
    // of copy and count operands ordered after this frame's streamout commands.
    motor::vector< motor::graphics::object_mtr_t > _streamout_users;

    bool_t used_by_streamout_command( motor::graphics::object_mtr_t obj ) const noexcept
    {
        return std::find( _streamout_users.begin(), _streamout_users.end(), obj ) != _streamout_users.end();
    }

    void_t track_streamout_user( motor::graphics::object_mtr_t obj ) noexcept
    {
        if( _streamout_users.empty() )
        {
            // Update runs after recording and before the next frame can be recorded.
            auto const clear = [ this ]( void_t ) { _streamout_users.clear(); };
            _re->send_update( { clear, clear } );
        }
        _streamout_users.emplace_back( obj );
    }

    void_t send_release( motor::graphics::object_mtr_t obj,
        motor::graphics::render_engine_t::command_t command ) noexcept
    {
        if( !this_t::used_by_streamout_command( obj ) )
        {
            _re->send_update( std::move( command ) );
            return;
        }
        // Only ready objects can have a pending request. Cancelling this release
        // leaves their backend resources intact.
        command.cancel_funk = [ obj, bid = _be->get_bid(), cancel = std::move( command.cancel_funk ) ]
        {
            motor::graphics::object_t::data_manipulator( obj, bid )
                .change_to_ready( motor::graphics::result::ok );
            cancel();
        };
        _re->send_execute( std::move( command ) );
    }

  public:

    frontend(
        motor::graphics::render_engine_ptr_t re, motor::graphics::gen4::backend_ptr_t be ) noexcept
        : _re( re ), _be( be )
    {
        _re->set_commit_snapshot_funk( [ be = _be ]( void_t ) //
        { be->commit_frame_snapshot(); } );
    }

    frontend( this_cref_t ) = delete;
    frontend( this_rref_t rhv ) noexcept
    {
        _re = motor::move( rhv._re );
        _be = motor::move( rhv._be );
        _streamout_users = std::move( rhv._streamout_users );
    }
    virtual ~frontend( void_t ) noexcept {}

    bool_t has_commands( void_t ) const noexcept
    {
        return _re->can_execute();
    }

    motor::graphics::render_engine_ptr_t get_render_engine( void_t ) noexcept
    {
        return _re;
    }

    virtual bool_t can_enter_frame( void_t ) const noexcept
    {
        return _re->can_enter_frame();
    }

    virtual motor::graphics::render_engine_ptr_t borrow_render_engine( void_t ) noexcept
    {
        return _re;
    }

  public:

    template < typename T >
    bool_t configure( typename motor::core::mtr_borrow< T >::mtr_t o ) noexcept
    {
        if( this_t::used_by_streamout_command( o ) ) return false;
        {
            auto const res = motor::graphics::object_t::data_manipulator( o, _be->get_bid() )
                                 .change_to_in_transit();

            if( !res ) return false;
        }

        _re->send_update( { [ =, this ]( void_t )
        {
            auto const res = _be->configure( o );

            // if the backend returns "in_transit" it will take
            // care of the states from here on. This may be the case
            // if the backend itself is multi-threaded too.
            if( res != motor::graphics::result::in_transit )
                motor::graphics::object_t::data_manipulator( o, _be->get_bid() )
                    .change_to_ready( res );
        } } );

        return true;
    }

    template < typename T >
    bool_t release( typename motor::core::mtr_borrow< T >::mtr_t o ) noexcept
    {
        {
            auto const res = motor::graphics::object_t::data_manipulator( o, _be->get_bid() )
                                 .change_to_in_transit();

            if( !res ) return false;
        }

        this_t::send_release( o, { [ =, this ]( void_t )
        {
            auto const res = _be->release( o );

            // if the backend returns "in_transit" it will take
            // care of the states from here on. This may be the case
            // if the backend itself is multi-threaded too.
            if( res != motor::graphics::result::in_transit )
                motor::graphics::object_t::data_manipulator( o, _be->get_bid() )
                    .change_to_raw( res );
        } } );

        return true;
    }

    // takes the managed pointer and releases it after
    // the backend function is called. This function can be
    // used to let the fontend release the last instance
    // of an object.
    // e.g. if the owner calls, call it like so:
    // fe->release( motor::move( some_obj ) ) ;
    // => the application layer does not need to wait for
    // the release!
    template < typename T >
    bool_t release( motor::core::mtr_safe< T > o ) noexcept
    {
        {
            auto const res = motor::graphics::object_t::data_manipulator( o, _be->get_bid() )
                                 .change_to_in_transit();

            if( !res )
            {
                return false;
            }
        }

        this_t::send_release( o.mtr(), { [ =, this, mtr = o.mtr() ]( void_t )
        {
            auto const res = _be->release( mtr );

            if( res != motor::graphics::result::in_transit )
                motor::graphics::object_t::data_manipulator( mtr, _be->get_bid() )
                    .change_to_raw( res );
            motor::memory::release_ptr( mtr );
        }, [ mtr = o.mtr() ]( void_t ) { motor::memory::release_ptr( mtr ); } } );

        return true;
    }

    this_ref_t update( motor::graphics::geometry_object_borrow_t::mtr_t o ) noexcept
    {
        if( this_t::used_by_streamout_command( o ) )
        {
            motor::log::global_t::error( "Cannot update geometry with a pending streamout copy" );
            return *this;
        }
        _re->send_update( { [ =, this ]( void_t )
        {
            _be->update( o );
        } } );

        return *this;
    }

    this_ref_t update( motor::graphics::array_object_borrow_t::mtr_t o ) noexcept
    {
        _re->send_update( { [ =, this ]( void_t )
        {
            _be->update( o );
        } } );

        return *this;
    }

    this_ref_t update( motor::graphics::streamout_object_borrow_t::mtr_t o ) noexcept
    {
        if( this_t::used_by_streamout_command( o ) )
        {
            motor::log::global_t::error( "Cannot update streamout with a pending copy or count request" );
            return *this;
        }
        _re->send_update( { [ =, this ]( void_t )
        {
            _be->update( o );
        } } );

        return *this;
    }

    this_ref_t update( motor::graphics::image_object_borrow_t::mtr_t o ) noexcept
    {
        _re->send_update( { [ =, this ]( void_t )
        {
            _be->update( o );
        } } );

        return *this;
    }

    // Queue immediately after unuse(streamout), before recording the next capture.
    // Keep the source reserved until the count (and any dependent copy) is consumed.
    motor::graphics::gen4::backend::streamout_count_t request_streamout_count(
        motor::graphics::streamout_object_borrow_t::mtr_t src ) noexcept
    {
        backend::streamout_count_t ticket;
        auto const bid = _be->get_bid();
        if( !src || !src->is_ready( bid ) ) return ticket;

        this_t::track_streamout_user( src );
        using state_t = backend::count_state;
        ticket._state = std::allocate_shared< state_t >(
            motor::memory::allocator< state_t >( "streamout count" ), src->get_oid( bid ) );
        std::weak_ptr< state_t > const request = ticket._state;
        _re->send_execute( { [ be = _be, request ] { be->request_streamout_count( request ); },
            [ request ]
            {
                if( auto state = request.lock() ) state->status.store( result::failed );
            } } );
        return ticket;
    }

    // CPU-only snapshot of the originating capture, independent of the current window.
    // An empty capture is ok with zero written primitives.
    // In transit or failed leaves the caller's output unchanged.
    static motor::graphics::result try_get_streamout_count(
        backend::streamout_count_cref_t ticket, uint64_t & written ) noexcept
    {
        auto const & state = ticket._state;
        if( !state ) return result::failed;
        auto const res = state->status.load( std::memory_order_acquire );
        if( res == result::ok ) written = state->written;
        return res;
    }

    // Both objects must already be configured on this frontend. As for use(),
    // keep the borrowed objects, their layouts, sizes and buffering mode unchanged
    // through execution. Issue copy after unuse(streamout), before the next capture.
    // Success means the request was accepted, not that the GPU has completed it.
    bool_t copy_streamout( motor::graphics::streamout_object_borrow_t::mtr_t src,
        motor::graphics::geometry_object_borrow_t::mtr_t dst,
        motor::graphics::gen4::backend::copy_detail_cref_t cd ) noexcept
    {
        if( !src || !dst || !src->is_ready( _be->get_bid() ) || !dst->is_ready( _be->get_bid() ) ||
            !cd.valid( *src, *dst ) ) return false;
        if( cd.num_elems == 0 ) return true;

        this_t::track_streamout_user( src );
        _streamout_users.emplace_back( dst );
        _re->send_execute( { [ be = _be, src, dst, cd ]( void_t )
        {
            if( be->copy_streamout( src, dst, cd ) != motor::graphics::result::ok )
                motor::log::global_t::error< 1024 >( "Streamout copy failed: %s -> %s",
                    src->name().c_str(), dst->name().c_str() );
        } } );
        return true;
    }

    this_ref_t use( motor::graphics::framebuffer_object_borrow_t::mtr_t o ) noexcept
    {
        _re->send_execute( { [ =, this ]( void_t )
        {
            _be->use( o );
        } } );

        return *this;
    }

    this_ref_t use( motor::graphics::streamout_object_borrow_t::mtr_t o ) noexcept
    {
        _re->send_execute( { [ =, this ]( void_t )
        {
            _be->use( o );
        } } );

        return *this;
    }

    this_ref_t unuse( motor::graphics::gen4::backend::unuse_type const t ) noexcept
    {
        _re->send_execute( { [ =, this ]( void_t )
        {
            _be->unuse( t );
        } } );

        return *this;
    }

    this_ref_t push( motor::graphics::state_object_borrow_t::mtr_t so, size_t const sid = 0,
        bool_t const push = true ) noexcept
    {
        _re->send_execute( { [ =, this ]( void_t )
        {
            _be->push( so, sid, push );
        } } );

        return *this;
    }

    this_ref_t pop( motor::graphics::gen4::backend::pop_type const pt ) noexcept
    {
        _re->send_execute( { [ =, this ]( void_t )
        {
            _be->pop( pt );
        } } );

        return *this;
    }

    this_ref_t render( motor::graphics::render_object_borrow_t::mtr_t o,
        motor::graphics::gen4::backend::render_detail_cref_t rd ) noexcept
    {
        _re->send_update( { [ =, this ]( void_t )
        {
            _be->prepare_render( o, rd );
        } } );

        _re->send_execute( { [ =, this ]( void_t )
        {
            _be->render( rd );
            //_be->render( o, rd ) ;
        } } );

        return *this;
    }

    this_ref_t render( motor::graphics::msl_object_borrow_t::mtr_t o,
        motor::graphics::gen4::backend::render_detail_cref_t rd ) noexcept
    {
        _re->send_update( { [ =, this ]( void_t )
        {
            _be->prepare_render( o, rd );
        } } );

        _re->send_execute( { [ =, this ]( void_t )
        {
            _be->render( rd );
            //_be->render( o, rd ) ;
        } } );

        return *this;
    }

    void_t force_context_swap( void_t ) noexcept
    {
        _re->send_execute( { [ = ]( void_t ) {
        } } );
    }

    enum class fence_phase
    {
        invalid,
        update,
        // commit,
        execute
    };
    using fence_funk_t = std::function< void_t( fence_phase const ) >;
    void_t fence( fence_funk_t funk ) noexcept
    {
        _re->send_update( { [ = ]( void_t )
        { funk( motor::graphics::gen4::frontend::fence_phase::update ); }, [ = ]( void_t )
        {
            funk( motor::graphics::gen4::frontend::fence_phase::update );
        } } );

        _re->send_execute( { [ = ]( void_t )
        { funk( motor::graphics::gen4::frontend::fence_phase::execute ); }, [ = ]( void_t )
        {
            funk( motor::graphics::gen4::frontend::fence_phase::execute );
        } } );
    }

  public:

    bool_t decode( motor::graphics::command_status_cref_t cs,
        motor::graphics::command_status::status & ret ) const noexcept
    {
        return cs.get_status( _be->get_bid(), ret );
    }

    motor::graphics::command_status::status decode(
        motor::graphics::command_status_cref_t cs ) const noexcept
    {
        motor::graphics::command_status::status ret;
        auto res = cs.get_status( _be->get_bid(), ret );
        return res ? ret : motor::graphics::command_status::status::invalid;
    }

  public:

    motor::graphics::object_t::data_manipulator::state_pair_t decode(
        motor::graphics::object_mtr_t obj ) const noexcept
    {
        return motor::graphics::object_t::data_manipulator( obj, _be->get_bid() ).get_status();
    }
};
motor_typedef( frontend );
} // namespace gen4
} // namespace graphics
} // namespace motor