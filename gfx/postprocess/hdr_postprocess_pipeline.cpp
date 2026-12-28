// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "hdr_postprocess_pipeline.h"
#include <motor/wire/release.hpp>

using namespace motor::gfx;

//***************************************************
hdr_postprocess_pipeline::hdr_postprocess_pipeline( uint_t const w, uint_t const h ) noexcept
    : _post_fb_dims( w, h )
{

    for( size_t i = 0; i < _post_fbs.size(); ++i ) _post_fbs[ i ] = nullptr;
}

//***************************************************
hdr_postprocess_pipeline::hdr_postprocess_pipeline( this_rref_t rhv ) noexcept
    : _hdr_so( motor::move( rhv._hdr_so ) ), _zpre_so( motor::move( rhv._zpre_so ) ),
      _post_so( motor::move( rhv._post_so ) ), _post_quad( motor::move( rhv._post_quad ) ),
      _post_fbs( std::move( rhv._post_fbs ) ), _post_fb_dims( std::move( rhv._post_fb_dims ) ),
      _size_changed( rhv._size_changed ), _mts_so( motor::move( rhv._mts_so ) ),
      _msl( motor::move( rhv._msl ) ), _wdims( rhv._wdims ), _wsize_changed( rhv._wsize_changed ),
      _scene_color( motor::move( rhv._scene_color ) ), _ssao( motor::move( rhv._ssao ) ),
      _ssdo( motor::move( rhv._ssdo ) ), _dof( motor::move( rhv._dof ) ),
      _pipeline_properties( std::move( rhv._pipeline_properties ) ),
      _projection( std::move( rhv._projection ) ), _ao_mode( rhv._ao_mode ),
      _dof_enabled( rhv._dof_enabled ), _bloom_enabled( rhv._bloom_enabled ),
      _fxaa_enabled( rhv._fxaa_enabled ), _tone_map( motor::move( rhv._tone_map ) ),
      _brightpass( motor::move( rhv._brightpass ) ), _bloom( motor::move( rhv._bloom ) ),
      _merge( motor::move( rhv._merge ) ), _fxaa( motor::move( rhv._fxaa ) )
{
    rhv._post_fbs.fill( nullptr );
    _hdr_fbs[ 0 ] = motor::move( rhv._hdr_fbs[ 0 ] );
    _hdr_fbs[ 1 ] = motor::move( rhv._hdr_fbs[ 1 ] );
}

//***************************************************
hdr_postprocess_pipeline::~hdr_postprocess_pipeline( void_t ) noexcept
{
    this_t::release();
}

//***************************************************
motor::graphics::framebuffer_object_mtr_t hdr_postprocess_pipeline::borrow_hdr_fb(
    size_t const idx ) noexcept
{
    if( idx >= 2 ) return nullptr;
    return _hdr_fbs[ idx ];
}

//***************************************************
motor::graphics::state_object_mtr_t hdr_postprocess_pipeline::borrow_hdr_states( void_t ) noexcept
{
    return _hdr_so;
}

//***************************************************
motor::graphics::state_object_mtr_t hdr_postprocess_pipeline::borrow_zpre_states( void_t ) noexcept
{
    return _zpre_so;
}

//***************************************************
motor::gfx::postprocess_status_t hdr_postprocess_pipeline::check_status(
    motor::graphics::gen4::frontend_ptr_t fe ) const noexcept
{
    using status_t = motor::gfx::postprocess_status_t;
    auto const check_stage = [ fe ]( auto * stage, char_cptr_t const name ) noexcept
    {
        return stage ? stage->check_status( fe ) : status_t{ status_t::state_type::pending, name };
    };

    auto status = motor::gfx::detail::check_postprocess_shader( fe, _msl, "map_to_screen" );
    if( _ao_mode == ao_mode::ssao )
    {
        status = status_t::combine( status, check_stage( _ssao, "ssao" ) );
    }
    else if( _ao_mode == ao_mode::ssdo )
    {
        status = status_t::combine( status, check_stage( _ssdo, "ssdo" ) );
    }

    if( _bloom_enabled )
    {
        status = status_t::combine( status, check_stage( _brightpass, "brightpass" ) );
        status = status_t::combine( status, check_stage( _bloom, "bloom" ) );
        status = status_t::combine( status, check_stage( _merge, "merge" ) );
    }
    if( _dof_enabled ) status = status_t::combine( status, check_stage( _dof, "dof" ) );
    status = status_t::combine( status, check_stage( _tone_map, "tone_map" ) );
    if( _fxaa_enabled ) status = status_t::combine( status, check_stage( _fxaa, "fxaa" ) );
    return status;
}

//***************************************************
void_t hdr_postprocess_pipeline::on_resize_window( uint_t const w, uint_t const h ) noexcept
{
    _wdims = motor::math::vec2ui_t( w, h );
    _wsize_changed = true;
}

//***************************************************
void_t hdr_postprocess_pipeline::on_resize( uint_t const w, uint_t const h ) noexcept
{
    _post_fb_dims = motor::math::vec2ui_t( w, h );
    _size_changed = true;
}

//***************************************************
void_t hdr_postprocess_pipeline::init( void_t ) noexcept
{
    using ao_property_t = motor::property::generic_property< ao_mode >;
    static bool_t const registered = []()
    {
        ao_property_t::set_strings_funk( []()
        {
            static char_cptrc_t labels[] = { "Off", "SSAO", "SSDO" };
            return std::make_pair( labels, std::size( labels ) );
        } );
        return true;
    }();
    (void)registered;

    _pipeline_properties.set_value( "AO", _ao_mode );
    _pipeline_properties.set_value( "DOF", _dof_enabled );
    _pipeline_properties.set_value( "Bloom", _bloom_enabled );
    _pipeline_properties.set_value( "FXAA", _fxaa_enabled );

    // init quad
    {
        struct vertex
        {
            motor::math::vec2f_t pos;
        };

        auto vb = motor::graphics::vertex_buffer_t()
                      .add_layout_element( motor::graphics::vertex_attribute::position,
                          motor::graphics::type::tfloat, motor::graphics::type_struct::vec2 )
                      .resize( 4 )
                      .update< vertex >( [ = ]( vertex * array, size_t const ne )
        {
            array[ 0 ].pos = motor::math::vec2f_t( -0.5f, -0.5f );
            array[ 1 ].pos = motor::math::vec2f_t( -0.5f, +0.5f );
            array[ 2 ].pos = motor::math::vec2f_t( +0.5f, +0.5f );
            array[ 3 ].pos = motor::math::vec2f_t( +0.5f, -0.5f );
        } );

        auto ib = motor::graphics::index_buffer_t()
                      .set_layout_element( motor::graphics::type::tuint )
                      .resize( 6 )
                      .update< uint_t >( []( uint_t * array, size_t const ne )
        {
            array[ 0 ] = 0;
            array[ 1 ] = 1;
            array[ 2 ] = 2;

            array[ 3 ] = 0;
            array[ 4 ] = 2;
            array[ 5 ] = 3;
        } );

        _post_quad = motor::shared( motor::graphics::geometry_object_t( "gfx.postprocess.quad",
            motor::graphics::primitive_type::triangles, std::move( vb ), std::move( ib ) ) );
    }

    {
        motor::graphics::state_object_t so =
            motor::graphics::state_object_t( "gfx.postprocess.render_state" );

        {
            motor::graphics::render_state_sets_t rss;
            rss.depth_s.do_change = false;
            rss.depth_s.ss.do_activate = false;
            rss.depth_s.ss.do_depth_write = false;
            rss.polygon_s.do_change = false;
            rss.polygon_s.ss.do_activate = true;
            rss.polygon_s.ss.fm = motor::graphics::fill_mode::fill;
            rss.polygon_s.ss.ff = motor::graphics::front_face::clock_wise;
            rss.polygon_s.ss.cm = motor::graphics::cull_mode::back;
            rss.clear_s.do_change = false;
            rss.clear_s.ss.clear_color = motor::math::vec4f_t( 0.1f, 0.1f, 0.1f, 1.0f );
            rss.clear_s.ss.do_activate = false;
            rss.clear_s.ss.do_color_clear = true;
            rss.clear_s.ss.do_depth_clear = true;
            rss.view_s.do_change = true;
            rss.view_s.ss.do_activate = true;
            rss.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, _post_fb_dims.x(), _post_fb_dims.y() );
            so.add_render_state_set( rss );
        }

        _post_so = motor::shared( std::move( so ) );
    }

    // map to screen
    {
        motor::graphics::state_object_t so =
            motor::graphics::state_object_t( "gfx.postprocess.map_to_screen" );

        {
            motor::graphics::render_state_sets_t rss;
            rss.depth_s.do_change = true;
            rss.depth_s.ss.do_activate = false;
            rss.depth_s.ss.do_depth_write = false;
            rss.polygon_s.do_change = true;
            rss.polygon_s.ss.do_activate = true;
            rss.polygon_s.ss.fm = motor::graphics::fill_mode::fill;
            rss.polygon_s.ss.ff = motor::graphics::front_face::clock_wise;
            rss.polygon_s.ss.cm = motor::graphics::cull_mode::back;
            rss.clear_s.do_change = true;
            rss.clear_s.ss.clear_color = motor::math::vec4f_t( 0.1f, 0.1f, 0.1f, 1.0f );
            rss.clear_s.ss.do_activate = true;
            rss.clear_s.ss.do_color_clear = true;
            rss.clear_s.ss.do_depth_clear = true;
            rss.view_s.do_change = true;
            rss.view_s.ss.do_activate = true;
            rss.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, 50, 50 );
            so.add_render_state_set( rss );
        }

        _mts_so = motor::shared( std::move( so ) );
    }

    // init msl
    // shaders for post process
    {
        // post quad object
        {
            motor::graphics::msl_object_t mslo( "gfx.postprocess.color_to_screen" );

            mslo.add( motor::graphics::msl_api_type::msl_4_0, R"(
            
            config gfx.postprocess.color_to_screen
            {
                vertex_shader
                {
                    in vec2_t pos : position ;

                    out vec2_t tx : texcoord0 ;
                    out vec4_t pos : position ;

                    void main()
                    {
                        out.tx = sign( in.pos.xy ) *0.5 + 0.5 ;
                        out.pos = vec4_t( sign( in.pos.xy ), 0.0, 1.0 ) ; 
                    }
                }

                pixel_shader
                {
                    in vec2_t tx : texcoord0 ;
                    out vec4_t color : color ;

                    tex2d_t tx_map ;

                    void main()
                    {
                        vec4_t col = rt_texture( tx_map, in.tx );
                        out.color = col ;                        
                    }
                }
            } )" );

            mslo.link_geometry( "gfx.postprocess.quad" );

            _msl = motor::shared( std::move( mslo ) );
        }
    }

    // init framebuffer
    // the framebuffers we do the post processing in.
    {
        size_t const w = _post_fb_dims.x();
        size_t const h = _post_fb_dims.y();

        // full hdr framebuffer
        {
            auto fb = motor::graphics::framebuffer_object_t( "gfx.postprocess.fb.full.hdr.0" );
            fb.set_target( motor::graphics::color_target_type::rgba_float_32, 1 ).resize( w, h );

            _post_fbs[ size_t( framebuffer_type::full_hdr_0 ) ] = motor::shared( std::move( fb ) );
        }

        // full hdr framebuffer
        {
            auto fb = motor::graphics::framebuffer_object_t( "gfx.postprocess.fb.full.hdr.1" );
            fb.set_target( motor::graphics::color_target_type::rgba_float_32, 1 ).resize( w, h );

            _post_fbs[ size_t( framebuffer_type::full_hdr_1 ) ] = motor::shared( std::move( fb ) );
        }

        // full hdr framebuffer
        {
            auto fb = motor::graphics::framebuffer_object_t( "gfx.postprocess.fb.full.hdr.2" );
            fb.set_target( motor::graphics::color_target_type::rgba_float_32, 1 ).resize( w, h );

            _post_fbs[ size_t( framebuffer_type::full_hdr_2 ) ] = motor::shared( std::move( fb ) );
        }

        // full hdr framebuffer
        {
            auto fb = motor::graphics::framebuffer_object_t( "gfx.postprocess.fb.full.hdr.3" );
            fb.set_target( motor::graphics::color_target_type::rgba_float_32, 1 ).resize( w, h );

            _post_fbs[ size_t( framebuffer_type::full_hdr_3 ) ] = motor::shared( std::move( fb ) );
        }

        // half hdr framebuffer
        {
            auto fb = motor::graphics::framebuffer_object_t( "gfx.postprocess.fb.half.hdr.0" );
            fb.set_target( motor::graphics::color_target_type::rgba_float_32, 1 )
                .resize( w >> 1, h >> 1 );

            _post_fbs[ size_t( framebuffer_type::half_hdr ) ] = motor::shared( std::move( fb ) );
        }

        // quater hdr framebuffer
        {
            auto fb = motor::graphics::framebuffer_object_t( "gfx.postprocess.fb.quater.hdr.0" );
            fb.set_target( motor::graphics::color_target_type::rgba_float_32, 1 )
                .resize( w >> 2, h >> 2 );

            _post_fbs[ size_t( framebuffer_type::quater_hdr ) ] = motor::shared( std::move( fb ) );
        }

        // eigth hdr framebuffer
        {
            auto fb = motor::graphics::framebuffer_object_t( "gfx.postprocess.fb.eigth.hdr.0" );
            fb.set_target( motor::graphics::color_target_type::rgba_float_32, 1 )
                .resize( w >> 3, h >> 3 );

            _post_fbs[ size_t( framebuffer_type::eigth_hdr ) ] = motor::shared( std::move( fb ) );
        }

        // sixteenth hdr framebuffer
        {
            auto fb = motor::graphics::framebuffer_object_t( "gfx.postprocess.fb.sixteenth.hdr.0" );
            fb.set_target( motor::graphics::color_target_type::rgba_float_32, 1 )
                .resize( w >> 4, h >> 4 );

            _post_fbs[ size_t( framebuffer_type::sixteenth_hdr ) ] =
                motor::shared( std::move( fb ) );
        }

        // full ldr framebuffer
        {
            auto fb = motor::graphics::framebuffer_object_t( "gfx.postprocess.fb.full.ldr.0" );
            fb.set_target( motor::graphics::color_target_type::rgba_uint_8, 1 ).resize( w, h );

            _post_fbs[ size_t( framebuffer_type::full_ldr ) ] = motor::shared( std::move( fb ) );
        }
    }

    // z prepass render states
    {
        motor::graphics::state_object_t so =
            motor::graphics::state_object_t( "gfx.postprocess.depth_pass" );

        {
            motor::graphics::render_state_sets_t rss;

            rss.depth_s.do_change = true;
            rss.depth_s.ss.do_activate = true;    // do depth compare
            rss.depth_s.ss.do_depth_write = true; // do depth writes
            rss.depth_s.ss.compare_funk = motor::graphics::depth_compare::less;

            rss.clear_s.do_change = true;
            rss.clear_s.ss.do_activate = true;
            rss.clear_s.ss.do_depth_clear = true; // do clear depth buffer

            rss.view_s.do_change = true;
            rss.view_s.ss.do_activate = true;
            rss.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, _post_fb_dims.x(), _post_fb_dims.y() );
            so.add_render_state_set( rss );
        }

        _zpre_so = motor::shared( std::move( so ) );
    }

    // hdr render states
    {
        motor::graphics::state_object_t so =
            motor::graphics::state_object_t( "gfx.postprocess.hdr" );

        {
            motor::graphics::render_state_sets_t rss;
            rss.depth_s.do_change = true;
            rss.depth_s.ss.do_activate = true;     // do depth compare
            rss.depth_s.ss.do_depth_write = false; // do not write depth values
            rss.depth_s.ss.compare_funk = motor::graphics::depth_compare::less_equal;

            rss.polygon_s.do_change = false;
            rss.polygon_s.ss.do_activate = true;
            rss.polygon_s.ss.fm = motor::graphics::fill_mode::fill;
            rss.polygon_s.ss.ff = motor::graphics::front_face::counter_clock_wise;
            rss.polygon_s.ss.cm = motor::graphics::cull_mode::back;

            rss.clear_s.do_change = true;
            // Alpha zero marks pixels without a view normal in attachment 1.
            rss.clear_s.ss.clear_color = motor::math::vec4f_t( 0.0f, 0.0f, 0.0f, 0.0f );
            rss.clear_s.ss.do_activate = true;
            rss.clear_s.ss.do_color_clear = true;
            rss.clear_s.ss.do_depth_clear = false; // do not clear the depth buffer

            rss.view_s.do_change = true;
            rss.view_s.ss.do_activate = true;
            rss.view_s.ss.vp = motor::math::vec4ui_t( 0, 0, _post_fb_dims.x(), _post_fb_dims.y() );
            so.add_render_state_set( rss );
        }

        _hdr_so = motor::shared( std::move( so ) );
    }

    // init framebuffer
    // the framebuffers we can render the scene to.
    // the content of those framebuffers are used in post processing
    {
        size_t const w = _post_fb_dims.x();
        size_t const h = _post_fb_dims.y();

        for( size_t i = 0; i < 2; ++i )
        {
            motor::string_t const n = motor::to_string( i );
            auto fb =
                motor::graphics::framebuffer_object_t( "gfx.postprocess.hdr.framebuffer." + n );
            fb.set_target( motor::graphics::color_target_type::rgba_float_32, 4 )
                .set_target( motor::graphics::depth_stencil_target_type::depth32 )
                .resize( w, h );

            _hdr_fbs[ i ] = motor::shared( std::move( fb ) );
        }
    }

    auto const scene_color = _hdr_fbs[ 0 ]->name() + ".0";
    auto const merged_color =
        this_t::borrow_post_framebuffer( framebuffer_type::full_hdr_1 )->name() + ".0";
    auto const tone_color =
        this_t::borrow_post_framebuffer( framebuffer_type::full_hdr_0 )->name() + ".0";

    // Bind all screen sources at configuration time. Slot 1 stays independent for previews.
    auto const add_screen_input = [ this ]( motor::string_cref_t source )
    {
        auto vars = motor::shared( motor::graphics::variable_set_t() );
        vars->texture_variable( "tx_map" )->set( source );
        _msl->add_variable_set( motor::move( vars ) );
    };
    add_screen_input( merged_color ); // FXAA reuses the merge target
    add_screen_input( tone_color );   // temporary display
    add_screen_input( tone_color );   // FXAA disabled

    // Both AO stages reuse the same targets before Bloom and tone mapping overwrite them.
    auto const scene_depth = _hdr_fbs[ 0 ]->name() + ".depth";
    auto const scene_normals = _hdr_fbs[ 0 ]->name() + ".1";
    auto * const mask = this_t::borrow_post_framebuffer( framebuffer_type::full_hdr_0 );
    auto * const scratch = this_t::borrow_post_framebuffer( framebuffer_type::full_hdr_1 );

    _ssao = motor::shared( motor::gfx::ssao_stage_t() );
    _ssao->init( scene_color, scene_depth, scene_normals, mask, scratch );
    _ssdo = motor::shared( motor::gfx::ssdo_stage_t() );
    _ssdo->init( scene_color, scene_depth, scene_normals, mask, scratch );

    _dof = motor::shared( motor::gfx::dof_stage_t() );
    _dof->init( merged_color, scene_depth,
        this_t::borrow_post_framebuffer( framebuffer_type::full_hdr_0 ) );

    // init tone mapping
    {
        _tone_map = motor::shared( motor::gfx::tone_map_stage() );
        _tone_map->init( merged_color );
        // Preserve the selected input even when Bloom is disabled before shader compilation.
        _tone_map->borrow_inputs().borrow_or_add(
            "tx_map", motor::shared( color_input_t( merged_color ) ) );
    }

    // init brightpass
    {
        _brightpass = motor::shared( motor::gfx::bright_pass_stage() );
        _brightpass->init( scene_color );
    }

    // init bloom
    {
        uint_t const w = _post_fb_dims.x();
        uint_t const h = _post_fb_dims.y();

        _bloom = motor::shared( motor::gfx::bloom_stage() );
        _bloom->init( w, h );

        using level_t = motor::gfx::bloom_stage_t::level_type;
        using fb_t = framebuffer_type;
        auto const bind_level = [ this ]( level_t level, fb_t down_source, fb_t up_source )
        {
            _bloom->set_read_render_target_for_down(
                level, this_t::borrow_post_framebuffer( down_source )->name() + ".0" );
            _bloom->set_read_render_target_for_up(
                level, this_t::borrow_post_framebuffer( up_source )->name() + ".0" );
        };

        // Backends resolve every set at configuration, including the unused end levels.
        bind_level( level_t::level_0, fb_t::full_hdr_1, fb_t::full_hdr_2 );
        bind_level( level_t::level_1, fb_t::full_hdr_1, fb_t::half_hdr );
        bind_level( level_t::level_2, fb_t::half_hdr, fb_t::quater_hdr );
        bind_level( level_t::level_3, fb_t::quater_hdr, fb_t::eigth_hdr );
        bind_level( level_t::level_4, fb_t::eigth_hdr, fb_t::sixteenth_hdr );
        bind_level( level_t::level_5, fb_t::sixteenth_hdr, fb_t::sixteenth_hdr );
    }

    // init merge
    {
        _merge = motor::shared( motor::gfx::merge_stage() );
        // merge hdr scene and bloom
        _merge->init( scene_color,
            this_t::borrow_post_framebuffer( framebuffer_type::full_hdr_2 )->name() + ".0" );
    }

    // Both branches must sample the same scene. Merge builds its bridge on compilation.
    {
        _scene_color = motor::shared( color_source_t( scene_color ) );
        _brightpass->borrow_inputs().connect( "tx_map", motor::share( _scene_color ) );
        auto * input = _merge->borrow_inputs().borrow_or_add(
            "tx_a", motor::shared( color_input_t( scene_color ) ) );
        input->connect( motor::share( _scene_color ) );
    }

    // init fxaa
    {
        _fxaa = motor::shared( motor::gfx::fxaa_stage_t() );
        // take rt from tone mapping stage
        _fxaa->init( tone_color );
    }
}

//***************************************************
void_t hdr_postprocess_pipeline::release( void_t ) noexcept
{
    motor::wire::release( motor::move( _scene_color ) );
    motor::release( motor::move( _ssao ) );
    motor::release( motor::move( _ssdo ) );
    motor::release( motor::move( _dof ) );
    _pipeline_properties.clear();
    _projection.reset();
    _ao_mode = ao_mode::off;
    _dof_enabled = false;
    _bloom_enabled = true;
    _fxaa_enabled = true;
    motor::release( motor::move( _post_quad ) );
    motor::release( motor::move( _post_so ) );
    motor::release( motor::move( _hdr_fbs[ 0 ] ) );
    motor::release( motor::move( _hdr_fbs[ 1 ] ) );
    motor::release( motor::move( _hdr_so ) );
    motor::release( motor::move( _zpre_so ) );
    motor::release( motor::move( _mts_so ) );
    motor::release( motor::move( _msl ) );

    for( size_t i = 0; i < _post_fbs.size(); ++i )
    {
        motor::release( motor::move( _post_fbs[ i ] ) );
    }

    if( _tone_map ) _tone_map->release();
    motor::release( motor::move( _tone_map ) );

    if( _brightpass ) _brightpass->release();
    motor::release( motor::move( _brightpass ) );

    if( _bloom ) _bloom->release();
    motor::release( motor::move( _bloom ) );

    if( _merge ) _merge->release();
    motor::release( motor::move( _merge ) );

    if( _fxaa ) _fxaa->release();
    motor::release( motor::move( _fxaa ) );
}

//***************************************************
void_t hdr_postprocess_pipeline::init_render( motor::graphics::gen4::frontend_ptr_t fe ) noexcept
{
    for( size_t i = 0; i < _post_fbs.size(); ++i )
    {
        fe->configure< motor::graphics::framebuffer_object_t >( _post_fbs[ i ] );
    }

    fe->configure< motor::graphics::framebuffer_object_t >( _hdr_fbs[ 0 ] );
    fe->configure< motor::graphics::framebuffer_object_t >( _hdr_fbs[ 1 ] );
    fe->configure< motor::graphics::geometry_object_t >( _post_quad );
    fe->configure< motor::graphics::msl_object_t >( _msl );
    fe->configure< motor::graphics::state_object_t >( _post_so );
    fe->configure< motor::graphics::state_object_t >( _mts_so );
    fe->configure< motor::graphics::state_object_t >( _hdr_so );
    fe->configure< motor::graphics::state_object_t >( _zpre_so );

    _ssao->init_graphics( fe );
    _ssdo->init_graphics( fe );
    _dof->init_graphics( fe );
    _tone_map->init_graphics( fe );
    _brightpass->init_graphics( fe );
    _bloom->init_graphics( fe );
    _merge->init_graphics( fe );
    _fxaa->init_graphics( fe );
}

//***************************************************
void_t hdr_postprocess_pipeline::release_render( motor::graphics::gen4::frontend_ptr_t fe ) noexcept
{
    _ssao->release_graphics( fe );
    _ssdo->release_graphics( fe );
    _dof->release_graphics( fe );
    _tone_map->release_graphics( fe );
    _brightpass->release_graphics( fe );
    _bloom->release_graphics( fe );
    _merge->release_graphics( fe );
    _fxaa->release_graphics( fe );

    for( size_t i = 0; i < _post_fbs.size(); ++i )
    {
        fe->release< motor::graphics::framebuffer_object_t >( _post_fbs[ i ] );
    }

    fe->release< motor::graphics::geometry_object_t >( _post_quad );
    fe->release< motor::graphics::msl_object_t >( _msl );
    fe->release< motor::graphics::state_object_t >( _post_so );
    fe->release< motor::graphics::state_object_t >( _mts_so );
    fe->release< motor::graphics::state_object_t >( _hdr_so );
    fe->release< motor::graphics::state_object_t >( _zpre_so );
    fe->release< motor::graphics::framebuffer_object_t >( _hdr_fbs[ 0 ] );
    fe->release< motor::graphics::framebuffer_object_t >( _hdr_fbs[ 1 ] );
}

//***************************************************
void_t hdr_postprocess_pipeline::set_projection(
    motor::math::mat4f_cptr_t const projection ) noexcept
{
    if( projection )
        _projection = *projection;
    else
        _projection.reset();

    this_t::update_depth_stages();
}

//***************************************************
void_t hdr_postprocess_pipeline::set_ssao(
    bool_t const enabled, motor::math::mat4f_cref_t projection ) noexcept
{
    this_t::set_ao_mode( ao_mode::ssao, enabled, projection );
}

//***************************************************
void_t hdr_postprocess_pipeline::set_ssdo(
    bool_t const enabled, motor::math::mat4f_cref_t projection ) noexcept
{
    this_t::set_ao_mode( ao_mode::ssdo, enabled, projection );
}

//***************************************************
void_t hdr_postprocess_pipeline::set_ao_mode(
    ao_mode const mode, bool_t const enabled, motor::math::mat4f_cref_t projection ) noexcept
{
    ao_mode selected = ao_mode::off;
    _pipeline_properties.get_value( "AO", selected );
    if( !enabled && selected != mode ) return;

    _pipeline_properties.set_value( "AO", enabled ? mode : ao_mode::off );
    if( enabled ) _projection = projection;
    this_t::update_depth_stages();
}

//***************************************************
void_t hdr_postprocess_pipeline::set_dof(
    bool_t const enabled, motor::math::mat4f_cref_t projection ) noexcept
{
    _pipeline_properties.set_value( "DOF", enabled );
    if( enabled ) _projection = projection;
    this_t::update_depth_stages();
}

//***************************************************
void_t hdr_postprocess_pipeline::update_depth_stages( void_t ) noexcept
{
    ao_mode mode = ao_mode::off;
    bool_t dof = false;
    if( _projection )
    {
        _pipeline_properties.get_value( "AO", mode );
        _pipeline_properties.get_value( "DOF", dof );

        if( mode == ao_mode::ssao ) _ssao->set_projection( *_projection );
        if( mode == ao_mode::ssdo ) _ssdo->set_projection( *_projection );
        if( dof ) _dof->set_projection( *_projection );
    }

    // Both AO stages write the same composite. Only entering or leaving AO changes the source.
    bool_t const was_enabled = _ao_mode != ao_mode::off;
    bool_t const enabled = mode != ao_mode::off;
    _ao_mode = mode;
    if( enabled != was_enabled )
    {
        auto * const source = enabled
                                  ? this_t::borrow_post_framebuffer( framebuffer_type::full_hdr_3 )
                                  : _hdr_fbs[ 0 ];
        _scene_color->set_and_exchange( source->name() + ".0" );
    }

    if( dof == _dof_enabled ) return;
    _dof_enabled = dof;
    this_t::update_hdr_inputs();
}

//***************************************************
void_t hdr_postprocess_pipeline::set_bloom_enabled( bool_t const enabled ) noexcept
{
    if( enabled == _bloom_enabled ) return;

    _pipeline_properties.set_value( "Bloom", enabled );
    _bloom_enabled = enabled;
    this_t::update_hdr_inputs();
}

//***************************************************
void_t hdr_postprocess_pipeline::set_fxaa_enabled( bool_t const enabled ) noexcept
{
    _pipeline_properties.set_value( "FXAA", enabled );
    _fxaa_enabled = enabled;
}

//***************************************************
void_t hdr_postprocess_pipeline::update_hdr_inputs( void_t ) noexcept
{
    // Without Bloom the first active stage must keep following the scene's AO switch.
    auto const route = [ this ]( color_input_t * const input, bool_t const use_dof )
    {
        input->disconnect();
        if( !use_dof && !_bloom_enabled )
        {
            input->connect( motor::share( _scene_color ) );
            return;
        }

        auto const source = use_dof ? framebuffer_type::full_hdr_2 : framebuffer_type::full_hdr_1;
        input->set_value( this_t::borrow_post_framebuffer( source )->name() + ".0" );
    };

    route( _dof->borrow_inputs().borrow_by_cast< color_input_t >( "tx_color" ), false );
    route( _tone_map->borrow_inputs().borrow_by_cast< color_input_t >( "tx_map" ), _dof_enabled );
}

//***************************************************
void_t hdr_postprocess_pipeline::render(
    motor::graphics::gen4::frontend_ptr_t fe, bool_t const temp ) noexcept
{
    // A newly enabled stage may still be compiling on this frontend.
    if( this_t::check_status( fe ).state != motor::gfx::postprocess_status_t::state_type::ready )
    {
        return;
    }

    if( _size_changed )
    {
        uint_t const w = _post_fb_dims.x();
        uint_t const h = _post_fb_dims.y();

        // change post render state
        {
            _post_so->access_render_state( 0, [ & ]( motor::graphics::render_state_sets_ref_t ss )
            {
                ss.view_s.ss.vp.z( w );
                ss.view_s.ss.vp.w( h );

                return true;
            } );
        }

        {
            for( size_t i = 0; i < _post_fbs.size(); ++i )
            {
                _post_fbs[ i ]->resize( w, h );
            }

            _hdr_fbs[ 0 ]->resize( w, h );
            _hdr_fbs[ 1 ]->resize( w, h );
        }

        fe->configure< motor::graphics::state_object_t >( _post_so );
        fe->configure< motor::graphics::framebuffer_object_t >( _hdr_fbs[ 0 ] );
        fe->configure< motor::graphics::framebuffer_object_t >( _hdr_fbs[ 1 ] );
        _size_changed = false;
    }

    auto const render_stage = [ this, fe ]( auto * stage, framebuffer_type const target )
    {
        fe->use( this_t::borrow_post_framebuffer( target ) );
        fe->push( _post_so );
        stage->render( fe );
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
        fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
    };

    if( _ao_mode != ao_mode::off )
    {
        auto * const output = this_t::borrow_post_framebuffer( framebuffer_type::full_hdr_3 );
        if( _ao_mode == ao_mode::ssao )
        {
            _ssao->render( fe, output, _post_so );
        }
        else
        {
            _ssdo->render( fe, output, _post_so );
        }
    }

    if( _bloom_enabled )
    {
        render_stage( _brightpass, framebuffer_type::full_hdr_1 );

        fe->push( _post_so );

        // downsample
        {
            // level 1
            {
                fe->use( _post_fbs[ this_t::to_idx( this_t::framebuffer_type::half_hdr ) ] );
                _bloom->render_down( motor::gfx::bloom_stage_t::level_type::level_1, fe );
                fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
            }
            // level 2
            {
                fe->use( _post_fbs[ this_t::to_idx( this_t::framebuffer_type::quater_hdr ) ] );
                _bloom->render_down( motor::gfx::bloom_stage_t::level_type::level_2, fe );
                fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
            }
            // level 3
            {
                fe->use( _post_fbs[ this_t::to_idx( this_t::framebuffer_type::eigth_hdr ) ] );
                _bloom->render_down( motor::gfx::bloom_stage_t::level_type::level_3, fe );
                fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
            }
            // level 4
            {
                fe->use( _post_fbs[ this_t::to_idx( this_t::framebuffer_type::sixteenth_hdr ) ] );
                _bloom->render_down( motor::gfx::bloom_stage_t::level_type::level_4, fe );
                fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
            }
        }

        // upsample
        {
            // level 4
            // bind eigth but read from sixteenth
            {
                fe->use( _post_fbs[ this_t::to_idx( this_t::framebuffer_type::eigth_hdr ) ] );
                _bloom->render_up( motor::gfx::bloom_stage_t::level_type::level_4, fe );
                fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
            }

            // level 3
            // bind quater but read from eigth
            {
                fe->use( _post_fbs[ this_t::to_idx( this_t::framebuffer_type::quater_hdr ) ] );
                _bloom->render_up( motor::gfx::bloom_stage_t::level_type::level_3, fe );
                fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
            }

            // level 2
            // bind half but read from quater
            {
                fe->use( _post_fbs[ this_t::to_idx( this_t::framebuffer_type::half_hdr ) ] );
                _bloom->render_up( motor::gfx::bloom_stage_t::level_type::level_2, fe );
                fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
            }

            // level 1
            // bind full but read from half
            {
                fe->use( _post_fbs[ this_t::to_idx( this_t::framebuffer_type::full_hdr_2 ) ] );
                _bloom->render_up( motor::gfx::bloom_stage_t::level_type::level_1, fe );
                fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
            }
        }

        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );

        render_stage( _merge, framebuffer_type::full_hdr_1 );
    }

    // Reuse the tone mapping target as scratch and Bloom's final upsample as output.
    if( _dof_enabled )
    {
        _dof->render(
            fe, this_t::borrow_post_framebuffer( framebuffer_type::full_hdr_2 ), _post_so );
    }

    render_stage( _tone_map, framebuffer_type::full_hdr_0 );
    if( _fxaa_enabled ) render_stage( _fxaa, framebuffer_type::full_hdr_1 );

    // map to screen
    {
        if( _wsize_changed )
        {
            float const scale = std::min( float( _wdims.x() ) / float_t( _post_fb_dims.x() ),
                float( _wdims.y() ) / float_t( _post_fb_dims.y() ) );

            int const w = int( std::lround( _post_fb_dims.x() * scale ) );
            int const h = int( std::lround( _post_fb_dims.y() * scale ) );
            int const x = ( _wdims.x() - w ) / 2;
            int const y = ( _wdims.y() - h ) / 2;

            _mts_so->access_render_state( 0, [ & ]( motor::graphics::render_state_sets_ref_t ss )
            {
                ss.view_s.ss.vp.x( x );
                ss.view_s.ss.vp.y( y );
                ss.view_s.ss.vp.z( w );
                ss.view_s.ss.vp.w( h );

                return true;
            } );
            fe->configure< motor::graphics::state_object >( _mts_so );

            _wsize_changed = false;
        }

        fe->push( _mts_so );
        motor::graphics::gen4::backend::render_detail det;
        det.varset = temp ? 1 : ( _fxaa_enabled ? 0 : 2 );
        fe->render( _msl, det );
        fe->pop( motor::graphics::gen4::backend::pop_type::render_state );
    }
}

//***************************************************
motor::hash_map< motor::string_t, motor::wire::inputs_mtr_t > hdr_postprocess_pipeline::inputs(
    void_t ) noexcept
{
    inputs_map_t ret;
    ret[ "ssao" ] = &_ssao->borrow_inputs();
    ret[ "ssdo" ] = &_ssdo->borrow_inputs();
    ret[ "dof" ] = &_dof->borrow_inputs();
    ret[ "tone_map" ] = &_tone_map->borrow_inputs();

    return ret;
}

//***************************************************
hdr_postprocess_pipeline::property_sheets_t hdr_postprocess_pipeline::property_sheets(
    void_t ) noexcept
{
    this_t::property_sheets_t ret;

    {
        ret[ "pipeline" ] = &_pipeline_properties;
        ret[ "ssao" ] = _ssao->borrow_properties();
        ret[ "ssdo" ] = _ssdo->borrow_properties();
        ret[ "dof" ] = _dof->borrow_properties();
        ret[ "tone_map" ] = _tone_map->borrow_properties();
        ret[ "brightpass" ] = _brightpass->borrow_properties();
        ret[ "bloom" ] = _bloom->borrow_properties();
        ret[ "merge" ] = _merge->borrow_properties();
        ret[ "fxaa" ] = _fxaa->borrow_properties();
    }
    return ret;
}

//***************************************************
void_t hdr_postprocess_pipeline::update_properies( void_t ) noexcept
{
    bool_t bloom = _bloom_enabled;
    _pipeline_properties.get_value( "Bloom", bloom );
    _pipeline_properties.get_value( "FXAA", _fxaa_enabled );
    this_t::set_bloom_enabled( bloom );
    this_t::update_depth_stages();
    _bloom->update_properties();
}

//***************************************************
void_t hdr_postprocess_pipeline::set_map_to_screen_texture_temp( motor::string_in_t name ) noexcept
{
    auto vs = _msl->borrow_variable_set( 1 );
    if( vs.vs )
    {
        auto * var = vs.vs->texture_variable( "tx_map" );
        if( var ) var->set( name );
    }
}

//***************************************************
motor::graphics::framebuffer_object_mtr_t hdr_postprocess_pipeline::borrow_post_framebuffer(
    this_t::framebuffer_type const t ) noexcept
{
    return _post_fbs[ size_t( t ) ];
}
