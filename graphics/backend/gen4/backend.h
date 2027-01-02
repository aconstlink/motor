// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT


#pragma once

#include "types.h"

#include "../../api.h"
#include "../../result.h"
#include "../../protos.h"
#include "../bid_generator.h"

#include "../../object/msl_object.h"
#include "../../object/shader_object.h"
#include "../../object/render_object.h"
#include "../../object/geometry_object.h"
#include "../../object/image_object.h"
#include "../../object/framebuffer_object.h"
#include "../../object/state_object.h"
#include "../../object/array_object.h"
#include "../../object/streamout_object.h"
#include "../../variable/variable_set.hpp"
#include "../../state/state_set.h"

#include <atomic>
#include <cstdint>
#include <memory>

namespace motor
{
    namespace graphics
    {
        namespace gen4
        {
            class frontend ;
            class MOTOR_GRAPHICS_API backend
            {
                motor_this_typedefs( backend ) ;

            public:

                struct window_info
                {
                    size_t width = 0 ;
                    size_t height = 0 ;
                };
                motor_typedef( window_info ) ;
                virtual void_t set_window_info( window_info_cref_t ) noexcept = 0 ;

                struct render_detail
                {
                    size_t start = size_t( 0 ) ;
                    size_t num_elems = size_t( -1 ) ;
                    size_t varset = size_t( 0 ) ;
                    size_t geo = size_t( 0 ) ;
                    size_t state_set = size_t( -1 ) ;
                    bool_t feed_from_streamout = false ;
                    bool_t use_streamout_count = false ;

                    // only used if msl is rendered
                    size_t ro_idx = size_t( 0 ) ;
                };
                motor_typedef( render_detail ) ;

                // Offsets and count are in vertices of stream zero. The caller must
                // know how many vertices were written. Capacity is only an upper bound.
                struct copy_detail
                {
                    size_t src_start = 0 ;
                    size_t dst_start = 0 ;
                    size_t num_elems = 0 ;

                    bool_t valid( motor::graphics::streamout_object_cref_t src,
                        motor::graphics::geometry_object_cref_t dst ) const noexcept
                    {
                        if( !src.num_buffers() || !dst.valid_gpu_vertices() ) return false ;
                        if( src_start > src.size() || num_elems > src.size() - src_start ||
                            dst_start > dst.gpu_vertex_capacity() ||
                            num_elems > dst.gpu_vertex_capacity() - dst_start ) return false ;

                        auto const & from = src.get_buffer( 0 ) ;
                        auto const & to = dst.vertex_buffer() ;
                        // Equal strides alone do not guarantee matching semantics or formats.
                        return from.has_same_layout( to ) && src.size() <= size_t( -1 ) / to.get_layout_sib() ;
                    }
                };
                motor_typedef( copy_detail ) ;

            protected:

                // The first attempt resolves the latest completed capture. Retries must
                // address that exact set and serial, even if the read set has changed.
                struct streamout_capture
                {
                    size_t oid = size_t( -1 ) ;
                    size_t slot = size_t( -1 ) ;
                    uint64_t serial = 0 ;
                };
                motor_typedef( streamout_capture ) ;

                virtual motor::graphics::result query_streamout_count(
                    streamout_capture_ref_t, uint64_t & ) noexcept
                {
                    return motor::graphics::result::failed ;
                }

            private:

                friend class frontend ;

                struct count_state
                {
                    streamout_capture_t capture ;
                    uint64_t written = 0 ;
                    std::atomic< result > status { result::in_transit } ;

                    explicit count_state( size_t const oid ) noexcept : capture{ oid } {}
                };

                // Only the context thread touches capture and writes the result. The
                // release store publishes the count exactly once to application threads.
                bool_t poll_count( count_state & state ) noexcept
                {
                    auto const res = this->query_streamout_count( state.capture, state.written ) ;
                    if( res == result::in_transit ) return false ;
                    state.status.store( res, std::memory_order_release ) ;
                    return true ;
                }

                motor::vector< std::weak_ptr< count_state > > _pending_counts ;

                void_t request_streamout_count( std::weak_ptr< count_state > const & request ) noexcept
                {
                    if( auto state = request.lock(); state && !this_t::poll_count( *state ) )
                        _pending_counts.emplace_back( request ) ;
                }

            protected:

                // At most one further attempt per outstanding request and frame.
                void_t poll_streamout_counts( void_t ) noexcept
                {
                    std::erase_if( _pending_counts, [ this ]( auto const & request )
                    {
                        auto state = request.lock() ;
                        return !state || this_t::poll_count( *state ) ;
                    } ) ;
                }

                void_t cancel_streamout_counts( void_t ) noexcept
                {
                    for( auto const & request : _pending_counts )
                        if( auto state = request.lock() ) state->status.store( result::failed ) ;
                    _pending_counts.clear() ;
                }

            public:

                // A copyable ticket for one capture. Dropping every copy abandons
                // the request. No streamout object or GPU resource is owned here.
                class streamout_count
                {
                    friend class frontend ;
                    std::shared_ptr< count_state > _state ;
                };
                motor_typedef( streamout_count ) ;

                enum class pop_type
                {
                    render_state
                };

                enum class unuse_type
                {
                    framebuffer,
                    streamout
                };

            public: // user interface

                virtual motor::graphics::result configure( motor::graphics::msl_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result configure( motor::graphics::geometry_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result configure( motor::graphics::render_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result configure( motor::graphics::shader_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result configure( motor::graphics::image_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result configure( motor::graphics::framebuffer_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result configure( motor::graphics::state_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result configure( motor::graphics::array_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result configure( motor::graphics::streamout_object_mtr_t ) noexcept = 0 ;

                virtual motor::graphics::result release( motor::graphics::msl_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result release( motor::graphics::geometry_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result release( motor::graphics::render_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result release( motor::graphics::shader_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result release( motor::graphics::image_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result release( motor::graphics::framebuffer_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result release( motor::graphics::state_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result release( motor::graphics::array_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result release( motor::graphics::streamout_object_mtr_t ) noexcept = 0 ;

                virtual motor::graphics::result update( motor::graphics::geometry_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result update( motor::graphics::array_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result update( motor::graphics::streamout_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result update( motor::graphics::image_object_mtr_t ) noexcept = 0 ;

                virtual motor::graphics::result copy_streamout( motor::graphics::streamout_object_mtr_t,
                    motor::graphics::geometry_object_mtr_t, copy_detail_cref_t ) noexcept
                {
                    return motor::graphics::result::failed ;
                }

                virtual motor::graphics::result use( motor::graphics::framebuffer_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result use( motor::graphics::streamout_object_mtr_t ) noexcept = 0 ;
                virtual motor::graphics::result unuse( motor::graphics::gen4::backend::unuse_type const ) noexcept = 0 ;
                virtual motor::graphics::result push( motor::graphics::state_object_mtr_t, size_t const, bool_t const ) noexcept = 0 ;
                virtual motor::graphics::result pop( pop_type const ) noexcept = 0 ;

                virtual motor::graphics::result prepare_render( motor::graphics::render_object_mtr_t, motor::graphics::gen4::backend::render_detail_cref_t ) noexcept = 0 ;
                virtual motor::graphics::result prepare_render( motor::graphics::msl_object_mtr_t, motor::graphics::gen4::backend::render_detail_cref_t ) noexcept = 0 ;
                virtual motor::graphics::result render( motor::graphics::render_object_mtr_t, motor::graphics::gen4::backend::render_detail_cref_t ) noexcept = 0 ;
                virtual motor::graphics::result render( motor::graphics::msl_object_mtr_t, motor::graphics::gen4::backend::render_detail_cref_t ) noexcept = 0 ;
                
                // this works in tandem with prepare_render.
                virtual motor::graphics::result render( motor::graphics::gen4::backend::render_detail_cref_t ) noexcept = 0 ;

            public: // engine interface

                virtual void_t render_begin( void_t ) noexcept = 0 ;
                virtual void_t render_end( void_t ) noexcept = 0 ;

                static motor::graphics::render_state_sets_t default_render_states( void_t )
                {
                    return motor::graphics::render_state_sets_t() ;
                }

                virtual void_t commit_frame_snapshot( void_t ) noexcept = 0 ;

            public:
                
                backend( void_t ) noexcept : _bid( motor::graphics::bid_gen.generate() ) {}

                // can override bid. Only use if bid is unique and known
                backend( size_t const bid ) noexcept : _bid( bid ) {}
                backend( this_rref_t rhv ) noexcept
                    : _pending_counts( std::move( rhv._pending_counts ) ), _bid( rhv._bid )
                {
                    rhv._bid = size_t(-1) ;
                }

                virtual ~backend( void_t ) noexcept { this_t::cancel_streamout_counts() ; }

                size_t get_bid( void_t ) const noexcept { return _bid ; }

            private:

                size_t _bid ; 

            };
            motor_typedef( backend ) ;
        }
    }
}