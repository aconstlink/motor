// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../typedefs.h"
#include "postprocess_status.hpp"

#include <motor/graphics/object/framebuffer_object.h>
#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/variable/wire_variable_input_bridge.hpp>
#include <motor/math/matrix/matrix4.hpp>
#include <motor/property/property_sheet.hpp>

namespace motor::gfx
{
// A full-resolution HDR gather using the scene depth before postprocessing.
// Focus distance and half-range are in view units. Aperture scales the circle
// of confusion in pixels and max_blur limits its radius in render-target pixels.
// bokeh_shape selects a circle (0), hexagon (1), octagon (2), diamond (3) or oval (4).
class dof_stage
{
    motor_this_typedefs( dof_stage );

    using frontend_t = motor::graphics::gen4::frontend_ptr_t;
    using framebuffer_ptr_t = motor::graphics::framebuffer_object_ptr_t;
    using depth_slot_t = motor::wire::input_slot< motor::math::vec4f_t >;

    framebuffer_ptr_t _scratch = nullptr; // borrowed from the pipeline
    motor::graphics::msl_object_mtr_t _gather = nullptr;
    motor::graphics::msl_object_mtr_t _resolve = nullptr;
    motor::graphics::wire_variable_input_bridge_mtr_t _brg = nullptr;
    motor::property::property_sheet_mtr_t _prop_sheet = nullptr;

  public:

    dof_stage( void_t ) noexcept = default;
    dof_stage( this_cref_t ) = delete;
    dof_stage( this_rref_t rhv ) noexcept
        : _scratch( rhv._scratch ), _gather( motor::move( rhv._gather ) ),
          _resolve( motor::move( rhv._resolve ) ), _brg( motor::move( rhv._brg ) ),
          _prop_sheet( motor::move( rhv._prop_sheet ) )
    {
    }

    ~dof_stage( void_t ) noexcept
    {
        this_t::release();
    }

    void_t init( motor::string_cref_t color, motor::string_cref_t depth,
        framebuffer_ptr_t const scratch ) noexcept
    {
        _scratch = scratch;
        this_t::init_gather( color, depth );
        this_t::init_resolve( color );
    }

  private:

    static void_t init_shader( motor::graphics::msl_object_t & mslo,
        motor::string_cref_t pixel_shader, motor::string_cref_t library = {} ) noexcept
    {
        mslo.add( motor::graphics::msl_api_type::msl_4_0, library + "\nconfig " + mslo.name() + R"(
            {
                vertex_shader
                {
                    in vec2_t pos : position ;
                    out vec2_t tx : texcoord0 ;
                    out vec4_t pos : position ;

                    void main()
                    {
                        out.tx = sign( in.pos.xy ) * 0.5 + 0.5 ;
                        out.pos = vec4_t( sign( in.pos.xy ), 0.0, 1.0 ) ;
                    }
                }

                pixel_shader
                {
                    in vec2_t tx : texcoord0 ;
                    out vec4_t color : color ;
                )" + pixel_shader + "\n} }" );
        mslo.link_geometry( "gfx.postprocess.quad" );
    }

    void_t init_gather( motor::string_cref_t color, motor::string_cref_t depth ) noexcept
    {
        motor::graphics::msl_object_t mslo( "gfx.postprocess.stage.dof" );
        this_t::init_shader( mslo, R"(
                    tex2d_t tx_color ;
                    tex2d_t tx_depth ;
                    vec4_t proj_depth ;
                    float_t focus_distance ;
                    float_t focus_range ;
                    float_t aperture ;
                    float_t max_blur ;
                    int_t bokeh_shape ;

                    void main()
                    {
                        vec2_t uv = in.tx ;
                        vec4_t center = rt_texture( tx_color, uv ) ;
                        if( max_blur <= 0.5 || aperture <= 0.0 )
                        {
                            out.color = vec4_t( center.xyz, 0.0 ) ;
                            return ;
                        }

                        float_t limit = min( max_blur, 20.0 ) ;
                        float_t focus = max( focus_distance, 0.0001 ) ;
                        float_t band = max( focus_range, 0.0 ) ;
                        float_t depth = rt_texture( tx_depth, uv ).r ;
                        float_t coc = msl.dof.coc( depth, proj_depth, focus, band, aperture, limit ) ;

                        vec2_t texel = vec2_t( 1.0, 1.0 ) / texture_dims( tx_depth ) ;
                        vec2_t lo = texel * 0.5 ;
                        vec2_t hi = vec2_t( 1.0, 1.0 ) - lo ;

                        // Interleave nine pixel-aligned grids. The 3x3 resolve visits every phase,
                        // so small highlights are sampled consistently across the aperture.
                        vec2_t pixel = floor( uv / texel ) ;
                        vec2_t phase = pixel - floor( pixel / 3.0 ) * 3.0 - 1.0 ;
                        float_t outer = 3.0 * floor( ( limit + 1.5 ) / 3.0 ) ;
                        float_t unit_area = 1.0 / msl.dof.pupil_area( bokeh_shape ) ;

                        float_t bg_weight = unit_area * max( 1.5 - abs( coc ), 0.0001 ) ;
                        vec3_t background = center.xyz * bg_weight ;
                        vec3_t foreground = vec3_t( 0.0, 0.0, 0.0 ) ;
                        float_t coverage = 0.0 ;

                        // Blend the central cell into nine full-resolution taps near focus.
                        float_t dense = clamp( 3.0 - abs( coc ), 0.0, 1.0 ) ;
                        for( float_t stride = 1.0; stride <= 3.0; stride += 2.0 )
                        {
                            float_t extent = 1.0 ;
                            vec2_t shift = vec2_t( 0.0, 0.0 ) ;
                            float_t cell_area = dense * unit_area ;
                            if( stride > 1.0 )
                            {
                                extent = outer ;
                                shift = vec2_t( phase.y, -phase.x ) ;
                                cell_area = 9.0 * unit_area ;
                            }

                            for( float_t y = -extent; y <= extent; y += stride )
                            {
                                for( float_t x = -extent; x <= extent; x += stride )
                                {
                                    float_t area = cell_area ;
                                    if( stride > 1.0 && x == 0.0 && y == 0.0 ) area *= 1.0 - dense ;
                                    vec2_t offset = vec2_t( x, y ) + shift ;
                                    float_t r = msl.dof.pupil_radius( offset, bokeh_shape ) ;
                                    if( area > 0.0 && r < limit + 0.5 )
                                    {
                                        vec2_t tap = clamp( uv + ( offset ' texel ), lo, hi ) ;
                                        float_t d = rt_texture( tx_depth, tap ).r ;
                                        float_t other = msl.dof.coc( d, proj_depth, focus, band, aperture, limit ) ;
                                        vec3_t rgb = rt_texture( tx_color, tap ).xyz ;

                                        // Keep sharp foreground edges out of the far blur.
                                        float_t far_radius = min( coc, other ) ;
                                        if( coc < 0.0 && other >= 0.0 ) far_radius = -coc ;
                                        float_t edge = max( 1.0, r ) - 0.5 ;
                                        float_t far_weight = area * clamp( far_radius - edge, 0.0, 1.0 ) ;
                                        background += rgb * far_weight ;
                                        bg_weight += far_weight ;

                                        // A near sample can cover a sharp pixel. Normalize by its own blur area.
                                        float_t near_weight = area * clamp( -other - edge, 0.0, 1.0 ) ;
                                        near_weight = near_weight / max( other * other, 1.0 ) ;
                                        foreground += rgb * near_weight ;
                                        coverage += near_weight ;
                                    }
                                }
                            }
                        }

                        vec3_t base = background / bg_weight ;
                        vec3_t layer = foreground / max( coverage, 0.00001 ) ;
                        float_t opacity = min( coverage, 1.0 ) ;
                        // Only defocused pixels participate in the noise reduction pass.
                        float_t softness = clamp( ( abs( coc ) - 0.5 ) / 1.5, 0.0, 1.0 ) ;
                        out.color = vec4_t( mix( base, layer, opacity ), max( softness, opacity ) ) ;
                    } )",
            R"(
            library dof
            {
                // Area of each aperture at unit radius, in square pixels.
                float_t pupil_area( int_t shape )
                {
                    float_t area = 3.1415927 ;
                    if( shape == 1 ) area = 2.5980762 ;
                    if( shape == 2 ) area = 2.8284271 ;
                    if( shape == 3 ) area = 2.0 ;
                    if( shape == 4 ) area = 1.5707963 ;
                    return area ;
                }

                // Smallest aperture radius that includes this pixel.
                float_t pupil_radius( vec2_t offset, int_t shape )
                {
                    float_t x = abs( offset.x ) ;
                    float_t y = abs( offset.y ) ;
                    float_t r = length( offset ) ;
                    if( shape == 1 ) r = max( 1.1547005 * y, x + 0.5773503 * y ) ;
                    if( shape == 2 ) r = max( x, y ) + 0.4142136 * min( x, y ) ;
                    if( shape == 3 ) r = x + y ;
                    if( shape == 4 ) r = length( vec2_t( 2.0 * x, y ) ) ;
                    return r ;
                }

                // Invert the depth projection. Negative radii are in front of the focus band.
                float_t coc( float_t depth, vec4_t p, float_t focus, float_t band, float_t scale, float_t limit )
                {
                    float_t ndc = depth * 2.0 - 1.0 ;
                    float_t z = abs( p.y - ndc * p.w ) / max( abs( ndc * p.z - p.x ), 0.0000001 ) ;
                    float_t delta = z - focus ;
                    float_t radius = scale * max( abs( delta ) - band, 0.0 ) / max( z, 0.0001 ) ;
                    return sign( delta ) * min( radius, limit ) ;
                }
            } )" );

        auto vars = motor::shared( motor::graphics::variable_set_t() );
        vars->texture_variable( "tx_color" )->set( color );
        vars->texture_variable( "tx_depth" )->set( depth );
        vars->data_variable< motor::math::vec4f_t >( "proj_depth" )
            ->set( { -1.0f, 0.0f, 0.0f, 1.0f } );
        vars->data_variable< float_t >( "focus_distance" )->set( 8.0f );
        vars->data_variable< float_t >( "focus_range" )->set( 0.4f );
        vars->data_variable< float_t >( "aperture" )->set( 18.0f );
        vars->data_variable< float_t >( "max_blur" )->set( 12.0f );
        vars->data_variable< int_t >( "bokeh_shape" )->set( 0 );
        mslo.add_variable_set( motor::share( vars ) );
        _gather = motor::shared( std::move( mslo ) );
        _brg =
            motor::shared( motor::graphics::wire_variable_input_bridge_t( motor::move( vars ) ) );

        _prop_sheet = motor::shared( motor::property::property_sheet_t() );
        auto const add = [ this ]( char_cptr_t const name, float_t const low, float_t const high )
        {
            auto * const slot = _brg->borrow_inputs().borrow( name );
            motor::property::add_is_property< float_t >( name, slot, *_prop_sheet );
            auto * const prop = _prop_sheet->borrow_property< motor::wire::is_float_t >( name );
            prop->set_min_max( motor::property::min_max< float_t >( low, high ) );
        };

        add( "focus_distance", 0.01f, 100.0f );
        add( "focus_range", 0.0f, 20.0f );
        add( "aperture", 0.0f, 64.0f );
        add( "max_blur", 0.0f, 20.0f );

        auto * const shape = _brg->borrow_inputs().borrow( "bokeh_shape" );
        motor::property::add_is_property< int_t >( "bokeh_shape", shape, *_prop_sheet );
        _prop_sheet->borrow_property< motor::wire::input_slot< int_t > >( "bokeh_shape" )
            ->set_min_max( motor::property::min_max< int_t >( 0, 4 ) );
    }

    void_t init_resolve( motor::string_cref_t color ) noexcept
    {
        motor::graphics::msl_object_t mslo( "gfx.postprocess.stage.dof_resolve" );
        this_t::init_shader( mslo, R"(
                    tex2d_t tx_gather ;
                    tex2d_t tx_color ;

                    void main()
                    {
                        vec2_t uv = in.tx ;
                        vec4_t center = rt_texture( tx_gather, uv ) ;
                        float_t alpha = rt_texture( tx_color, uv ).w ;
                        if( center.w <= 0.0 )
                        {
                            out.color = vec4_t( center.xyz, alpha ) ;
                            return ;
                        }

                        vec2_t texel = vec2_t( 1.0, 1.0 ) / texture_dims( tx_gather ) ;
                        vec2_t lo = texel * 0.5 ;
                        vec2_t hi = vec2_t( 1.0, 1.0 ) - lo ;
                        vec3_t sum = center.xyz ;
                        float_t weight = 1.0 ;
                        float_t y = -1.0 ;
                        for( int_t j = 0; j < 3; ++j )
                        {
                            float_t x = -1.0 ;
                            for( int_t i = 0; i < 3; ++i )
                            {
                                if( i != 1 || j != 1 )
                                {
                                    vec2_t tap = uv + ( vec2_t( x, y ) ' texel ) ;
                                    vec4_t c = rt_texture( tx_gather, clamp( tap, lo, hi ) ) ;
                                    sum += c.xyz * c.w ;
                                    weight += c.w ;
                                }
                                x += 1.0 ;
                            }
                            y += 1.0 ;
                        }
                        out.color = vec4_t( mix( center.xyz, sum / weight, center.w ), alpha ) ;
                    } )" );
        auto vars = motor::shared( motor::graphics::variable_set_t() );
        vars->texture_variable( "tx_gather" )->set( _scratch->name() + ".0" );
        vars->texture_variable( "tx_color" )->set( color );
        mslo.add_variable_set( motor::move( vars ) );
        _resolve = motor::shared( std::move( mslo ) );
    }

  public:

    void_t set_projection( motor::math::mat4f_cref_t projection ) noexcept
    {
        auto & inputs = _brg->borrow_inputs();
        inputs.borrow_by_cast< depth_slot_t >( "proj_depth" )
            ->set_value(
                { projection[ 10 ], projection[ 11 ], projection[ 14 ], projection[ 15 ] } );
    }

    void_t release( void_t ) noexcept
    {
        motor::release( motor::move( _prop_sheet ) );
        motor::release( motor::move( _brg ) );
        motor::release( motor::move( _gather ) );
        motor::release( motor::move( _resolve ) );
        _scratch = nullptr;
    }

    void_t init_graphics( frontend_t const fe ) noexcept
    {
        fe->configure< motor::graphics::msl_object_t >( _gather );
        fe->configure< motor::graphics::msl_object_t >( _resolve );
    }

    void_t release_graphics( frontend_t const fe ) noexcept
    {
        fe->release< motor::graphics::msl_object_t >( _gather );
        fe->release< motor::graphics::msl_object_t >( _resolve );
    }

    void_t render( frontend_t const fe, framebuffer_ptr_t const output ) noexcept
    {
        using backend_t = motor::graphics::gen4::backend_t;
        _brg->pull_data();
        auto * const source = _gather->borrow_variable_set( 0 ).vs->texture_variable( "tx_color" );
        _resolve->borrow_variable_set( 0 ).vs->texture_variable( "tx_color" )->set( source->get() );

        backend_t::render_detail_t det;
        fe->use( _scratch );
        fe->render( _gather, det );
        fe->unuse( backend_t::unuse_type::framebuffer );

        fe->use( output );
        fe->render( _resolve, det );
        fe->unuse( backend_t::unuse_type::framebuffer );
    }

    motor::gfx::postprocess_status_t check_status( frontend_t const fe ) const noexcept
    {
        using motor::gfx::detail::check_postprocess_shader;
        return motor::gfx::postprocess_status_t::combine(
            check_postprocess_shader( fe, _gather, "dof" ),
            check_postprocess_shader( fe, _resolve, "dof_resolve" ) );
    }

    motor::wire::inputs_ref_t borrow_inputs( void_t ) noexcept
    {
        return _brg->borrow_inputs();
    }

    motor::property::property_sheet_mtr_t borrow_properties( void_t ) noexcept
    {
        return _prop_sheet;
    }
};
motor_typedef( dof_stage );
} // namespace motor::gfx
