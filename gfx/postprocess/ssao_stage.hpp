// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../typedefs.h"
#include "postprocess_status.hpp"

#include <motor/graphics/variable/wire_variable_input_bridge.hpp>
#include <motor/math/matrix/matrix4.hpp>
#include <motor/property/property_sheet.hpp>

namespace motor::gfx
{
class ssao_stage
{
    motor_this_typedefs( ssao_stage );

    motor::graphics::msl_object_mtr_t _msl = nullptr;
    motor::graphics::wire_variable_input_bridge_mtr_t _brg = nullptr;
    motor::property::property_sheet_mtr_t _prop_sheet = nullptr;

  public:

    ssao_stage( void_t ) noexcept = default;
    ssao_stage( this_cref_t ) = delete;
    ssao_stage( this_rref_t rhv ) noexcept
        : _msl( motor::move( rhv._msl ) ), _brg( motor::move( rhv._brg ) ),
          _prop_sheet( motor::move( rhv._prop_sheet ) )
    {
    }

    ~ssao_stage( void_t ) noexcept { this_t::release(); }

    void_t init( motor::string_cref_t color, motor::string_cref_t depth ) noexcept
    {
        motor::graphics::msl_object_t mslo( "gfx.postprocess.stage.ssao" );
        mslo.add( motor::graphics::msl_api_type::msl_4_0, R"(
            library ssao
            {
                // Invert the depth mapping of motor's centered perspective and ortho cameras.
                vec3_t view_position( vec2_t uv, float_t d, vec2_t scale, vec4_t p )
                {
                    float_t ndc = d * 2.0 - 1.0 ;
                    float_t z = ( p.y - ndc * p.w ) / ( ndc * p.z - p.x ) ;
                    float_t w = p.z * z + p.w ;
                    vec2_t xy = ( uv * 2.0 - 1.0 ) * w / scale ;
                    return vec3_t( xy, z ) ;
                }

                // At a silhouette take the difference on the closer side of the surface.
                vec3_t tangent( vec3_t a, vec3_t b )
                {
                    return dot( a, a ) < dot( b, b ) ? a : b ;
                }
            }

            config gfx.postprocess.stage.ssao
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

                    tex2d_t tx_color ;
                    tex2d_t tx_depth ;
                    vec2_t proj_scale ;
                    vec4_t proj_depth ;
                    float_t radius ;
                    float_t bias ;
                    float_t strength ;

                    void main()
                    {
                        vec2_t uv = in.tx ;
                        vec4_t hdr = rt_texture( tx_color, uv ) ;
                        float_t depth = rt_texture( tx_depth, uv ).r ;
                        if( depth >= 1.0 || radius <= 0.0 || strength <= 0.0 )
                        {
                            out.color = hdr ;
                            return ;
                        }

                        vec2_t texel = vec2_t( 1.0, 1.0 ) / texture_dims( tx_depth ) ;
                        vec2_t lo = texel * 0.5 ;
                        vec2_t hi = vec2_t( 1.0, 1.0 ) - lo ;
                        vec2_t left = max( uv - vec2_t( texel.x, 0.0 ), lo ) ;
                        vec2_t right = min( uv + vec2_t( texel.x, 0.0 ), hi ) ;
                        vec2_t down = max( uv - vec2_t( 0.0, texel.y ), lo ) ;
                        vec2_t up = min( uv + vec2_t( 0.0, texel.y ), hi ) ;

                        vec3_t center = msl.ssao.view_position( uv, depth, proj_scale, proj_depth ) ;
                        vec3_t l = msl.ssao.view_position( left, rt_texture( tx_depth, left ).r, proj_scale, proj_depth ) ;
                        vec3_t r = msl.ssao.view_position( right, rt_texture( tx_depth, right ).r, proj_scale, proj_depth ) ;
                        vec3_t b = msl.ssao.view_position( down, rt_texture( tx_depth, down ).r, proj_scale, proj_depth ) ;
                        vec3_t t = msl.ssao.view_position( up, rt_texture( tx_depth, up ).r, proj_scale, proj_depth ) ;
                        vec3_t dx = msl.ssao.tangent( center - l, r - center ) ;
                        vec3_t dy = msl.ssao.tangent( center - b, t - center ) ;
                        // The clamped outer neighbor coincides with the center at the image edge.
                        if( uv.x < texel.x ) dx = r - center ;
                        if( uv.x > 1.0 - texel.x ) dx = center - l ;
                        if( uv.y < texel.y ) dy = t - center ;
                        if( uv.y > 1.0 - texel.y ) dy = center - b ;
                        vec3_t normal = ( dx.yzx ' dy.zxy ) - ( dx.zxy ' dy.yzx ) ;
                        normal = normal / max( length( normal ), 0.000000000001 ) ;

                        // Project the view-space radius to UV, then sample a golden-angle spiral.
                        float_t clip_w = proj_depth.z * center.z + proj_depth.w ;
                        vec2_t extent = proj_scale * ( 0.5 * radius / clip_w ) ;
                        vec2_t direction = vec2_t( 1.0, 0.0 ) ;
                        float_t obscurance = 0.0 ;
                        float_t distance_uv = 0.03125 ;
                        for( int_t i = 0; i < 16; ++i )
                        {
                            vec2_t point_uv = uv + ( direction ' extent ) * distance_uv ;
                            direction = vec2_t( -0.737369 * direction.x - 0.675490 * direction.y,
                                0.675490 * direction.x - 0.737369 * direction.y ) ;
                            distance_uv += 0.0625 ;

                            // Sample texel centers even with a linearly filtered depth attachment.
                            vec2_t tap = ( floor( clamp( point_uv, lo, hi ) / texel ) + 0.5 ) ' texel ;
                            float_t d = rt_texture( tx_depth, tap ).r ;
                            if( d < 1.0 && point_uv.x >= 0.0 && point_uv.y >= 0.0 &&
                                point_uv.x < 1.0 && point_uv.y < 1.0 )
                            {
                                vec3_t p = msl.ssao.view_position( tap, d, proj_scale, proj_depth ) ;
                                vec3_t delta = p - center ;
                                float_t dist = max( length( delta ), 0.00001 ) ;
                                float_t cosine = max( dot( normal, delta ) / dist - bias, 0.0 ) ;
                                float_t range_weight = max( 1.0 - dist / radius, 0.0 ) ;
                                obscurance += cosine * range_weight ;
                            }
                        }

                        float_t visibility = clamp( 1.0 - strength * obscurance / 16.0, 0.0, 1.0 ) ;
                        out.color = vec4_t( hdr.xyz * visibility, hdr.w ) ;
                    }
                }
            } )" );
        mslo.link_geometry( "gfx.postprocess.quad" );

        auto vars = motor::shared( motor::graphics::variable_set_t() );
        vars->texture_variable( "tx_color" )->set( color );
        vars->texture_variable( "tx_depth" )->set( depth );
        vars->data_variable< motor::math::vec2f_t >( "proj_scale" )->set( { 1.0f, 1.0f } );
        vars->data_variable< motor::math::vec4f_t >( "proj_depth" )->set( { -1.0f, 0.0f, 0.0f, 1.0f } );
        vars->data_variable< float_t >( "radius" )->set( 0.75f );
        vars->data_variable< float_t >( "bias" )->set( 0.05f );
        vars->data_variable< float_t >( "strength" )->set( 2.5f );
        mslo.add_variable_set( motor::share( vars ) );
        _msl = motor::shared( std::move( mslo ) );
        _brg = motor::shared( motor::graphics::wire_variable_input_bridge_t( motor::move( vars ) ) );

        _prop_sheet = motor::shared( motor::property::property_sheet_t() );
        auto const add = [ this ]( char_cptr_t name, float_t low, float_t high )
        {
            auto * slot = _brg->borrow_inputs().borrow( name );
            motor::property::add_is_property< float_t >( name, slot, *_prop_sheet );
            auto * prop = _prop_sheet->borrow_property< motor::wire::is_float_t >( name );
            prop->set_min_max( motor::property::min_max< float_t >( low, high ) );
        };
        add( "radius", 0.01f, 5.0f );
        add( "bias", 0.0f, 0.5f );
        add( "strength", 0.0f, 8.0f );
    }

    void_t set_projection( motor::math::mat4f_cref_t p ) noexcept
    {
        auto & inputs = _brg->borrow_inputs();
        using scale_t = motor::wire::input_slot< motor::math::vec2f_t >;
        using depth_t = motor::wire::input_slot< motor::math::vec4f_t >;
        inputs.borrow_by_cast< scale_t >( "proj_scale" )->set_value( { p[ 0 ], p[ 5 ] } );
        inputs.borrow_by_cast< depth_t >( "proj_depth" )->set_value(
            { p[ 10 ], p[ 11 ], p[ 14 ], p[ 15 ] } );
    }

    void_t release( void_t ) noexcept
    {
        motor::release( motor::move( _prop_sheet ) );
        motor::release( motor::move( _brg ) );
        motor::release( motor::move( _msl ) );
    }

    void_t init_graphics( motor::graphics::gen4::frontend_ptr_t fe ) noexcept
    {
        fe->configure< motor::graphics::msl_object_t >( _msl );
    }

    void_t release_graphics( motor::graphics::gen4::frontend_ptr_t fe ) noexcept
    {
        fe->release< motor::graphics::msl_object_t >( _msl );
    }

    void_t render( motor::graphics::gen4::frontend_ptr_t fe ) noexcept
    {
        _brg->pull_data();
        motor::graphics::gen4::backend::render_detail det;
        fe->render( _msl, det );
    }

    motor::gfx::postprocess_status_t check_status(
        motor::graphics::gen4::frontend_ptr_t fe ) const noexcept
    {
        return motor::gfx::detail::check_postprocess_shader( fe, _msl, "ssao" );
    }

    motor::wire::inputs_ref_t borrow_inputs( void_t ) noexcept { return _brg->borrow_inputs(); }

    motor::property::property_sheet_mtr_t borrow_properties( void_t ) noexcept
    {
        return _prop_sheet;
    }
};
motor_typedef( ssao_stage );
} // namespace motor::gfx
