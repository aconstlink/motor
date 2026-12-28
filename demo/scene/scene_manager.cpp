
#include "scene_manager.h"

#include <motor/tool/util.hpp>
#include <motor/tool/imgui/imgui.h>

#include <motor/concurrent/task/task.hpp>
#include <motor/concurrent/global.h>

#include <motor/tool/imgui/imgui_property.h>

using namespace motor::demo;

//******************************************************************************************************
scene_manager::scene_manager( void_t ) noexcept {}

//******************************************************************************************************
scene_manager::scene_manager( this_rref_t rhv ) noexcept
    : _scenes( std::move( rhv._scenes ) ), _mmgr( motor::move( rhv._mmgr ) )
{
}

//******************************************************************************************************
scene_manager::~scene_manager( void_t ) noexcept
{
    for( auto & s : _scenes )
    {
        motor::release( motor::move( s.s ) );
    }

    motor::release( motor::move( _db ) );
}

//******************************************************************************************************
void_t scene_manager::add_scene( add_scene_data && d ) noexcept
{
    this_t::scene_data sd;

    motor::math::time_ms_t start = 0;

    if( _scenes.size() > 0 )
    {
        start = std::min( _scenes.back().end, _scenes.back().end - 2000 );
    }

    // @todo check overlap
    sd.start = start;
    sd.end = start + d.sptr->get_timing_info().duration;
    sd.ss = motor::demo::process_state::raw;
    sd.s = motor::move( d.sptr );

    _scenes.emplace_back( std::move( sd ) );
}

//******************************************************************************************************
motor::math::time_ms_t scene_manager::get_whole_duration( void_t ) const noexcept
{
    return _scenes.size() > 0 ? _scenes.back().end : 0;
}

//******************************************************************************************************
void_t scene_manager::on_init( this_t::init_data & idata ) noexcept
{
    _db = motor::move( idata.db );
    _mmgr = motor::shared( motor::gfx::msl_manager_t( motor::share( _db ) ) );

    {
        _mmgr->add( "light_pass", motor::io::location_t( "shaders.light_pass.msl" ) );
        _mmgr->add( "shadow_light_pass", motor::io::location_t( "shaders.shadow_light_pass.msl" ) );
        _mmgr->add( "shadow_depth_pass", motor::io::location_t( "shaders.shadow_depth_pass.msl" ) );
#if 0
            _mmgr->add(
                "scene0.shadow_accum_pass", motor::io::location_t( "shaders.shadow_accum_pass.msl" ) );
#endif
        _mmgr->add( "depth_pass", motor::io::location_t( "shaders.depth_pass.msl" ) );
        _mmgr->add( "normal_vis_pass", motor::io::location_t( "shaders.normal_vis_pass.msl" ) );
    }
// remember for later!
#if 0
    // post shader
    {
        motor::graphics::msl_object_t mslo( "color_to_screen" );

        _db->load( motor::io::location_t( "shaders.post_process.color_to_screen.msl" ) )
            .wait_for_operation(
                [ & ]( char_cptr_t data, size_t const sib, motor::io::result const loading_res )
        {
            if( loading_res != motor::io::result::ok )
            {
                assert( false );
            }

            mslo.add( motor::graphics::msl_api_type::msl_4_0, motor::string_t( data, sib ) );
        } );

        mslo.link_geometry( "post_quad" );

        // variable sets
        {
            motor::graphics::variable_set_t vars;
            {
                auto * var = vars.data_variable< motor::math::vec4f_t >( "u_color" );
                var->set( motor::math::vec4f_t( 1.0f, 0.0f, 0.0f, 1.0f ) );
            }

            {
                auto * var = vars.texture_variable( "tx_map" );
                var->set( "the_scene_0.2" );
            }

            mslo.add_variable_set( motor::shared( std::move( vars ), "a variable set" ) );
        }

        _post_msl = motor::shared( std::move( mslo ), "post msl" );
    }
#endif

    {
        _pp_pipe = motor::shared( motor::gfx::hdr_postprocess_pipeline_t() );
        _pp_pipe->init();
    }
}

//******************************************************************************************************
void_t scene_manager::on_event( this_t::event_data_in_t ed ) noexcept
{
    if( ed.window_size_changed )
    {
        for( auto & s : _scenes )
        {
            if( s.ss == motor::demo::process_state::init )
            {
                s.s->on_resize( ed.wt, ed.window_dims.x(), ed.window_dims.y() );
            }
        }

        if( ed.wt == motor::demo::window_type::production )
        {
            _pp_pipe->on_resize_window( ed.window_dims.x(), ed.window_dims.y() );
        }
    }
}

//******************************************************************************************************
void_t scene_manager::on_shutdown( void_t ) noexcept
{
    // release all scenes.

    for( auto & sd : _scenes )
    {
        motor::release( motor::move( sd.s ) );
    }

    _pp_pipe->release();
    motor::release( motor::move( _pp_pipe ) );

    motor::release( motor::move( _mmgr ) );
}

//******************************************************************************************************
void_t scene_manager::on_tool( void_t ) noexcept
{
    auto [ cur, nxt ] = this_t::get_scene_index();

    auto color_chooser_funk = [ & ]( motor::demo::process_state const ps )
    {
        ImVec4 color( 0.0f, 0.0f, 0.0f, 1.0 );
        if( ps == motor::demo::process_state::in_transit )
        {
            color = ImVec4( 1.0f, 1.0f, 0.0f, 1.0f );
        }
        else if( ps == motor::demo::process_state::init )
        {
            color = ImColor( 0, 255, 0, 255 );
        }
        else if( ps == motor::demo::process_state::raw )
        {
            color = ImColor( 255, 0, 0, 255 );
        }

        return color;
    };

    if( ImGui::Begin( "Scene Manager" ) )
    {
        for( size_t i = 0; i < _scenes.size(); ++i )
        {
            auto & s = _scenes[ i ];

            char buffer[ 4096 ];
            std::snprintf( buffer, 4096, "%s%s", i == cur ? "*" : " ", s.s->name().c_str() );

            ImGui::Text( buffer );
            ImGui::SameLine();

            {
                auto color = color_chooser_funk( s.ss );
                std::memset( buffer, 0, sizeof( buffer ) );
                std::snprintf( buffer, 4096, "##process_state_%s", s.s->name().c_str() );
                ImGui::SameLine();
                ImGui::ColorButton( buffer, color );
            }

            {
                auto color = color_chooser_funk( s.gfx_dbg );
                std::memset( buffer, 0, sizeof( buffer ) );
                std::snprintf(
                    buffer, 4096, "##process_state_debug_graphics%s", s.s->name().c_str() );
                ImGui::SameLine();
                ImGui::ColorButton( buffer, color );
            }

            {
                auto color = color_chooser_funk( s.gfx_prod );
                std::memset( buffer, 0, sizeof( buffer ) );
                std::snprintf(
                    buffer, 4096, "##process_state_prod_graphics%s", s.s->name().c_str() );
                ImGui::SameLine();
                ImGui::ColorButton( buffer, color );
            }

            // time
            {
                // start
                {
                    ImGui::SameLine();
                    motor::tool::make_time_string( buffer, sizeof( buffer ), s.start );
                    ImGui::Text( buffer );
                }
                {
                    ImGui::SameLine();
                    std::memset( buffer, 0, sizeof( buffer ) );
                    std::snprintf( buffer, 4096, "|" );
                    ImGui::Text( buffer );
                }
                // end
                {
                    ImGui::SameLine();
                    motor::tool::make_time_string( buffer, sizeof( buffer ), s.end );
                    ImGui::Text( buffer );
                }
            }
        }
    }
    ImGui::End();

    if( ImGui::Begin( "Post Process" ) )
    {
        auto sheets = _pp_pipe->property_sheets();
        bool_t has_changed =
            motor::tool::imgui_property::handle( "pipeline", *sheets.at( "pipeline" ) );
        sheets.erase( "pipeline" );

        for( auto const & ps : sheets )
        {
            has_changed |= motor::tool::imgui_property::handle( ps.first, *ps.second );
        }
        if( has_changed ) _pp_pipe->update_properies();

        {
            if( ImGui::Checkbox( "Show temp render target ##scene_manager", &_show_temp_rt ) )
            {
                //_pp_pipe->set_map_to_screen_texture_temp( "scene.00.shadow_framebuffer.depth" );
                _pp_pipe->set_map_to_screen_texture_temp(
                    //"gfx.postprocess.hdr.framebuffer.0.depth"
                    //"scene.00.shadow_accum_framebuffer.0"
                    "scene.00.shadow_depth_framebuffer.depth" );
            }
        }
    }
    ImGui::End();

    {
        for( auto & sd : _scenes )
        {
            if( sd.ss != motor::demo::process_state::init ) continue;

            char buffer[ 4096 ];
            std::snprintf( buffer, 4096, "%s", sd.s->name().c_str() );

            if( ImGui::Begin( buffer ) )
            {
                motor::demo::iscene::on_tool_data d;
                sd.s->on_tool( d );
            }
            ImGui::End();
        }
    }
}

//******************************************************************************************************
motor::math::time_ms_t scene_manager::on_scene_update( update_data_cref_t ud ) noexcept
{
    _mmgr->on_update();

    _cur_time = ud.demo_time;

    auto [ cur, nxt ] = this_t::determine_scene_index();

    // for each scene, approch raw state. every other scene
    // except cur and next scenes must be raw state i.e.
    // not initialized.
    {
        for( size_t i = 0; i < _scenes.size(); ++i )
        {
            if( i == cur || i == nxt ) continue;

            auto & scene = _scenes[ i ];

            // scene -> approach raw state...
            switch( scene.ss )
            {
            case motor::demo::process_state::raw:
            case motor::demo::process_state::in_transit:
                // do nothing
                break;

            case motor::demo::process_state::init: // have to release
            {
                bool_t const can_release = scene.gfx_dbg == motor::demo::process_state::raw &&
                                           scene.gfx_prod == motor::demo::process_state::raw;

                if( can_release )
                {
                    scene.ss = motor::demo::process_state::in_transit;

                    auto the_task = motor::shared( motor::concurrent::task_t(
                        [ = ]( motor::concurrent::task_t::task_funk_param const & )
                    {
                        motor::demo::iscene::on_release_data_t d{ _mmgr };
                        this->_scenes[ i ].s->on_release( d );
                        this->_scenes[ i ].ss = motor::demo::process_state::raw;
                    } ) );
                    motor::concurrent::global::schedule(
                        motor::move( the_task ), motor::concurrent::schedule_type::loose );
                }
            }
            break;
            }
        }
    }

    {
        auto scene_handle_funk = [ = ]( motor::demo::scene_id_t const id )
        {
            if( motor::demo::is_invalid( id ) ) return;

            auto & scene = _scenes[ id ];
            switch( scene.ss )
            {
            case motor::demo::process_state::raw: //
            {
                scene.ss = motor::demo::process_state::in_transit;

                auto the_task = motor::shared( motor::concurrent::task_t(
                    [ = ]( motor::concurrent::task_t::task_funk_param const & )
                {
                    this->_scenes[ id ].s->on_init( { ud.db, _mmgr } );
                    this->_scenes[ id ].ss = motor::demo::process_state::init;
                } ) );
                motor::concurrent::global::schedule(
                    motor::move( the_task ), motor::concurrent::schedule_type::loose );
            }
            break;

            case motor::demo::process_state::init:
            case motor::demo::process_state::in_transit:
                break;
            }
        };

        // state handle current scene
        scene_handle_funk( cur );

        // state handle next scene
        scene_handle_funk( nxt );
    }

    // lock in the scene ids for subsequence logic
    this_t::commit_scene_index( std::make_pair( cur, nxt ) );

    if( motor::demo::is_valid( cur ) )
    {
        auto & cur_scene = _scenes[ cur ];

        motor::demo::iscene::update_data_t sud;
        sud.absolute = _cur_time;
        sud.relative = _cur_time - cur_scene.start;
        sud.relative_seconds = float_t( sud.relative ) / 1000.0f;
        sud.cont_dt_sec = ud.cont_dt_sec;
        sud.mmgr = _mmgr;
        sud.kicks = ud.kicks;
        if( cur_scene.ss == motor::demo::process_state::init ) cur_scene.s->on_update( sud );
    }

    // update next scene if overlapping
    // also, if next scene is not loaded yet, enable cycling through
    // a specific time range in the current scene
    // => enables loading screen naturally.
    // make the fist scenen a very simple loading scene and
    // load a next more complex scene, so the loading scene
    // will cycle back into the loading scene for a few seconds.
    {
        float_t overlap = 0.0f;
        if( this_t::is_in_transition( overlap ) )
        {
            auto & cur_scene = _scenes[ cur ];
            auto & nxt_scene = _scenes[ nxt ];

            motor::demo::iscene::update_data_t sud;
            sud.absolute = _cur_time;
            sud.relative = _cur_time - nxt_scene.start;
            sud.relative_seconds = float_t( sud.relative ) / 1000.0f;
            sud.cont_dt_sec = ud.cont_dt_sec;
            sud.mmgr = _mmgr;
            if( nxt_scene.ss == motor::demo::process_state::init )
            {
                nxt_scene.s->on_update( sud );
            }

            // if next scene is not loaded yet, fix current time stamp
            // but dont set it back the beyond the current scenes' time range start,
            // because otherwise the next scene will be deloaded again.
            else if( nxt_scene.ss == motor::demo::process_state::in_transit )
            {
                if( _cur_time >= nxt_scene.start )
                {
                    motor::math::time_ms_t const set_back = std::min(
                        nxt_scene.s->get_timing_info().set_back, ( _cur_time - cur_scene.start ) );
                    _cur_time = _cur_time - set_back;
                }
            }
        }
    }

    return _cur_time;
}

//******************************************************************************************************
void_t scene_manager::on_frame_done( void_t ) noexcept
{
    scene_id_t const cur = _cur_scene_idx;
    scene_id_t const nxt = _nxt_scene_idx;

    if( this_t::is_valid_and_init( cur, motor::demo::window_type::debug ) )
    {
        motor::demo::iscene::on_frame_done_data_t d;
        _scenes[ cur ].s->on_frame_done( d );
    }
    else if( this_t::is_valid_and_init( cur, motor::demo::window_type::production ) )
    {
        motor::demo::iscene::on_frame_done_data_t d;
        _scenes[ cur ].s->on_frame_done( d );
    }

    if( this_t::is_valid_and_init( nxt, motor::demo::window_type::debug ) )
    {
        motor::demo::iscene::on_frame_done_data_t d;
        _scenes[ nxt ].s->on_frame_done( d );
    }
    else if( this_t::is_valid_and_init( nxt, motor::demo::window_type::production ) )
    {
        motor::demo::iscene::on_frame_done_data_t d;
        _scenes[ nxt ].s->on_frame_done( d );
    }

    _mmgr->on_frame_done();
}

//******************************************************************************************************
void_t scene_manager::on_graphics( graphics_data_ref_t gd ) noexcept
{
    scene_id_t const cur = _cur_scene_idx;
    scene_id_t const nxt = _nxt_scene_idx;

    this_t::handle_state_graphics( cur, gd );
    this_t::handle_state_graphics( nxt, gd );
}

//******************************************************************************************************
void_t scene_manager::on_render( render_data_ref_t rd ) noexcept
{
    if( rd.wt == motor::demo::window_type::invalid ) return;
    if( rd.wt == motor::demo::window_type::tool ) return;

    if( rd.first_frame )
    {
        _mmgr->on_render_init( rd.fe );
    }

    if( rd.first_frame && rd.wt == motor::demo::window_type::debug )
    {
    }

    scene_id_t const cur = _cur_scene_idx;
    scene_id_t const nxt = _nxt_scene_idx;

    motor::demo::iscene::on_render_data_t d;
    d.wid = rd.wid;
    d.wt = rd.wt;
    d.fe = rd.fe;

    // for each scene, approch raw state. every other scene
    // except cur and next scenes must be raw state i.e.
    // not initialized.
    this_t::approach_raw_state_graphics( rd );
    this_t::handle_state_render( cur, rd, rd.last_frame );
    this_t::handle_state_render( nxt, rd, rd.last_frame );

    if( rd.wt == motor::demo::window_type::debug )
    {
        this_t::on_render_debug( rd );
    }
    else if( rd.wt == motor::demo::window_type::production )
    {
        this_t::on_render_production( rd );
    }

    _mmgr->on_render( rd.fe );
}

//******************************************************************************************************
void_t scene_manager::on_render_debug( render_data_ref_t rd ) noexcept
{
    scene_id_t const cur = _cur_scene_idx;
    scene_id_t const nxt = _nxt_scene_idx;

    motor::demo::iscene::on_render_data_t d;
    d.wid = rd.wid;
    d.wt = rd.wt;
    d.fe = rd.fe;

    if( this_t::is_valid_and_init( cur, motor::demo::window_type::debug ) )
    {
        _scenes[ cur ].s->on_render_debug( d );
    }

    // eventually render next scene if overlap
    {
        float_t overlap = 0.0f;
        if( this_t::is_in_transition( overlap ) )
        {
            auto & snxt = _scenes[ nxt ];

            if( snxt.gfx_dbg == motor::demo::process_state::init )
            {
                snxt.s->on_render_debug( d );
            }
        }
    }
}

//******************************************************************************************************
void_t scene_manager::on_render_production( render_data_ref_t rd ) noexcept
{
    // init render window rendering objects
    if( rd.first_frame )
    {
        _pp_pipe->init_render( rd.fe );
    }

    scene_id_t const cur = _cur_scene_idx;
    scene_id_t const nxt = _nxt_scene_idx;

    motor::demo::iscene::on_render_data_t d;
    d.wid = rd.wid;
    d.wt = rd.wt;
    d.fe = rd.fe;

    // Postprocessing samples HDR buffer 0, even while a second scene renders to buffer 1.
    bool_t const ready = this_t::is_valid_and_init( cur, motor::demo::window_type::production );
    auto const * const camera = ready ? _scenes[ cur ].s->borrow_final_camera() : nullptr;
    _pp_pipe->set_projection( camera ? &camera->get_proj_matrix() : nullptr );

    if( ready )
    {
        _scenes[ cur ].s->on_render_final_offscreen( d );

        // activate fb 0
        rd.fe->use( _pp_pipe->borrow_hdr_fb( 0 ) );

        // z-prepass
        {
            rd.fe->push( _pp_pipe->borrow_zpre_states() );
            _scenes[ cur ].s->on_render_final_depth_pass( d );
            rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
        }

        // render color
        {
            rd.fe->push( _pp_pipe->borrow_hdr_states() );
            _scenes[ cur ].s->on_render_final( d );
            rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
        }

        rd.fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
    }

    // eventually render next scene if overlap
    float_t overlap = 0.0f;
    if( this_t::is_in_transition( overlap ) )
    {
        auto & snxt = _scenes[ nxt ];

        if( snxt.gfx_prod == motor::demo::process_state::init )
        {
            snxt.s->on_render_final_offscreen( d );

            // activate fb1
            rd.fe->use( _pp_pipe->borrow_hdr_fb( 1 ) );

#if 1
            // z-prepass
            {
                rd.fe->push( _pp_pipe->borrow_zpre_states() );
                snxt.s->on_render_final_depth_pass( d );
                rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
            }

            // render color
            {
                rd.fe->push( _pp_pipe->borrow_hdr_states() );
                snxt.s->on_render_final( d );
                rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
            }
#else
            rd.fe->push( _pp_pipe->borrow_hdr_states() );
            snxt.s->on_render_final( d );
            rd.fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
#endif
            rd.fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
        }
    }

    // render transition fb0 x fb1
    // or render fb0

    if( rd.last_frame )
    {
        _pp_pipe->release_render( rd.fe );
        return;
    }

    // post process
    {
        _pp_pipe->render( rd.fe, _show_temp_rt );
    }
}

//******************************************************************************************************
bool_t scene_manager::is_valid_and_init(
    motor::demo::scene_id_t const id, motor::demo::window_type const wt ) const noexcept
{
    if( wt == motor::demo::window_type::debug )
    {
        if( motor::demo::is_valid( id ) && _scenes[ id ].gfx_dbg == motor::demo::process_state::init )
            return true;
    }
    else if( wt == motor::demo::window_type::production )
    {
        if( motor::demo::is_valid( id ) && _scenes[ id ].gfx_prod == motor::demo::process_state::init )
            return true;
    }
    return false;
}

//******************************************************************************************************
void_t scene_manager::approach_raw_state_graphics( render_data_ref_t rd )
{
    scene_id_t const cur = _cur_scene_idx;
    scene_id_t const nxt = _nxt_scene_idx;

    for( size_t i = 0; i < _scenes.size(); ++i )
    {
        if( i == cur || i == nxt ) continue;

        auto & scene = _scenes[ i ];

        auto & ps = rd.wt == motor::demo::window_type::debug ? scene.gfx_dbg : scene.gfx_prod;

        switch( ps )
        {
        case motor::demo::process_state::raw:
        case motor::demo::process_state::in_transit:
            // do nothing
            break;

        case motor::demo::process_state::init: // have to release
        {
            ps = motor::demo::process_state::in_transit;

            motor::demo::iscene::on_render_data_t d;
            d.wid = rd.wid;
            d.wt = rd.wt;
            d.fe = rd.fe;

            scene.s->on_render_deinit( d,
                [ = ]( motor::graphics::gen4::frontend::fence_phase const )
            {
                if( rd.wt == motor::demo::window_type::debug )
                    this->_scenes[ i ].gfx_dbg = motor::demo::process_state::raw;
                else
                    this->_scenes[ i ].gfx_prod = motor::demo::process_state::raw;
            } );
        }

        break;
        }
    }
}

//******************************************************************************************************
void_t scene_manager::handle_state_graphics( motor::demo::scene_id_t const id, graphics_data_ref_t gd )
{
    if( motor::demo::is_invalid( id ) ) return;

    auto & scene = _scenes[ id ];

    // we can only process graphics state if the scene is initialized
    if( scene.ss != motor::demo::process_state::init ) return;

    motor::demo::iscene::on_graphics_data ogd = { _cur_time, gd.dt_sec };

    scene.s->on_graphics( ogd );
}

//******************************************************************************************************
void_t scene_manager::handle_state_render(
    motor::demo::scene_id_t const id, render_data_ref_t rd, bool_t const do_release )
{
    if( motor::demo::is_invalid( id ) ) return;

    auto & scene = _scenes[ id ];

    // we can only process graphics state if the scene is initialized
    if( scene.ss != motor::demo::process_state::init ) return;

    motor::demo::iscene::on_render_data_t ord;
    ord.wid = rd.wid;
    ord.wt = rd.wt;
    ord.fe = rd.fe;

    auto & ps = rd.wt == motor::demo::window_type::debug ? scene.gfx_dbg : scene.gfx_prod;

    switch( ps )
    {
    case motor::demo::process_state::raw: //
    {
        if( !do_release )
        {
            ps = motor::demo::process_state::in_transit;
            scene.s->on_render_init( ord,
                [ = ]( motor::graphics::gen4::frontend::fence_phase const )
            {
                if( rd.wt == motor::demo::window_type::debug )
                    this->_scenes[ id ].gfx_dbg = motor::demo::process_state::init;
                else
                    this->_scenes[ id ].gfx_prod = motor::demo::process_state::init;
            } );
        }
    }
    break;

    case motor::demo::process_state::init: //
    {
        if( do_release )
        {
            ps = motor::demo::process_state::in_transit;
            scene.s->on_render_deinit( ord,
                [ = ]( motor::graphics::gen4::frontend::fence_phase const )
            {
                if( rd.wt == motor::demo::window_type::debug )
                    this->_scenes[ id ].gfx_dbg = motor::demo::process_state::raw;
                else
                    this->_scenes[ id ].gfx_prod = motor::demo::process_state::raw;
            } );
        }
    }

    break;
    case motor::demo::process_state::in_transit:
        break;
    }
}

//
// PRIVATE
//

//******************************************************************************************************
bool_t scene_manager::is_in_time_range(
    this_t::scene_data_cref_t sd, motor::math::time_ms_t const milli ) const noexcept
{
    auto const range = sd.get_time_range();
    return milli >= range.first && milli <= range.second;
}

//******************************************************************************************************
motor::demo::scene_id_pair_t scene_manager::determine_scene_index( void_t ) noexcept
{
    size_t cur_scene = size_t( -1 );
    size_t nxt_scene = size_t( -1 );

    // #0 : determine scene idx
    {
        while( ++cur_scene < _scenes.size() )
        {
            if( this_t::is_in_time_range( _scenes[ cur_scene ], _cur_time ) ) break;
        }

        if( cur_scene == _scenes.size() )
        {
            return std::make_pair( motor::demo::invalid_scene_id, motor::demo::invalid_scene_id );
        }

        if( ( cur_scene + 1 ) < _scenes.size() &&
            this_t::is_in_time_range( _scenes[ cur_scene ], _cur_time ) )
        {
            nxt_scene = cur_scene + 1;
        }
    }

    return std::make_pair( cur_scene, nxt_scene );
}

//******************************************************************************************************
motor::demo::scene_id_pair_t scene_manager::get_scene_index( void_t ) noexcept
{
    return std::make_pair( _cur_scene_idx, _nxt_scene_idx );
}

//******************************************************************************************************
void_t scene_manager::commit_scene_index( motor::demo::scene_id_pair_t const & ids ) noexcept
{
    _cur_scene_idx = ids.first;
    _nxt_scene_idx = ids.second;
}
