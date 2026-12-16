
#pragma once

#include "../api.h"
#include "../scene/scene_manager.h"
#include "../audio_analysis.h"
#include "../types.hpp"

#include <motor/platform/global.h>
#include <motor/gfx/primitive/primitive_render_3d.h>

#include <motor/audio/util/onset_detector.hpp>

#include <motor/tool/imgui/timeline.h>
#include <motor/tool/imgui/player_controller.h>
#include <motor/tool/imgui/onset_meter.hpp>

#include <motor/io/monitor.hpp>
#include <motor/io/database.h>
#include <motor/io/global.h>

#include <motor/std/vector>
#include <motor/log/global.h>
#include <motor/memory/global.h>
#include <motor/concurrent/global.h>

#include <motor/math/utility/time.hpp>

namespace motor::demo
{

//******************************************************************
class MOTOR_DEMO_API the_app : public motor::application::app
{
    motor_this_typedefs( the_app );

  private: // graphics

    // debug renderer
    motor::gfx::primitive_render_3d_t pr;
    motor::graphics::state_object_t _pr_rs;

  private: // audio

    motor::audio::capture_object_t _co;
    motor::demo::audio_analysis _aanl;

    motor::audio::onset_detector _kix_detector;
    motor::audio::onset_detector _mid_detector;

    motor::tool::imgui_onset_meter _low_onset_widget;
    motor::tool::imgui_onset_meter _mid_onset_widget;

#if 0 // PRODUCTION_MODE
        motor::demo::demo_mode const _dm = motor::demo::demo_mode::production ;
#else
    motor::demo::demo_mode const _dm = motor::demo::demo_mode::tool;
#endif

    bool_t is_tool_mode( void_t ) const noexcept
    {
        return _dm == motor::demo::demo_mode::tool;
    }

  private: // file

    motor::io::path_t _base_path ;
    motor::io::monitor_mtr_t _mon = nullptr;
    motor::io::database_mtr_t _db = nullptr;

  private: // scenes

    motor::demo::scene_manager_t _sm;

  private: // tool ui

    motor::tool::player_controller_t pc;
    motor::tool::timeline_t tl = motor::tool::timeline_t( "my timeline" );
    bool_t _space_bar_pressed = false;

    // could be used in production
    bool_t _need_tool_view = false;

  private: // time control

    size_t _max_time_milli = motor::math::time::to_milli( 3, 11, 10 );
    bool_t _proceed_time = false;
    size_t _cur_time = 0;
    size_t _cont_time = 0;

  private: // final render stuff

    bool_t _gbuffer_sel_changed = false;
    size_t _gbuffer_selection = 2;

  private: // window id

    // tool window id
    size_t _twid = size_t( -1 );

    // render/production window id
    size_t _rwid = size_t( -1 );

    // debug window id
    size_t _dwid = size_t( -1 );

  private:

    virtual void_t on_init( void_t ) noexcept;
    virtual void_t on_event( window_id_t const wid,
        motor::application::window_message_listener::state_vector_cref_t sv ) noexcept;
    virtual void_t on_device( device_data_in_t dd ) noexcept;
    virtual void_t on_update( motor::application::app::update_data_in_t ) noexcept;
    virtual void_t on_audio( motor::audio::frontend_ptr_t fptr, audio_data_in_t ad ) noexcept;
    virtual void_t on_graphics( motor::application::app::graphics_data_in_t gd ) noexcept;
    virtual void_t on_render( this_t::window_id_t const wid,
        motor::graphics::gen4::frontend_ptr_t fe,
        motor::application::app::render_data_in_t rd ) noexcept;

    virtual void_t on_first_frame( this_t::window_id_t const wid,
        motor::graphics::gen4::frontend_ptr_t fe,
        motor::application::app::render_data_in_t rd ) noexcept;

    virtual void_t on_last_frame( this_t::window_id_t const wid,
        motor::graphics::gen4::frontend_ptr_t fe,
        motor::application::app::render_data_in_t rd ) noexcept;

    virtual bool_t on_tool(
        this_t::window_id_t const wid, motor::application::app::tool_data_ref_t td ) noexcept;
    virtual void_t on_shutdown( void_t ) noexcept;
    virtual void_t on_frame_done( void_t ) noexcept;


    virtual void_t old_style_render( this_t::window_id_t const wid,
        motor::graphics::gen4::frontend_ptr_t fe,
        motor::application::app::render_data_in_t rd, bool_t const ff, bool_t const lf ) noexcept;

  public:

    the_app( void_t ) noexcept {}
    the_app( motor::io::path_cref_t base_path, motor::demo::scene_manager_rref_t ) noexcept;
    the_app( this_rref_t ) noexcept;
    virtual ~the_app( void_t ) noexcept;
};
motor_typedef( the_app );

} // namespace motor::demo