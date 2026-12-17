

#pragma once

#include "../types.hpp"
#include "iscene.h"

#include <motor/application/app.h>
#include <motor/gfx/postprocess/hdr_postprocess_pipeline.h>
#include <motor/gfx/manager/msl_manager.h>
#include <motor/gfx/primitive/primitive_render_3d.h>

#include <motor/audio/util/onset_detector.hpp>
#include <motor/property/property_sheet.hpp>

namespace motor::demo
{

class MOTOR_DEMO_API scene_manager
{
    motor_this_typedefs( scene_manager );

  private: // the scenes

    struct scene_data
    {
        // should the scene render in
        // debug window?
        // bool_t render_in_debug = false ;

        motor::demo::process_state ss = motor::demo::process_state::raw;
        motor::demo::process_state gfx_dbg = motor::demo::process_state::raw;
        motor::demo::process_state gfx_prod = motor::demo::process_state::raw;

        motor::math::time_ms_t start;
        motor::math::time_ms_t end;

        motor::demo::iscene_mtr_t s;

        std::pair< motor::math::time_ms_t, motor::math::time_ms_t > get_time_range(
            void_t ) const noexcept
        {
            return std::make_pair( start, end );
        }
    };
    motor_typedef( scene_data );

    motor::vector< scene_data_t > _scenes;

    // determined during on_update
    motor::demo::scene_id_t _cur_scene_idx = motor::demo::invalid_scene_id;
    motor::demo::scene_id_t _nxt_scene_idx = motor::demo::invalid_scene_id;

    size_t _cur_time = 0;

  private: // io

    motor::io::monitor_mtr_t _mon = nullptr;
    motor::io::database_mtr_t _db = nullptr;

  private: // post processing/gfx

    motor::gfx::hdr_postprocess_pipeline_mtr_t _pp_pipe = nullptr;
    motor::property::property_sheet_t _pp_sheet;
    bool_t _show_temp_rt = false;

  private: // manager

    motor::gfx::msl_manager_mtr_t _mmgr = nullptr;

  public:

    scene_manager( void_t ) noexcept;
    scene_manager( this_cref_t ) = delete;
    scene_manager( this_rref_t ) noexcept;
    ~scene_manager( void_t ) noexcept;

  public:

    struct add_scene_data
    {
        motor::demo::iscene_mtr_t sptr;
    };

    void_t add_scene( add_scene_data && ) noexcept;

  public:

    struct update_data
    {
        motor::io::database_ptr_t db;

        // the time the demo is in currently
        motor::math::time_ms_t demo_time;

        // some running time to keep animations
        // running that needs it
        motor::math::time_ms_t cont_time;

        // continuous dt in seconds
        float_t cont_dt_sec ;

        motor::audio::onset_detector_ptr_t kicks ;
    };
    motor_typedef( update_data );

    // update the scenes state and call
    // scene callbacks appropriately
    motor::math::time_ms_t on_scene_update( update_data_cref_t ) noexcept;

    struct graphics_data
    {
        float_t dt_sec;
    };
    motor_typedef( graphics_data );

    void_t on_graphics( graphics_data_ref_t ) noexcept;

    struct render_data
    {
        size_t wid;
        motor::graphics::gen4::frontend_mtr_t fe;

        motor::demo::window_type wt;

        bool_t first_frame;
        bool_t last_frame;
    };
    motor_typedef( render_data );

    void_t on_render( render_data_ref_t ) noexcept;
    void_t on_frame_done( void_t ) noexcept;

  public:

    // for the scene manager itself
    struct init_data
    {
        motor::math::vec4ui_t fb_dims;
        motor::io::database_mtr_safe_t db;
    };
    motor_typedef( init_data );

    // init only the scene manger.
    void_t on_init( this_t::init_data_ref_t ) noexcept;

  public:

  public:

    struct event_data
    {
        motor::demo::window_type wt;
        motor::application::app::window_id_t wid;

        bool_t window_size_changed = false;
        motor::math::vec2i_t window_pos;
        motor::math::vec2ui_t window_dims;
    };
    motor_typedef( event_data );

    void_t on_event( this_t::event_data_in_t ) noexcept;

    //
    void_t on_tool( void_t ) noexcept;

    //
    void_t on_shutdown( void_t ) noexcept;

  private:

    void_t on_render_debug( render_data_ref_t ) noexcept;
    void_t on_render_production( render_data_ref_t ) noexcept;

    bool_t is_valid_and_init( motor::demo::scene_id_t const, motor::demo::window_type const ) const noexcept;

    bool_t is_in_time_range(
        this_t::scene_data_cref_t, motor::math::time_ms_t const ) const noexcept;

    // called during on_update.
    motor::demo::scene_id_pair_t determine_scene_index( void_t ) noexcept;
    void_t commit_scene_index( motor::demo::scene_id_pair_t const & ) noexcept;

    void_t approach_raw_state_graphics( render_data_ref_t );
    void_t handle_state_render(
        motor::demo::scene_id_t const, render_data_ref_t, bool_t const do_release );

    void_t handle_state_graphics( motor::demo::scene_id_t const, graphics_data_ref_t );

    // returns true if two scenes are transitioning and
    // if so, overlap is set. Otherwise false is returned.
    bool_t is_in_transition( float_t & overlap ) const noexcept
    {
        size_t cur_end = 0;
        size_t nxt_srt = 0;

        if( _cur_scene_idx == size_t( -1 ) ) return false;
        if( _nxt_scene_idx == size_t( -1 ) ) return false;

        cur_end = _scenes[ _cur_scene_idx ].end;
        nxt_srt = _scenes[ _nxt_scene_idx ].start;

        auto nxt = _scenes[ _nxt_scene_idx ];

        if( _cur_time > nxt_srt && _cur_time < cur_end )
        {
            overlap = float_t( _cur_time - nxt_srt ) / float_t( cur_end - nxt_srt );
            return true;
        }
        return false;
    }

  public:

    // determine_scene_index must be used somewhere before in order to have a
    // proper scene index determination.
    motor::demo::scene_id_pair_t get_scene_index( void_t ) noexcept;

    struct for_each_scene_info
    {
        motor::math::time_ms_t start;
        motor::math::time_ms_t end;

        motor::demo::iscene_mtr_t s; // borrow
    };
    motor_typedef( for_each_scene_info );
    using for_each_scene_funk_t =
        std::function< void_t( size_t const idx, for_each_scene_info_in_t ) >;
    void_t for_each_scene( for_each_scene_funk_t funk ) noexcept
    {
        size_t i = 0;
        for( auto & s : _scenes )
        {
            for_each_scene_info info;
            info.end = s.end;
            info.start = s.start;
            info.s = s.s;
            funk( i++, info );
        }
    }

    motor::math::time_ms_t get_whole_duration( void_t ) const noexcept;
};
motor_typedef( scene_manager );

} // namespace motor::demo