// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../typedefs.h"
#include "postprocess_status.hpp"

#include <motor/graphics/object/framebuffer_object.h>
#include <motor/graphics/variable/wire_variable_input_bridge.hpp>
#include <motor/math/matrix/matrix4.hpp>
#include <motor/property/property_sheet.hpp>

#include <algorithm>

namespace motor::gfx
{
class ssao_stage
{
    motor_this_typedefs( ssao_stage );

    using framebuffer_ptr_t = motor::graphics::framebuffer_object_ptr_t;
    using frontend_t = motor::graphics::gen4::frontend_ptr_t;
    using shader_ptr_t = motor::graphics::msl_object_mtr_t;
    using vec2_t = motor::math::vec2f_t;

    // Borrowed from the pipeline. The mask stores visibility and linear view depth.
    framebuffer_ptr_t _mask = nullptr;
    framebuffer_ptr_t _scratch = nullptr;
    shader_ptr_t _msl = nullptr;
    shader_ptr_t _blur = nullptr;
    shader_ptr_t _composite = nullptr;
    motor::graphics::wire_variable_input_bridge_mtr_t _brg = nullptr;
    motor::property::property_sheet_mtr_t _prop_sheet = nullptr;

  public:

    ssao_stage( void_t ) noexcept = default;
    ssao_stage( this_cref_t ) = delete;
    ssao_stage( this_rref_t rhv ) noexcept
        : _mask( rhv._mask ), _scratch( rhv._scratch ), _msl( motor::move( rhv._msl ) ),
          _blur( motor::move( rhv._blur ) ), _composite( motor::move( rhv._composite ) ),
          _brg( motor::move( rhv._brg ) ), _prop_sheet( motor::move( rhv._prop_sheet ) )
    {
    }

    ~ssao_stage( void_t ) noexcept
    {
        this_t::release();
    }

    // Opt in via normal_guided. tx_normal stores unit view-space normals as N * 0.5 + 0.5.
    // Alpha zero marks pixels without a normal and falls back to depth reconstruction.
    void_t init( motor::string_cref_t color, motor::string_cref_t depth,
        motor::string_cref_t normals, framebuffer_ptr_t mask, framebuffer_ptr_t scratch ) noexcept
    {
        _mask = mask;
        _scratch = scratch;
        motor::graphics::msl_object_t mslo( "gfx.postprocess.stage.ssao" );
        this_t::init_shader( mslo, R"(
                    float_t rotate_samples ;
                    tex2d_t tx_depth ;
                    tex2d_t tx_normal ;
                    int_t normal_guided ;
                    vec2_t proj_scale ;
                    vec4_t proj_depth ;
                    float_t radius ;
                    float_t bias ;
                    float_t strength ;

                    void main()
                    {
                        vec2_t uv = in.tx ;
                        float_t depth = rt_texture( tx_depth, uv ).r ;
                        if( depth >= 1.0 || radius <= 0.0 || strength <= 0.0 )
                        {
                            out.color = vec4_t( 1.0, -1.0, 0.0, 1.0 ) ;
                            return ;
                        }

                        vec2_t texel = vec2_t( 1.0, 1.0 ) / texture_dims( tx_depth ) ;
                        vec2_t lo = texel * 0.5 ;
                        vec2_t hi = vec2_t( 1.0, 1.0 ) - lo ;

                        vec3_t center = msl.ssao.view_position( uv, depth, proj_scale, proj_depth ) ;
                        vec3_t normal = vec3_t( 0.0, 0.0, 0.0 ) ;
                        vec3_t axis_x = vec3_t( 0.0, 0.0, 0.0 ) ;
                        vec3_t axis_y = vec3_t( 0.0, 0.0, 0.0 ) ;
                        int_t guided = normal_guided ;
                        if( guided != 0 )
                        {
                            vec4_t encoded = rt_texture( tx_normal, uv ) ;
                            normal = encoded.xyz * 2.0 - 1.0 ;
                            if( encoded.w <= 0.0 || dot( normal, normal ) < 0.0001 ) guided = 0 ;
                        }
                        if( guided != 0 )
                        {
                            normal = normalize( normal ) ;
                            vec3_t ref_axis = vec3_t( 0.0, 0.0, 1.0 ) ;
                            if( abs( normal.z ) > 0.99 ) ref_axis = vec3_t( 0.0, 1.0, 0.0 ) ;
                            axis_x = normalize( msl.ssao.cross_product( ref_axis, normal ) ) ;
                            axis_y = msl.ssao.cross_product( normal, axis_x ) ;
                        }
                        else
                        {
                            vec2_t left = max( uv - vec2_t( texel.x, 0.0 ), lo ) ;
                            vec2_t right = min( uv + vec2_t( texel.x, 0.0 ), hi ) ;
                            vec2_t down = max( uv - vec2_t( 0.0, texel.y ), lo ) ;
                            vec2_t up = min( uv + vec2_t( 0.0, texel.y ), hi ) ;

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
                            normal = msl.ssao.cross_product( dx, dy ) ;
                            normal = normal / max( length( normal ), 0.000000000001 ) ;
                        }

                        // The depth-only path uses a spiral in screen space.
                        float_t clip_w = proj_depth.z * center.z + proj_depth.w ;
                        vec2_t extent = proj_scale * ( 0.5 * radius / clip_w ) ;
                        // Interleaved gradient noise. Keep the rotation stable at each pixel.
                        vec2_t pixel = floor( uv / texel ) ;
                        float_t phase = fract( 52.9829189 * fract( dot( pixel, vec2_t( 0.06711056, 0.00583715 ) ) ) ) ;
                        float_t angle = rotate_samples * 6.2831853 * phase ;
                        vec2_t direction = vec2_t( cos( angle ), sin( angle ) ) ;
                        float_t obscurance = 0.0 ;
                        float_t stratum = 0.03125 ;
                        for( int_t i = 0; i < 16; ++i )
                        {
                            vec2_t point_uv = uv + ( direction ' extent ) * stratum ;
                            float_t probe_z = center.z ;
                            if( guided != 0 )
                            {
                                // Cosine-weighted hemisphere, with the radial strata permuted independently.
                                vec3_t plane = axis_x * direction.x + axis_y * direction.y ;
                                vec3_t ray = plane * sqrt( stratum ) + normal * sqrt( 1.0 - stratum ) ;
                                float_t radial = 0.05 + 0.95 * fract( 7.0 * stratum + rotate_samples * phase ) ;
                                vec3_t probe = center + ray * ( radius * radial ) ;
                                probe_z = probe.z ;
                                float_t w = proj_depth.z * probe.z + proj_depth.w ;
                                float_t z = proj_depth.x * probe.z + proj_depth.y ;
                                point_uv = vec2_t( -1.0, -1.0 ) ;
                                if( w > 0.00001 && abs( z ) <= w )
                                    point_uv = ( probe.xy ' proj_scale ) * ( 0.5 / w ) + 0.5 ;
                            }
                            direction = vec2_t( -0.737369 * direction.x - 0.675490 * direction.y,
                                0.675490 * direction.x - 0.737369 * direction.y ) ;
                            stratum += 0.0625 ;

                            // Sample texel centers even with a linearly filtered depth attachment.
                            vec2_t tap = ( floor( clamp( point_uv, lo, hi ) / texel ) + 0.5 ) ' texel ;
                            float_t d = rt_texture( tx_depth, tap ).r ;
                            if( d < 1.0 && point_uv.x >= 0.0 && point_uv.y >= 0.0 &&
                                point_uv.x < 1.0 && point_uv.y < 1.0 )
                            {
                                vec3_t p = msl.ssao.view_position( tap, d, proj_scale, proj_depth ) ;
                                vec3_t delta = p - center ;
                                float_t dist = max( length( delta ), 0.00001 ) ;
                                float_t range_weight = max( 1.0 - dist / radius, 0.0 ) ;
                                if( guided != 0 )
                                {
                                    // The camera looks towards -Z. Only geometry above the surface can occlude.
                                    if( p.z > probe_z + bias * radius && dot( normal, delta ) > 0.0001 )
                                        obscurance += range_weight ;
                                }
                                else
                                {
                                    float_t cosine = max( dot( normal, delta ) / dist - bias, 0.0 ) ;
                                    obscurance += cosine * range_weight ;
                                }
                            }
                        }

                        float_t visibility = clamp( 1.0 - strength * obscurance / 16.0, 0.0, 1.0 ) ;
                        out.color = vec4_t( visibility, abs( center.z ), 0.0, 1.0 ) ;
                    } )",
            R"(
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

                vec3_t cross_product( vec3_t a, vec3_t b )
                {
                    return ( a.yzx ' b.zxy ) - ( a.zxy ' b.yzx ) ;
                }

                // At a silhouette take the difference on the closer side of the surface.
                vec3_t tangent( vec3_t a, vec3_t b )
                {
                    return dot( a, a ) < dot( b, b ) ? a : b ;
                }
            } )" );

        auto vars = motor::shared( motor::graphics::variable_set_t() );
        vars->data_variable< float_t >( "rotate_samples" )->set( 1.0f );
        vars->texture_variable( "tx_depth" )->set( depth );
        vars->texture_variable( "tx_normal" )->set( normals );
        vars->data_variable< int_t >( "normal_guided" )->set( 0 );
        vars->data_variable< motor::math::vec2f_t >( "proj_scale" )->set( { 1.0f, 1.0f } );
        vars->data_variable< motor::math::vec4f_t >( "proj_depth" )
            ->set( { -1.0f, 0.0f, 0.0f, 1.0f } );
        vars->data_variable< float_t >( "radius" )->set( 0.75f );
        vars->data_variable< float_t >( "bias" )->set( 0.05f );
        vars->data_variable< float_t >( "strength" )->set( 2.5f );
        mslo.add_variable_set( motor::share( vars ) );
        _msl = motor::shared( std::move( mslo ) );
        _brg =
            motor::shared( motor::graphics::wire_variable_input_bridge_t( motor::move( vars ) ) );

        this_t::init_blur( normals );
        this_t::init_composite( color );

        // Keep one input sheet for the whole stage, including the two filter passes.
        auto & inputs = _brg->borrow_inputs();
        inputs.add( "blur_radius", motor::shared( motor::wire::input_slot< int_t >( 4 ) ) );
        inputs.add( "depth_threshold", motor::shared( motor::wire::is_float_t( 0.15f ) ) );
        inputs.add( "normal_power", motor::shared( motor::wire::is_float_t( 8.0f ) ) );
        inputs.add( "ao_only", motor::shared( motor::wire::input_slot< int_t >( 0 ) ) );
        using texture_t = motor::graphics::texture_variable_data;
        inputs.add( "tx_color", motor::shared( motor::wire::input_slot< texture_t >( color ) ) );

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
        add( "rotate_samples", 0.0f, 1.0f );
        add( "depth_threshold", 0.001f, 1.0f );
        add( "normal_power", 0.0f, 64.0f );
        auto const add_int = [ & ]( char_cptr_t name, int_t high )
        {
            motor::property::add_is_property< int_t >( name, inputs.borrow( name ), *_prop_sheet );
            _prop_sheet->borrow_property< motor::wire::input_slot< int_t > >( name )->set_min_max(
                motor::property::min_max< int_t >( 0, high ) );
        };
        add_int( "normal_guided", 1 );
        add_int( "blur_radius", 8 );
    }

    void_t set_projection( motor::math::mat4f_cref_t p ) noexcept
    {
        auto & inputs = _brg->borrow_inputs();
        using scale_t = motor::wire::input_slot< motor::math::vec2f_t >;
        using depth_t = motor::wire::input_slot< motor::math::vec4f_t >;
        inputs.borrow_by_cast< scale_t >( "proj_scale" )->set_value( { p[ 0 ], p[ 5 ] } );
        inputs.borrow_by_cast< depth_t >( "proj_depth" )
            ->set_value( { p[ 10 ], p[ 11 ], p[ 14 ], p[ 15 ] } );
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

    void_t init_blur( motor::string_cref_t normals ) noexcept
    {
        motor::graphics::msl_object_t mslo( "gfx.postprocess.stage.ssao_blur" );
        this_t::init_shader( mslo, R"(
                    tex2d_t tx_ao ;
                    tex2d_t tx_normal ;
                    float_t normal_power ;
                    vec2_t axis ;
                    float_t blur_radius ;
                    float_t depth_threshold ;

                    void main()
                    {
                        vec2_t uv = in.tx ;
                        vec4_t center = rt_texture( tx_ao, uv ) ;
                        if( center.y < 0.0 )
                        {
                            out.color = center ;
                            return ;
                        }

                        vec2_t texel = vec2_t( 1.0, 1.0 ) / texture_dims( tx_ao ) ;
                        vec2_t lo = texel * 0.5 ;
                        vec2_t hi = vec2_t( 1.0, 1.0 ) - lo ;
                        vec4_t n = vec4_t( 0.0, 0.0, 0.0, 0.0 ) ;
                        if( normal_power > 0.0 ) n = rt_texture( tx_normal, uv ) ;
                        float_t value = center.x ;
                        float_t weight = 1.0 ;
                        float_t offset = 1.0 ;
                        for( int_t i = 0; i < 8; ++i )
                        {
                            if( offset <= blur_radius )
                            {
                                vec2_t delta = ( axis ' texel ) * offset ;
                                vec2_t uv_a = clamp( uv - delta, lo, hi ) ;
                                vec2_t uv_b = clamp( uv + delta, lo, hi ) ;
                                vec2_t a = rt_texture( tx_ao, uv_a ).xy ;
                                vec2_t b = rt_texture( tx_ao, uv_b ).xy ;

                                // Gaussian sigmas: half the radius in pixels and the depth threshold in view units.
                                float_t s = offset / blur_radius ;
                                float_t da = ( a.y - center.y ) / depth_threshold ;
                                float_t db = ( b.y - center.y ) / depth_threshold ;
                                float_t wa = exp( -2.0 * s * s - 0.5 * da * da ) ;
                                float_t wb = exp( -2.0 * s * s - 0.5 * db * db ) ;
                                // Reject creases even when both surfaces have the same depth.
                                if( n.w > 0.0 )
                                {
                                    // For unit normals, 1 - dot(n,m) equals half the squared distance.
                                    vec3_t normal = n.xyz * 2.0 - 1.0 ;
                                    vec4_t na = rt_texture( tx_normal, uv_a ) ;
                                    vec4_t nb = rt_texture( tx_normal, uv_b ) ;
                                    if( na.w > 0.0 )
                                        wa *= exp( normal_power * ( dot( normal, na.xyz * 2.0 - 1.0 ) - 1.0 ) ) ;
                                    if( nb.w > 0.0 )
                                        wb *= exp( normal_power * ( dot( normal, nb.xyz * 2.0 - 1.0 ) - 1.0 ) ) ;
                                }
                                if( a.y < 0.0 ) wa = 0.0 ;
                                if( b.y < 0.0 ) wb = 0.0 ;
                                value += a.x * wa + b.x * wb ;
                                weight += wa + wb ;
                            }
                            offset += 1.0 ;
                        }

                        // Keep the original depth for the vertical pass.
                        out.color = vec4_t( value / weight, center.y, 0.0, 1.0 ) ;
                    } )" );

        // The frontend queues both passes, so each needs its own source and axis.
        auto const add_pass = [ & ]( framebuffer_ptr_t source, vec2_t axis )
        {
            auto vars = motor::shared( motor::graphics::variable_set_t() );
            vars->texture_variable( "tx_ao" )->set( source->name() + ".0" );
            vars->data_variable< vec2_t >( "axis" )->set( axis );
            vars->texture_variable( "tx_normal" )->set( normals );
            vars->data_variable< float_t >( "normal_power" )->set( 0.0f );
            vars->data_variable< float_t >( "blur_radius" )->set( 4.0f );
            vars->data_variable< float_t >( "depth_threshold" )->set( 0.15f );
            mslo.add_variable_set( motor::move( vars ) );
        };
        add_pass( _mask, { 1.0f, 0.0f } );
        add_pass( _scratch, { 0.0f, 1.0f } );
        _blur = motor::shared( std::move( mslo ) );
    }

    void_t init_composite( motor::string_cref_t color ) noexcept
    {
        motor::graphics::msl_object_t mslo( "gfx.postprocess.stage.ssao_composite" );
        this_t::init_shader( mslo, R"(
                    tex2d_t tx_ao ;
                    tex2d_t tx_color ;
                    int_t ao_only ;

                    void main()
                    {
                        float_t visibility = rt_texture( tx_ao, in.tx ).r ;
                        vec4_t hdr = rt_texture( tx_color, in.tx ) ;
                        out.color = vec4_t( hdr.xyz * visibility, hdr.w ) ;
                        if( ao_only != 0 ) out.color = vec4_t( visibility, visibility, visibility, 1.0 ) ;
                    } )" );
        auto vars = motor::shared( motor::graphics::variable_set_t() );
        vars->texture_variable( "tx_ao" )->set( _mask->name() + ".0" );
        vars->texture_variable( "tx_color" )->set( color );
        vars->data_variable< int_t >( "ao_only" )->set( 0 );
        mslo.add_variable_set( motor::move( vars ) );
        _composite = motor::shared( std::move( mslo ) );
    }

    template < typename T >
    T const & input( char_cptr_t name ) const noexcept
    {
        using slot_t = motor::wire::input_slot< T >;
        return _brg->borrow_inputs().borrow_by_cast< slot_t >( name )->get_value();
    }

  public:

    void_t release( void_t ) noexcept
    {
        motor::release( motor::move( _prop_sheet ) );
        motor::release( motor::move( _brg ) );
        motor::release( motor::move( _msl ) );
        motor::release( motor::move( _blur ) );
        motor::release( motor::move( _composite ) );
        _mask = _scratch = nullptr;
    }

    void_t init_graphics( frontend_t fe ) noexcept
    {
        fe->configure< motor::graphics::msl_object_t >( _msl );
        fe->configure< motor::graphics::msl_object_t >( _blur );
        fe->configure< motor::graphics::msl_object_t >( _composite );
    }

    void_t release_graphics( frontend_t fe ) noexcept
    {
        fe->release< motor::graphics::msl_object_t >( _msl );
        fe->release< motor::graphics::msl_object_t >( _blur );
        fe->release< motor::graphics::msl_object_t >( _composite );
    }

    void_t render( frontend_t fe, framebuffer_ptr_t output ) noexcept
    {
        auto const draw = [ fe ]( shader_ptr_t shader, framebuffer_ptr_t target, size_t varset )
        {
            fe->use( target );
            motor::graphics::gen4::backend::render_detail det;
            det.varset = varset;
            fe->render( shader, det );
            fe->unuse( motor::graphics::gen4::backend::unuse_type::framebuffer );
        };

        _brg->pull_data();
        draw( _msl, _mask, 0 );

        int_t const radius = std::clamp( this_t::input< int_t >( "blur_radius" ), 0, 8 );
        if( radius > 0 )
        {
            float_t const threshold =
                std::max( 0.001f, this_t::input< float_t >( "depth_threshold" ) );
            float_t const power =
                this_t::input< int_t >( "normal_guided" ) != 0
                    ? std::clamp( this_t::input< float_t >( "normal_power" ), 0.0f, 64.0f )
                    : 0.0f;
            for( size_t i = 0; i < 2; ++i )
            {
                auto * vs = _blur->borrow_variable_set( i ).vs;
                vs->data_variable< float_t >( "blur_radius" )->set( float_t( radius ) );
                vs->data_variable< float_t >( "depth_threshold" )->set( threshold );
                vs->data_variable< float_t >( "normal_power" )->set( power );
                vs->texture_variable( "tx_normal" )
                    ->set( this_t::input< motor::graphics::texture_variable_data >( "tx_normal" ) );
                draw( _blur, i == 0 ? _scratch : _mask, i );
            }
        }

        auto * vs = _composite->borrow_variable_set( 0 ).vs;
        vs->data_variable< int_t >( "ao_only" )->set( this_t::input< int_t >( "ao_only" ) );
        vs->texture_variable( "tx_color" )
            ->set( this_t::input< motor::graphics::texture_variable_data >( "tx_color" ) );
        draw( _composite, output, 0 );
    }

    motor::gfx::postprocess_status_t check_status( frontend_t fe ) const noexcept
    {
        using status_t = motor::gfx::postprocess_status_t;
        using motor::gfx::detail::check_postprocess_shader;
        auto status = check_postprocess_shader( fe, _msl, "ssao" );
        if( _brg && this_t::input< int_t >( "blur_radius" ) > 0 )
            status =
                status_t::combine( status, check_postprocess_shader( fe, _blur, "ssao_blur" ) );
        return status_t::combine(
            status, check_postprocess_shader( fe, _composite, "ssao_composite" ) );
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
motor_typedef( ssao_stage );
} // namespace motor::gfx
