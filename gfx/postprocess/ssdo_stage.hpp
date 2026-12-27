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

#include <algorithm>

namespace motor::gfx
{
// Screen-space directional occlusion and one diffuse bounce from the HDR scene.
// The two intermediates are shared with SSAO. RGB holds indirect light, A occlusion
// (negative for invalid pixels). Filtering zero occlusion preserves the input exactly.
class ssdo_stage
{
    motor_this_typedefs( ssdo_stage );

    using framebuffer_ptr_t = motor::graphics::framebuffer_object_ptr_t;
    using frontend_t = motor::graphics::gen4::frontend_ptr_t;
    using shader_ptr_t = motor::graphics::msl_object_mtr_t;
    using vec2_t = motor::math::vec2f_t;
    using vec3_t = motor::math::vec3f_t;
    using vec4_t = motor::math::vec4f_t;
    using texture_t = motor::graphics::texture_variable_data;

    // Borrowed from the pipeline.
    framebuffer_ptr_t _mask = nullptr;
    framebuffer_ptr_t _scratch = nullptr;
    shader_ptr_t _msl = nullptr;
    shader_ptr_t _filter = nullptr;
    motor::graphics::wire_variable_input_bridge_mtr_t _brg = nullptr;
    motor::property::property_sheet_mtr_t _prop_sheet = nullptr;

  public:

    ssdo_stage( void_t ) noexcept = default;
    ssdo_stage( this_cref_t ) = delete;
    ssdo_stage( this_rref_t rhv ) noexcept
        : _mask( rhv._mask ), _scratch( rhv._scratch ), _msl( motor::move( rhv._msl ) ),
          _filter( motor::move( rhv._filter ) ), _brg( motor::move( rhv._brg ) ),
          _prop_sheet( motor::move( rhv._prop_sheet ) )
    {
    }

    ~ssdo_stage( void_t ) noexcept
    {
        this_t::release();
    }

    // Normals are encoded as N * 0.5 + 0.5 in view space, with zero alpha for missing data.
    // light_direction points towards the light in the same space. Radius is in view units.
    void_t init( motor::string_cref_t color, motor::string_cref_t depth,
        motor::string_cref_t normals, framebuffer_ptr_t const mask,
        framebuffer_ptr_t const scratch ) noexcept
    {
        _mask = mask;
        _scratch = scratch;
        motor::graphics::msl_object_t mslo( "gfx.postprocess.stage.ssdo" );
        this_t::init_shader( mslo, R"(
                    tex2d_t tx_color ;
                    tex2d_t tx_depth ;
                    tex2d_t tx_normal ;
                    vec2_t proj_scale ;
                    vec4_t proj_depth ;
                    vec3_t light_direction ;
                    float_t directionality ;
                    float_t radius ;
                    float_t bias ;
                    float_t strength ;
                    float_t bounce ;

                    void main()
                    {
                        vec2_t uv = in.tx ;
                        float_t depth = rt_texture( tx_depth, uv ).r ;
                        vec4_t encoded = rt_texture( tx_normal, uv ) ;
                        vec3_t n = encoded.xyz * 2.0 - 1.0 ;
                        if( depth >= 1.0 || encoded.w <= 0.0 || dot( n, n ) < 0.0001 ||
                            radius <= 0.0 || ( strength <= 0.0 && bounce <= 0.0 ) )
                        {
                            out.color = vec4_t( 0.0, 0.0, 0.0, -1.0 ) ;
                            return ;
                        }

                        vec3_t center = msl.ssdo.view_position( uv, depth, proj_scale, proj_depth ) ;
                        n = normalize( n ) ;
                        vec3_t ref_axis = vec3_t( 0.0, 0.0, 1.0 ) ;
                        if( abs( n.z ) > 0.99 ) ref_axis = vec3_t( 0.0, 1.0, 0.0 ) ;
                        vec3_t axis_x = normalize( msl.ssdo.cross_product( ref_axis, n ) ) ;
                        vec3_t axis_y = msl.ssdo.cross_product( n, axis_x ) ;

                        vec2_t texel = vec2_t( 1.0, 1.0 ) / texture_dims( tx_depth ) ;
                        vec2_t lo = texel * 0.5 ;
                        vec2_t hi = vec2_t( 1.0, 1.0 ) - lo ;
                        vec2_t pixel = floor( uv / texel ) ;
                        float_t phase = fract( 52.9829189 * fract( dot( pixel, vec2_t( 0.06711056, 0.00583715 ) ) ) ) ;
                        float_t angle = 6.2831853 * phase ;
                        vec2_t direction = vec2_t( cos( angle ), sin( angle ) ) ;
                        vec3_t light = light_direction / max( length( light_direction ), 0.00001 ) ;
                        float_t key = clamp( directionality, 0.0, 1.0 ) ;
                        float_t total = 0.0 ;
                        float_t blocked = 0.0 ;
                        vec3_t indirect = vec3_t( 0.0, 0.0, 0.0 ) ;

                        // Cosine-weighted hemisphere, independent strata for distance and angle.
                        float_t stratum = 0.015625 ;
                        for( int_t i = 0; i < 32; ++i )
                        {
                            vec3_t plane = axis_x * direction.x + axis_y * direction.y ;
                            vec3_t ray = plane * sqrt( stratum ) + n * sqrt( 1.0 - stratum ) ;
                            float_t radial = 0.05 + 0.95 * fract( 13.0 * stratum + phase ) ;
                            vec3_t probe = center + ray * ( radius * radial ) ;
                            direction = vec2_t( -0.737369 * direction.x - 0.675490 * direction.y,
                                0.675490 * direction.x - 0.737369 * direction.y ) ;
                            stratum += 0.03125 ;

                            // Integrate an ambient term and a broad cosine-power light lobe.
                            // Keep off-screen directions visible to avoid a dark screen border.
                            float_t lobe = max( dot( ray, light ), 0.0 ) ;
                            float_t lobe2 = lobe * lobe ;
                            float_t energy = 1.0 - key + key * 6.0 * lobe2 * lobe2 ;
                            total += energy ;

                            float_t w = proj_depth.z * probe.z + proj_depth.w ;
                            float_t z = proj_depth.x * probe.z + proj_depth.y ;
                            vec2_t point_uv = ( probe.xy ' proj_scale ) * ( 0.5 / max( w, 0.00001 ) ) + 0.5 ;
                            vec2_t tap = ( floor( clamp( point_uv, lo, hi ) / texel ) + 0.5 ) ' texel ;
                            float_t d = rt_texture( tx_depth, tap ).r ;
                            if( w > 0.00001 && abs( z ) <= w && d < 1.0 &&
                                point_uv.x >= 0.0 && point_uv.y >= 0.0 && point_uv.x < 1.0 && point_uv.y < 1.0 )
                            {
                                vec3_t p = msl.ssdo.view_position( tap, d, proj_scale, proj_depth ) ;
                                vec3_t delta = p - center ;
                                float_t dist = max( length( delta ), 0.00001 ) ;
                                float_t receive = dot( n, delta ) / dist ;
                                if( p.z > probe.z + max( bias, 0.0 ) * radius && receive > 0.0 && dist < radius )
                                {
                                    float_t falloff = 1.0 - dist / radius ;
                                    blocked += energy * falloff ;

                                    // Only mutually facing surfaces exchange diffuse light.
                                    vec4_t sender = rt_texture( tx_normal, tap ) ;
                                    vec3_t other = sender.xyz * 2.0 - 1.0 ;
                                    float_t emit = max( dot( other, -delta ) / dist, 0.0 ) ;
                                    if( sender.w > 0.0 && emit > 0.0 && bounce > 0.0 )
                                    {
                                        vec3_t radiance = rt_texture( tx_color, tap ).xyz ;
                                        indirect += radiance * ( receive * emit * falloff ) ;
                                    }
                                }
                            }
                        }

                        float_t occlusion = clamp( strength * blocked / max( total, 0.00001 ), 0.0, 1.0 ) ;
                        out.color = vec4_t( indirect * ( max( bounce, 0.0 ) / 32.0 ), occlusion ) ;
                    } )",
            R"(
            library ssdo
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
            } )" );

        auto vars = motor::shared( motor::graphics::variable_set_t() );
        vars->texture_variable( "tx_color" )->set( color );
        vars->texture_variable( "tx_depth" )->set( depth );
        vars->texture_variable( "tx_normal" )->set( normals );
        vars->data_variable< vec2_t >( "proj_scale" )->set( { 1.0f, 1.0f } );
        vars->data_variable< vec4_t >( "proj_depth" )->set( { -1.0f, 0.0f, 0.0f, 1.0f } );
        vars->data_variable< vec3_t >( "light_direction" )->set( { -0.8f, 0.6f, 0.0f } );
        vars->data_variable< float_t >( "directionality" )->set( 0.85f );
        vars->data_variable< float_t >( "radius" )->set( 1.3f );
        vars->data_variable< float_t >( "bias" )->set( 0.025f );
        vars->data_variable< float_t >( "strength" )->set( 2.2f );
        vars->data_variable< float_t >( "bounce" )->set( 1.2f );
        mslo.add_variable_set( motor::share( vars ) );
        _msl = motor::shared( std::move( mslo ) );
        _brg =
            motor::shared( motor::graphics::wire_variable_input_bridge_t( motor::move( vars ) ) );

        this_t::init_filter( color, depth, normals );

        auto & inputs = _brg->borrow_inputs();
        inputs.add( "blur_radius", motor::shared( motor::wire::input_slot< int_t >( 4 ) ) );
        inputs.add( "depth_threshold", motor::shared( motor::wire::is_float_t( 0.15f ) ) );
        inputs.add( "normal_power", motor::shared( motor::wire::is_float_t( 8.0f ) ) );
        inputs.add( "debug_view", motor::shared( motor::wire::input_slot< int_t >( 0 ) ) );

        _prop_sheet = motor::shared( motor::property::property_sheet_t() );
        auto const add = [ & ]< typename T >( char_cptr_t const name, T const low, T const high )
        {
            using slot_t = motor::wire::input_slot< T >;
            motor::property::add_is_property< T >( name, inputs.borrow( name ), *_prop_sheet );
            _prop_sheet->borrow_property< slot_t >( name )->set_min_max(
                motor::property::min_max< T >( low, high ) );
        };
        add( "directionality", 0.0f, 1.0f );
        add( "radius", 0.01f, 5.0f );
        add( "bias", 0.0f, 0.5f );
        add( "strength", 0.0f, 8.0f );
        add( "bounce", 0.0f, 4.0f );
        add( "depth_threshold", 0.001f, 1.0f );
        add( "normal_power", 0.0f, 64.0f );
        add( "blur_radius", int_t( 0 ), int_t( 8 ) );
        add( "debug_view", int_t( 0 ), int_t( 2 ) );
        motor::property::add_is_property< vec3_t >(
            "light_direction", inputs.borrow( "light_direction" ), *_prop_sheet );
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

    void_t init_filter( motor::string_cref_t color, motor::string_cref_t depth,
        motor::string_cref_t normals ) noexcept
    {
        motor::graphics::msl_object_t mslo( "gfx.postprocess.stage.ssdo_filter" );
        this_t::init_shader( mslo, R"(
                    tex2d_t tx_mask ;
                    tex2d_t tx_depth ;
                    tex2d_t tx_normal ;
                    tex2d_t tx_color ;
                    vec4_t proj_depth ;
                    vec2_t axis ;
                    float_t blur_radius ;
                    float_t depth_threshold ;
                    float_t normal_power ;
                    int_t debug_view ;

                    void main()
                    {
                        vec2_t uv = in.tx ;
                        vec4_t center = rt_texture( tx_mask, uv ) ;
                        vec4_t filtered = center ;
                        if( center.w >= 0.0 && blur_radius > 0.0 )
                        {
                            vec2_t texel = vec2_t( 1.0, 1.0 ) / texture_dims( tx_mask ) ;
                            vec2_t lo = texel * 0.5 ;
                            vec2_t hi = vec2_t( 1.0, 1.0 ) - lo ;
                            float_t z = msl.ssdo_filter.view_z( rt_texture( tx_depth, uv ).r, proj_depth ) ;
                            vec3_t n = rt_texture( tx_normal, uv ).xyz * 2.0 - 1.0 ;
                            float_t weight = 1.0 ;
                            float_t offset = -8.0 ;
                            for( int_t i = 0; i < 17; ++i )
                            {
                                if( offset != 0.0 && abs( offset ) <= blur_radius )
                                {
                                    vec2_t tap = clamp( uv + ( axis ' texel ) * offset, lo, hi ) ;
                                    vec4_t sample_light = rt_texture( tx_mask, tap ) ;
                                    if( sample_light.w >= 0.0 )
                                    {
                                        float_t other_z = msl.ssdo_filter.view_z( rt_texture( tx_depth, tap ).r, proj_depth ) ;
                                        vec3_t other = rt_texture( tx_normal, tap ).xyz * 2.0 - 1.0 ;
                                        float_t dz = ( z - other_z ) / depth_threshold ;
                                        float_t s = offset / blur_radius ;
                                        float_t crease = 1.0 - clamp( dot( n, other ), 0.0, 1.0 ) ;
                                        float_t w = exp( -2.0 * s * s - 0.5 * dz * dz - normal_power * crease ) ;
                                        filtered += sample_light * w ;
                                        weight += w ;
                                    }
                                }
                                offset += 1.0 ;
                            }
                            filtered = filtered / weight ;
                        }

                        // Horizontal pass writes only the mask. Composite after the vertical pass,
                        // or directly from the raw mask if filtering is disabled.
                        if( axis.x > 0.0 && blur_radius > 0.0 )
                        {
                            out.color = filtered ;
                            return ;
                        }
                        vec4_t hdr = rt_texture( tx_color, uv ) ;
                        float_t visibility = 1.0 - clamp( filtered.w, 0.0, 1.0 ) ;
                        vec3_t result = hdr.xyz * visibility + filtered.xyz ;
                        if( debug_view == 1 ) result = vec3_t( visibility, visibility, visibility ) ;
                        if( debug_view == 2 ) result = filtered.xyz ;
                        out.color = vec4_t( result, hdr.w ) ;
                    } )",
            R"(
            library ssdo_filter
            {
                float_t view_z( float_t d, vec4_t p )
                {
                    float_t ndc = d * 2.0 - 1.0 ;
                    return ( p.y - ndc * p.w ) / ( ndc * p.z - p.x ) ;
                }
            } )" );

        // Each queued pass needs its own variable set.
        auto const add_pass = [ & ]( framebuffer_ptr_t const source, vec2_t const & axis )
        {
            auto vars = motor::shared( motor::graphics::variable_set_t() );
            vars->texture_variable( "tx_mask" )->set( source->name() + ".0" );
            vars->texture_variable( "tx_color" )->set( color );
            vars->texture_variable( "tx_depth" )->set( depth );
            vars->texture_variable( "tx_normal" )->set( normals );
            vars->data_variable< vec2_t >( "axis" )->set( axis );
            vars->data_variable< vec4_t >( "proj_depth" )->set( { -1.0f, 0.0f, 0.0f, 1.0f } );
            vars->data_variable< float_t >( "normal_power" )->set( 8.0f );
            vars->data_variable< float_t >( "blur_radius" )->set( 4.0f );
            vars->data_variable< float_t >( "depth_threshold" )->set( 0.15f );
            vars->data_variable< int_t >( "debug_view" )->set( 0 );
            mslo.add_variable_set( motor::move( vars ) );
        };
        add_pass( _mask, { 1.0f, 0.0f } );
        add_pass( _scratch, { 0.0f, 1.0f } );
        _filter = motor::shared( std::move( mslo ) );
    }

    template < typename T >
    T const & input( char_cptr_t const name ) const noexcept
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
        motor::release( motor::move( _filter ) );
        _mask = _scratch = nullptr;
    }

    void_t init_graphics( frontend_t const fe ) noexcept
    {
        fe->configure< motor::graphics::msl_object_t >( _msl );
        fe->configure< motor::graphics::msl_object_t >( _filter );
    }

    void_t release_graphics( frontend_t const fe ) noexcept
    {
        fe->release< motor::graphics::msl_object_t >( _msl );
        fe->release< motor::graphics::msl_object_t >( _filter );
    }

    void_t render( frontend_t const fe, framebuffer_ptr_t const output ) noexcept
    {
        auto const draw =
            [ fe ]( shader_ptr_t const shader, framebuffer_ptr_t const target, size_t const varset )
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
        size_t const pass_count = radius > 0 ? 2 : 1;
        for( size_t i = 0; i < pass_count; ++i )
        {
            auto * const vs = _filter->borrow_variable_set( i ).vs;
            vs->texture_variable( "tx_color" )->set( this_t::input< texture_t >( "tx_color" ) );
            vs->texture_variable( "tx_depth" )->set( this_t::input< texture_t >( "tx_depth" ) );
            vs->texture_variable( "tx_normal" )->set( this_t::input< texture_t >( "tx_normal" ) );
            vs->data_variable< vec4_t >( "proj_depth" )
                ->set( this_t::input< vec4_t >( "proj_depth" ) );
            vs->data_variable< float_t >( "blur_radius" )->set( float_t( radius ) );
            vs->data_variable< float_t >( "depth_threshold" )
                ->set( std::max( 0.001f, this_t::input< float_t >( "depth_threshold" ) ) );
            vs->data_variable< float_t >( "normal_power" )
                ->set( std::clamp( this_t::input< float_t >( "normal_power" ), 0.0f, 64.0f ) );
            vs->data_variable< int_t >( "debug_view" )
                ->set( this_t::input< int_t >( "debug_view" ) );
            draw( _filter, i + 1 == pass_count ? output : _scratch, i );
        }
    }

    motor::gfx::postprocess_status_t check_status( frontend_t const fe ) const noexcept
    {
        using motor::gfx::detail::check_postprocess_shader;
        return motor::gfx::postprocess_status_t::combine(
            check_postprocess_shader( fe, _msl, "ssdo" ),
            check_postprocess_shader( fe, _filter, "ssdo_filter" ) );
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
motor_typedef( ssdo_stage );
} // namespace motor::gfx
