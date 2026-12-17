#pragma once

#include "iscene.h"

#include <motor/scene/node/logic_group.h>
#include <motor/scene/component/name_component.hpp>
#include <motor/scene/component/graphics/render_settings_component.hpp>
#include <motor/scene/component/trafo3d_component.h>
#include <motor/scene/visitor/camera_collector_visitor.hpp>

#include <motor/graphics/state/render_states.h>

#include <motor/tool/imgui/node_kit/imgui_node_visitor.h>

#include <motor/format/global.h>
#include <motor/log/global.h>
#include <motor/memory/global.h>
#include <motor/concurrent/global.h>

namespace motor::demo
{

// deferes the on_* calls in order to
// test how other scenes react.
class stalled_scene : public iscene
{
    motor_this_typedefs( stalled_scene );

  public:

    stalled_scene( motor::string_cref_t name ) noexcept : iscene( name, 5000 ) {}
    stalled_scene( stalled_scene const & ) = delete;
    stalled_scene( stalled_scene && rhv ) noexcept : iscene( std::move( rhv ) ) {}
    virtual ~stalled_scene( void_t ) noexcept
    {
        this_t::release_all_objects();
    }

  public:

    //************************************************************************************
    virtual void_t on_init( motor::demo::iscene::on_init_data_in_t ) noexcept
    {
        std::this_thread::sleep_for( std::chrono::milliseconds( 8000 ) );
    }

    //************************************************************************************
    virtual void_t on_release( motor::demo::iscene::on_release_data_in_t ) noexcept
    {
        this_t::release_all_objects();
    }

    //************************************************************************************
    virtual void_t on_update( motor::demo::iscene::update_data_cref_t ) noexcept {}

    //************************************************************************************
    virtual void_t on_resize(
        motor::demo::window_type const, uint_t const width, uint_t const height ) noexcept
    {
    }

    //************************************************************************************
    virtual void_t on_graphics( motor::demo::iscene::on_graphics_data_in_t ) noexcept {}

    //************************************************************************************
    virtual void_t on_frame_done( motor::demo::iscene::on_frame_done_data_in_t ) noexcept {}

    //************************************************************************************
    virtual void_t on_render_init( motor::demo::iscene::on_render_data_in_t,
        motor::graphics::gen4::frontend::fence_funk_t funk ) noexcept
    {
        auto the_task = motor::shared(
            motor::concurrent::task_t( [ = ]( motor::concurrent::task_t::task_funk_param const & )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 2000 ) );
            funk( motor::graphics::gen4::frontend::fence_phase::invalid );
        } ) );

        motor::concurrent::global::schedule(
            motor::move( the_task ), motor::concurrent::schedule_type::loose );

        // the fence func is supposed to be sent to the
        // rendering backend where it is called.
        // fe->fence( funk );
    }

    //************************************************************************************
    virtual void_t on_render_deinit( motor::demo::iscene::on_render_data_in_t,
        motor::graphics::gen4::frontend::fence_funk_t funk ) noexcept
    {
        auto the_task = motor::shared(
            motor::concurrent::task_t( [ = ]( motor::concurrent::task_t::task_funk_param const & )
        {
            std::this_thread::sleep_for( std::chrono::milliseconds( 2000 ) );
            funk( motor::graphics::gen4::frontend::fence_phase::invalid );
        } ) );

        motor::concurrent::global::schedule(
            motor::move( the_task ), motor::concurrent::schedule_type::loose );

        // the fence func is supposed to be sent to the
        // rendering backend where it is called.
        // fe->fence( funk );
    }

    //************************************************************************************
    virtual void_t on_render_debug( motor::demo::iscene::on_render_data_in_t ) noexcept {}

    //************************************************************************************
    virtual void_t on_render_final_depth_pass( motor::demo::iscene::on_render_data_in_t ) noexcept
    {
    }

    //************************************************************************************
    virtual void_t on_render_final_offscreen( motor::demo::iscene::on_render_data_in_t ) noexcept {}

    virtual void_t on_render_final( motor::demo::iscene::on_render_data_in_t ) noexcept {}

    virtual void_t on_tool( motor::demo::iscene::on_tool_data_in_t ) noexcept
    {
        ImGui::Text( "stalled scene" );
    }

  private:

    void_t release_all_objects( void_t ) noexcept {}
};
} // namespace motor::demo