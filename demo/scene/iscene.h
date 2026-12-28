
#pragma once

#include "../api.h"

#include "../types.hpp"

#include <motor/gfx/primitive/primitive_render_3d.h>
#include <motor/gfx/camera/generic_camera.h>
#include <motor/gfx/manager/msl_manager.h>

#include <motor/audio/util/onset_detector.hpp>
#include <motor/graphics/frontend/gen4/frontend.hpp>
#include <motor/io/database.h>
#include <motor/concurrent/task/task.hpp>

namespace motor::demo
{
using namespace motor::core::types;

//**********************************************************
// Base scene
class MOTOR_DEMO_API iscene
{
    motor_this_typedefs( iscene );

  public:

    typedef struct
    {
        motor::math::time_ms_t duration;
        motor::math::time_ms_t set_back;
    } timing_info_t;

    struct on_graphics_data
    {
        size_t const cur_time;
        float_t const dt;
    };
    motor_typedef( on_graphics_data );

    struct on_init_data
    {
        motor::io::database_ptr_t db;
        motor::gfx::msl_manager_mtr_t mmgr ;
    };
    motor_typedef( on_init_data );

    struct on_release_data
    {
        motor::gfx::msl_manager_mtr_t mmgr ;
    };
    motor_typedef( on_release_data );

    struct on_frame_done_data
    {
    };
    motor_typedef( on_frame_done_data );

    struct on_render_data
    {
        size_t wid;
        motor::demo::window_type wt;
        motor::graphics::gen4::frontend_ptr_t fe;
    };
    motor_typedef( on_render_data );

    struct on_tool_data
    {
    };
    motor_typedef( on_tool_data );

    struct update_data
    {
        motor::math::time_ms_t absolute;
        motor::math::time_ms_t relative;

        float_t relative_seconds;
        float_t cont_dt_sec ;

        motor::gfx::msl_manager_mtr_t mmgr ;
        motor::audio::onset_detector_ptr_t kicks ;
    };
    motor_typedef( update_data );

  private:

    motor::string_t _name;
    timing_info_t _ti;

  public:

    iscene( motor::string_in_t name, motor::math::time_ms_t const dur ) noexcept
        : _name( name ), _ti( { dur, 2000 } )
    {
    }

    iscene( motor::string_in_t name, this_t::timing_info_t const & ti ) noexcept
        : _name( name ), _ti( ti )
    {
    }

    iscene( this_cref_t ) = delete;
    iscene( this_rref_t rhv ) noexcept : _name( std::move( rhv._name ) ), _ti( rhv._ti ) {}

    virtual ~iscene( void_t ) noexcept {}

  public: //

    motor::string_cref_t name( void_t ) const noexcept
    {
        return _name;
    }

  public: // interface

    virtual timing_info_t get_timing_info( void_t ) const noexcept
    {
        return _ti;
    }

    virtual void_t on_init( motor::demo::iscene::on_init_data_in_t d ) noexcept = 0;
    virtual void_t on_release( motor::demo::iscene::on_release_data_in_t ) noexcept = 0;

    virtual void_t on_resize(
        motor::demo::window_type const, uint_t const width, uint_t const height ) noexcept = 0;

    virtual void_t on_graphics( motor::demo::iscene::on_graphics_data_in_t ) noexcept = 0;
    virtual void_t on_frame_done( motor::demo::iscene::on_frame_done_data_in_t ) noexcept = 0;

    virtual void_t on_render_init( motor::demo::iscene::on_render_data_in_t,
        motor::graphics::gen4::frontend::fence_funk_t ) noexcept = 0;
    virtual void_t on_render_deinit( motor::demo::iscene::on_render_data_in_t,
        motor::graphics::gen4::frontend::fence_funk_t fence ) noexcept = 0;

    virtual void_t on_render_debug( motor::demo::iscene::on_render_data_in_t ) noexcept = 0;

    virtual void_t on_render_final_offscreen( motor::demo::iscene::on_render_data_in_t ) noexcept = 0;

    // The projection for depth-based effects must match this scene's final depth pass.
    virtual motor::gfx::generic_camera_cptr_t borrow_final_camera( void_t ) const noexcept
    {
        return nullptr;
    }

    virtual void_t on_render_final_depth_pass( motor::demo::iscene::on_render_data_in_t ) noexcept = 0;
    virtual void_t on_render_final( motor::demo::iscene::on_render_data_in_t ) noexcept = 0;

    virtual void_t on_tool( motor::demo::iscene::on_tool_data_in_t ) noexcept = 0;

  public: // update interface

    

    virtual void_t on_update( motor::demo::iscene::update_data_cref_t ) noexcept = 0;
};
motor_typedef( iscene );
} // namespace motor::demo