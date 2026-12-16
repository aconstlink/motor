// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "cgltf_module.h"
#include "../module_registry.hpp"

#include "../future_items.hpp"

#include <motor/gfx/camera/generic_camera.h>

#include <motor/scene/node/logic_leaf.h>
#include <motor/scene/node/logic_group.h>
#include <motor/scene/node/switch_group.h>
#include <motor/scene/component/name_component.hpp>
#include <motor/scene/component/trafo3d_component.h>
#include <motor/scene/component/camera_component.h>
#include <motor/scene/component/light_component.hpp>
#include <motor/scene/component/bounds_component.hpp>
#include <motor/scene/component/graphics/msl_component.h>
#include <motor/scene/component/graphics/msl_set_component.hpp>
#include <motor/scene/component/graphics/config_graphics_component.h>
#include <motor/scene/component/graphics/geometry_name_component.hpp>
#include <motor/scene/component/animation/animation_track.hpp>
#include <motor/scene/component/animation/animation_component.h>
#include <motor/scene/component/animation/animation_clip_node.hpp>
#include <motor/scene/component/material_info_component.hpp>

#include <motor/wire/kit/trafo3_composer.hpp>
#include <motor/wire/kit/time_node.hpp>
#include <motor/wire/slot/input_slot.h>

#include <motor/gfx/util/light.hpp>
#include <motor/gfx/util/bounding_volume.hpp>

#include <motor/graphics/buffer/vertex_buffer.hpp>
#include <motor/graphics/buffer/index_buffer.hpp>

#include <motor/geometry/mesh/flat_tri_mesh.h>
#include <motor/geometry/mesh/polygon_mesh.h>

#include <motor/std/hash_map>
#include <motor/io/database.h>
#include <motor/memory/malloc_guard.hpp>

#include <motor/collide/3d/aabb.hpp>

#include <motor/math/vector/vector3.hpp>
#include <motor/math/vector/vector4.hpp>
#include <motor/math/matrix/matrix4.hpp>
#include <motor/math/matrix/matrix3.hpp>
#include <motor/math/quaternion/quaternion4.hpp>
#include <motor/math/animation/keyframe_sequence.hpp>

#include <motor/core/document.hpp>

#include <nlohmann/json.hpp>

#include <cstdlib>

#define CGLTF_IMPLEMENTATION
#include <cgltf.h>

using namespace motor::format;

namespace cgltf_module_file
{

// converts cgltf_type -> motor type_struct
static motor::graphics::type_struct to_typestruct( cgltf_type const t ) noexcept
{
    switch( t )
    {
    case cgltf_type::cgltf_type_scalar:
        return motor::graphics::type_struct::vec1;
    case cgltf_type::cgltf_type_vec2:
        return motor::graphics::type_struct::vec2;
    case cgltf_type::cgltf_type_vec3:
        return motor::graphics::type_struct::vec3;
    case cgltf_type::cgltf_type_vec4:
        return motor::graphics::type_struct::vec4;
    case cgltf_type::cgltf_type_mat2:
        return motor::graphics::type_struct::mat2;
    case cgltf_type::cgltf_type_mat3:
        return motor::graphics::type_struct::mat3;
    case cgltf_type::cgltf_type_mat4:
        return motor::graphics::type_struct::mat4;
    default:
        break;
    }
    return motor::graphics::type_struct::undefined;
}

// converts cgltf_component_type -> motor graphics type
static motor::graphics::type to_type( cgltf_component_type const ct ) noexcept
{
    switch( ct )
    {
    case cgltf_component_type::cgltf_component_type_r_8: /* BYTE */
        return motor::graphics::type::tchar;
    case cgltf_component_type::cgltf_component_type_r_8u: /* UNSIGNED_BYTE */
        return motor::graphics::type::tuchar;
    case cgltf_component_type::cgltf_component_type_r_16: /* SHORT */
        return motor::graphics::type::tshort;
    case cgltf_component_type::cgltf_component_type_r_16u: /* UNSIGNED_SHORT */
        return motor::graphics::type::tushort;
    case cgltf_component_type::cgltf_component_type_r_32u: /* UNSIGNED_INT */
        return motor::graphics::type::tuint;
    case cgltf_component_type::cgltf_component_type_r_32f: /* FLOAT */
        return motor::graphics::type::tfloat;
    }
    return motor::graphics::type::undefined;
}

static motor::graphics::primitive_type to_primitive_type( cgltf_primitive_type const pt ) noexcept
{
    switch( pt )
    {
    case cgltf_primitive_type::cgltf_primitive_type_points:
        return motor::graphics::primitive_type::points;
    case cgltf_primitive_type::cgltf_primitive_type_lines:
        return motor::graphics::primitive_type::lines;
    case cgltf_primitive_type::cgltf_primitive_type_line_loop:
        return motor::graphics::primitive_type::undefined;
    case cgltf_primitive_type::cgltf_primitive_type_line_strip:
        return motor::graphics::primitive_type::undefined;
    case cgltf_primitive_type::cgltf_primitive_type_triangles:
        return motor::graphics::primitive_type::triangles;
    case cgltf_primitive_type::cgltf_primitive_type_triangle_strip:
        return motor::graphics::primitive_type::undefined;
    case cgltf_primitive_type::cgltf_primitive_type_triangle_fan:
        return motor::graphics::primitive_type::undefined;
    default:
        break;
    }
    return motor::graphics::primitive_type::undefined;
}

static size_t compute_msl_index( cgltf_data const * data, cgltf_material const * object ) noexcept
{
    if( object == nullptr ) return 0;
    return cgltf_material_index( data, object ) + 1;
}

#if maybe_obsolete
template < typename T >
struct animation_track_creator
{
};

template <>
struct animation_track_creator< motor::math::linear_bezier_spline< motor::math::quat4f_t > >
{
    motor_typedefs( motor::math::linear_bezier_spline< motor::math::quat4f_t >, spline );
    motor_typedefs( motor::math::keyframe_sequence< spline_t >, kfs );
    motor_typedefs( motor::scene::animation_track< spline_t >, animation_track );

    static animation_track_mtr_safe_t create( kfs_rref_t kfs ) noexcept
    {
        animation_track_t ani_track( std::move( kfs ) );

        return motor::shared( std::move( ani_track ) );
    }
};
#endif

template < typename T >
struct converter
{
    static float_t time( byte_ptr_t dptr ) noexcept
    {
        return *float_ptr_t( dptr );
    }

    static T value( byte_ptr_t dptr ) noexcept
    {
        return *( (T *)dptr );
    }
};

template <>
struct converter< motor::math::quat4f_t >
{
    static float_t time( byte_ptr_t dptr ) noexcept
    {
        return *float_ptr_t( dptr );
    }

    static motor::math::quat4f_t value( byte_ptr_t dptr ) noexcept
    {
        auto const v = *( (motor::math::vec4f_t *)dptr );
        return motor::math::quat4f_t( v );
    }
};

// at least save some lines of code
template < typename T >
struct keyframe_creator
{
    using kfs_t = T;
    using value_t = typename kfs_t::value_t;

    static kfs_t fill_kfs( size_t const num_elems, byte_ptr_t in_ptr, byte_ptr_t out_ptr,
        size_t const in_stride, size_t const out_stride, value_t previous = {} )
    {
        kfs_t ret;

        for( size_t e = 0; e < num_elems; ++e )
        {
            float_t const time_stamp = cgltf_module_file::converter< value_t >::time( in_ptr );
            in_ptr += in_stride;

            value_t value = cgltf_module_file::converter< value_t >::value( out_ptr );
            out_ptr += out_stride;

            if constexpr( std::is_same_v< value_t, motor::math::quat4f_t > )
            {
                // Lift the track continuously from the node's rest rotation, even when seeking.
                if( previous.dot( value ) < 0.0f ) value = value * -1.0f;
                previous = value;
            }

            ret.insert( { motor::math::time_ms_t( time_stamp * 1000.0f ), value_t( value ) } );
        }

        return ret;
    }
};

// @todo : this is for later, maybe a prototype for a
// msl shader generator.
struct material_creator
{
    motor_this_typedefs( material_creator );

    struct params
    {
    };

    static motor::string_t create_msl_shader( params const & p ) noexcept
    {
        motor::string_t ret;

        return ret;
    }
};

} // namespace cgltf_module_file

// *****************************************************************************************
void_t cgltf_module_register::register_module( motor::format::module_registry_mtr_t reg )
{
    reg->register_import_factory(
        { "gltf", "glb" }, motor::shared( cgltf_factory_t(), "cgltf_factory" ) );
    reg->register_export_factory(
        { "gltf", "glb" }, motor::shared( cgltf_factory_t(), "cgltf_factory" ) );
}

// *****************************************************************************************
motor::format::future_item_t cgltf_module::import_from( motor::io::location_cref_t loc,
    motor::io::database_mtr_t db, motor::format::module_registry_mtr_safe_t mod_reg ) noexcept
{
    return cgltf_module::import_from(
        loc, db, motor::shared( motor::property::property_sheet_t() ), motor::move( mod_reg ) );
}

// *****************************************************************************************
motor::format::future_item_t cgltf_module::import_from( motor::io::location_cref_t loc,
    motor::io::database_mtr_t db, motor::property::property_sheet_mtr_safe_t ps,
    motor::format::module_registry_mtr_safe_t mod_reg ) noexcept
{
    return std::async( std::launch::async, [ = ]( void_t ) mutable -> item_mtr_t
    {
        using _clock_t = std::chrono::high_resolution_clock;
        _clock_t::time_point tp_begin = _clock_t::now();

        motor::format::scene_item_t ret;

        motor::mtr_release_guard< motor::property::property_sheet_t > psr( ps );

        motor::string_t base_name = "";
        {
            auto * prop = psr->borrow_property< motor::string_t >( "base_name" );
            if( prop != nullptr )
            {
                base_name = prop->get();
                std::replace( base_name.begin(), base_name.end(), ' ', '_' );
            }
        }

        motor::string_t data_buffer;

        motor::io::database_t::cache_access_t ca = db->load( loc );
        auto const res = ca.wait_for_operation(
            [ & ]( char_cptr_t data, size_t const sib, motor::io::result const )
        { data_buffer = motor::string_t( data, sib ); } );

        if( !res )
        {
            motor::log::global_t::error( "[cgltf] : can not load location " + loc.as_string() );
            return motor::shared( motor::format::status_item_t( "error" ) );
        }

        cgltf_options options = {};
        cgltf_data * data = NULL;
        cgltf_result result =
            cgltf_parse( &options, data_buffer.data(), data_buffer.size(), &data );

        if( result != cgltf_result_success )
        {
            cgltf_free( data );
            motor::release( mod_reg );
            return motor::shared( motor::format::status_item_t( "[cgltf] : import failed." ) );
        }

        // before starting to create anything, load the buffers data
        // the following section loads the .bin files.
        {
            struct user_data
            {
                motor::io::location_cref_t loc;
                motor::io::database_mtr_t db;
            };

            user_data ud__ = { loc, db };

            using cgltf_read_funk_t =
                cgltf_result ( * )( const struct cgltf_memory_options * memory_options,
                    const struct cgltf_file_options * file_options, const char * path,
                    cgltf_size * size, void ** data );

            cgltf_read_funk_t read = []( const struct cgltf_memory_options * memory_options,
                                         const struct cgltf_file_options * file_options,
                                         const char * path, cgltf_size * size, void ** data )
            {
                user_data * ud = (user_data *)( file_options->user_data );

                auto const new_loc =
                    ud->loc.sub_location( -2 ) + motor::io::location_t::from_path( path );

                motor::io::database_t::cache_access_t ca = ud->db->load( new_loc );

                motor::string_t the_data;
                auto const res = ca.wait_for_operation(
                    [ & ]( char_cptr_t data, size_t const sib, motor::io::result const )
                { the_data = motor::string_t( data, sib ); } );

                if( !res )
                {
                    motor::log::global_t::error(
                        "[cgltf] : can not load location " + new_loc.as_string() );
                    return cgltf_result_file_not_found;
                }

                *size = the_data.size();
                *data = cgltf_default_alloc( nullptr, *size );

                std::memcpy( *data, the_data.data(), *size );

                return cgltf_result_success;
            };

            cgltf_options opts = {};
            cgltf_file_options fro = {};
            fro.read = cgltf_read_funk_t( read );
            fro.user_data = &ud__;
            opts.file = std::move( fro );

            auto const path = motor::filesystem::absolute( loc.as_path() );
            auto const lres = cgltf_load_buffers( &opts, data, (const char *)path.c_str() );
            if( lres != cgltf_result_success )
            {
                cgltf_free( data );
                motor::release( mod_reg );
                return motor::shared( motor::format::status_item_t( "[cgltf] : import failed." ) );
            }
        }

        // going through the files' data
        {
            // this is 1:1 aligned with the cgltf lights
            motor::vector< motor::gfx::light_mtr_t > lights;

            // extension
            {
                for( size_t ex_idx = 0; ex_idx < data->extensions_used_count; ++ex_idx )
                {
                    char const * const ext_name = data->extensions_used[ ex_idx ];
                    motor::log::global::status< 2048 >( "[gltf] : Extension used %s", ext_name );
                }
            }

            // KHR_lights_punctual
            // cgltf unwraps it immediately
            {
                for( size_t lidx = 0; lidx < data->lights_count; ++lidx )
                {
                    auto & light = data->lights[ lidx ];

                    switch( light.type )
                    {
                    case cgltf_light_type::cgltf_light_type_directional: //
                    {
                        float_t const intensity = light.intensity;
                        motor::math::vec3f_t const color( light.color );
                        motor::gfx::directional_light dl(
                            intensity, color, motor::math::vec3f_t( 0.0f, 0.0f, -1.0f ) );

                        motor::gfx::light_mtr_safe_t gfx_light = motor::shared( std::move( dl ) );
                        lights.emplace_back( motor::move( gfx_light ) );
                    }
                    break;
                    case cgltf_light_type::cgltf_light_type_point: //
                    {
                        float_t const intensity = light.intensity;
                        motor::math::vec3f_t const color( light.color );
                        motor::math::vec3f_t const pos;
                        float_t const radius = light.range;

                        motor::gfx::point_light pl(
                            intensity, color, motor::math::vec3f_t( 0.0f, 0.0f, 0.0f ), radius );

                        motor::gfx::light_mtr_safe_t gfx_light = motor::shared( std::move( pl ) );
                        lights.emplace_back( motor::move( gfx_light ) );
                    }
                    break;
                    case cgltf_light_type::cgltf_light_type_spot:
                        motor::log::global::status< 2048 >( "[gltf] : spot light not supported." );
                        lights.emplace_back( nullptr );
                        break;
                    }
                }
            }

            using geo_item_t =
                std::pair< motor::collide::aabb3f_t, motor::graphics::geometry_object_mtr_t >;
            using geos_t = motor::vector< motor::vector< geo_item_t > >;

            // geos[cgltf_mesh_id] = vector( primitive geometry )
            geos_t geos( data->meshes_count );

            // hadle meshes
            // @note per mesh, there are multiple primitives.
            // each primitive is associated with a geometry, msl, shader and more
            {
                for( size_t midx = 0; midx < data->meshes_count; ++midx )
                {
                    auto const & cgltf_mesh = data->meshes[ midx ];
                    geos[ midx ].resize( data->meshes[ midx ].primitives_count );

                    for( size_t pidx = 0; pidx < cgltf_mesh.primitives_count; ++pidx )
                    {
                        auto const & p = cgltf_mesh.primitives[ pidx ];

                        motor::graphics::vertex_buffer_t vb;
                        motor::graphics::index_buffer_t ib;

                        auto const pt = cgltf_module_file::to_primitive_type( p.type );
                        size_t num_verts_render = 0;

                        // according to the spec, this must be the same for
                        // every attribute.
                        // 1. If no indices are present, this is
                        // the number of vertices to be rendered.
                        // 2. If indecies are present, this is the
                        // max index value.
                        auto const num_vertices = p.attributes[ 0 ].data->count;
                        num_verts_render = num_vertices;

                        // iterate first time for vertex buffer layout
                        for( size_t aidx = 0; aidx < p.attributes_count; ++aidx )
                        {
                            auto const & a = p.attributes[ aidx ];

                            switch( a.type )
                            {
                            case cgltf_attribute_type::cgltf_attribute_type_position:
                                // index of attribute
                                // POSITION(0), NORMAL(0), TEXTCOORD_0(0), ...
                                a.index;
                                // goes to accessor
                                a.data;

                                vb.add_layout_element( motor::graphics::vertex_attribute::position,
                                    motor::graphics::type::tfloat,
                                    motor::graphics::type_struct::vec3 );
                                break;
                            case cgltf_attribute_type::cgltf_attribute_type_normal:
                                vb.add_layout_element( motor::graphics::vertex_attribute::normal,
                                    motor::graphics::type::tfloat,
                                    motor::graphics::type_struct::vec3 );
                                break;
                            case cgltf_attribute_type::cgltf_attribute_type_tangent:
                                break;
                            case cgltf_attribute_type::cgltf_attribute_type_texcoord:
                                vb.add_layout_element(
                                    motor::graphics::texcoord_vertex_attribute_by( a.index ),
                                    cgltf_module_file::to_type( a.data->component_type ),
                                    motor::graphics::type_struct::vec2 );
                                break;
                            case cgltf_attribute_type::cgltf_attribute_type_color:

                                vb.add_layout_element(
                                    motor::graphics::color_vertex_attribute_by( a.index ),
                                    cgltf_module_file::to_type( a.data->component_type ),
                                    cgltf_module_file::to_typestruct( a.data->type ) );
                                break;
                            case cgltf_attribute_type::cgltf_attribute_type_joints:
                                break;
                            case cgltf_attribute_type::cgltf_attribute_type_weights:
                                break;
                            case cgltf_attribute_type::cgltf_attribute_type_custom:
                                break;
                            default:
                                break;
                            }
                        }

                        vb.resize( num_vertices );

                        motor::collide::aabb3f_t box;

                        // iterate a second time for vertex data
                        {
                            // this offset shifts the starting point of
                            // a write operation in the newly created vb.
                            // it is incremented each time an attribute is written.
                            size_t vb_offset_sib = 0;

                            size_t const vertex_sib = vb.get_layout_sib();
                            for( size_t aidx = 0; aidx < p.attributes_count; ++aidx )
                            {
                                // a : attribute
                                // a.data : accessor
                                auto const & a = p.attributes[ aidx ];

                                switch( a.type )
                                {
                                case cgltf_attribute_type::cgltf_attribute_type_position: {
                                    size_t const bo = a.data->offset;
                                    size_t const cnt = a.data->count;
                                    size_t const str = a.data->stride;

                                    auto const & ac = *a.data;
                                    auto const & bv = *ac.buffer_view;
                                    auto const & bf = *bv.buffer;

                                    // write position by position in the interleaved vb
                                    vb.update< byte_t >(
                                        [ & ]( byte_ptr_t wt_buf, size_t const /*ne*/ )
                                    {
                                        size_t const wrt_vertex_sib = vb.get_layout_sib();

                                        size_t const rd_offset = bv.offset + ac.offset;
                                        byte_t * rd_buf =
                                            reinterpret_cast< byte_ptr_t >( bf.data ) + rd_offset;

                                        wt_buf += vb_offset_sib;

                                        for( size_t i = 0; i < num_vertices; ++i )
                                        {
                                            std::memcpy(
                                                wt_buf, rd_buf, sizeof( motor::math::vec3f_t ) );

                                            auto v3 = (motor::math::vec3f_t *)( wt_buf );
                                            v3->z( v3->z() );

                                            box.compare_and_exchange( *v3 );

                                            wt_buf += vertex_sib;

                                            // cgftf.h says, if bv.stride == 0, it is
                                            // automatically determined by the accessor.
                                            // So lets use that one.
                                            rd_buf += bv.stride == 0 ? ac.stride : bv.stride;
                                        }
                                    } );

                                    // according to spec, this is always a vec3f
                                    vb_offset_sib += sizeof( motor::math::vec3f_t );
                                }
                                break;
                                case cgltf_attribute_type::cgltf_attribute_type_normal: {
                                    size_t const bo = a.data->offset;
                                    size_t const cnt = a.data->count;
                                    size_t const str = a.data->stride;

                                    auto const & ac = *a.data;
                                    auto const & bv = *ac.buffer_view;
                                    auto const & bf = *bv.buffer;

                                    // write normal by normal in the interleaved vb
                                    vb.update< byte_t >(
                                        [ & ]( byte_ptr_t wt_buf, size_t const /*ne*/ )
                                    {
                                        size_t const wrt_vertex_sib = vb.get_layout_sib();

                                        size_t const rd_offset = bv.offset + ac.offset;
                                        byte_t * rd_buf =
                                            reinterpret_cast< byte_ptr_t >( bf.data ) + rd_offset;

                                        wt_buf += vb_offset_sib;

                                        for( size_t i = 0; i < num_vertices; ++i )
                                        {
                                            std::memcpy(
                                                wt_buf, rd_buf, sizeof( motor::math::vec3f_t ) );
                                            wt_buf += vertex_sib;
                                            // cgftf.h says, if bv.stride == 0, it is
                                            // automatically determined by the accessor.
                                            // So lets use that one.
                                            rd_buf += bv.stride == 0 ? ac.stride : bv.stride;
                                        }
                                    } );

                                    // according to spec, this is always a vec3f
                                    vb_offset_sib += sizeof( motor::math::vec3f_t );
                                }
                                break;
                                case cgltf_attribute_type::cgltf_attribute_type_tangent:
                                    break;
                                case cgltf_attribute_type::cgltf_attribute_type_texcoord: {
                                    size_t const bo = a.data->offset;
                                    size_t const cnt = a.data->count;
                                    size_t const str = a.data->stride;

                                    auto const & ac = *a.data;
                                    auto const & bv = *ac.buffer_view;
                                    auto const & bf = *bv.buffer;

                                    // write texcoord by texcoord in the interleaved vb
                                    vb.update< byte_t >(
                                        [ & ]( byte_ptr_t wt_buf, size_t const /*ne*/ )
                                    {
                                        size_t const wrt_vertex_sib = vb.get_layout_sib();

                                        size_t const rd_offset = bv.offset + ac.offset;
                                        byte_t * rd_buf =
                                            reinterpret_cast< byte_ptr_t >( bf.data ) + rd_offset;

                                        wt_buf += vb_offset_sib;
                                        size_t const elem_sib =
                                            cgltf_calc_size( a.data->type, a.data->component_type );

                                        for( size_t i = 0; i < num_vertices; ++i )
                                        {
                                            std::memcpy( wt_buf, rd_buf, elem_sib );
                                            wt_buf += vertex_sib;
                                            // cgftf.h says, if bv.stride == 0, it is
                                            // automatically determined by the accessor.
                                            // So lets use that one.
                                            rd_buf += bv.stride == 0 ? ac.stride : bv.stride;
                                        }
                                    } );

                                    vb_offset_sib +=
                                        cgltf_calc_size( a.data->type, a.data->component_type );
                                }
                                break;
                                case cgltf_attribute_type::cgltf_attribute_type_color:
                                    break;
                                case cgltf_attribute_type::cgltf_attribute_type_joints:
                                    break;
                                case cgltf_attribute_type::cgltf_attribute_type_weights:
                                    break;
                                case cgltf_attribute_type::cgltf_attribute_type_custom:
                                    break;
                                default:
                                    break;
                                }
                            }
                        }

                        // has index buffer
                        if( p.indices != nullptr && p.indices->buffer_view != nullptr &&
                            p.indices->buffer_view->buffer != nullptr )
                        {
                            auto const & ac = *p.indices;
                            auto const & bv = *ac.buffer_view;
                            auto const & bf = *bv.buffer;

                            num_verts_render = ac.count;

                            cgltf_module_file::to_type( ac.component_type );

                            ib.set_layout_element( motor::graphics::type::tuint );
                            ib.resize( num_verts_render )
                                .update< uint_t >( [ & ]( uint_ptr_t wt_buf, size_t const /*ne*/ )
                            {
                                size_t const wrt_index_sib = ib.get_element_sib();

                                size_t const rd_offset = bv.offset + ac.offset;
                                byte_t * rd_buf =
                                    reinterpret_cast< byte_ptr_t >( bf.data ) + rd_offset;

                                size_t const elem_sib =
                                    cgltf_calc_size( ac.type, ac.component_type );

                                for( size_t i = 0; i < num_verts_render; ++i )
                                {
                                    // byte_t bytes[ 4 ] = { 0, 0, 0, 0 };
                                    uint_t bytes = 0;
                                    std::memcpy( &bytes, rd_buf, elem_sib );

                                    *wt_buf = uint_t( bytes );
                                    ++wt_buf;

                                    // cgftf.h says, if bv.stride == 0, it is
                                    // automatically determined by the accessor. So lets
                                    // use that one.
                                    rd_buf += bv.stride == 0 ? ac.stride : bv.stride;
                                }
                            } );
                        }

                        motor::string_t geo_name = base_name + ".";
                        if( cgltf_mesh.name != nullptr )
                            geo_name += motor::string_t( cgltf_mesh.name );
                        else
                            geo_name += "geo";

                        geo_name += "." + motor::to_string( pidx );

                        {
                            motor::graphics::geometry_object_t geo(
                                geo_name, pt, std::move( vb ), std::move( ib ) );
                            geos[ midx ][ pidx ] =
                                ( std::make_pair( box, motor::shared( std::move( geo ) ) ) );
                        }

                    } // primitives
                } // mesh
            }

            using msls_t = motor::vector< motor::graphics::msl_object_mtr_t >;

            // msls[0] = default msl
            // msls[cgltf material id + 1] = msl
            msls_t msls( data->materials_count + 1, nullptr );
            ret.materials.resize( data->materials_count );

            // make materials
            {
                // start with a default material
                // we store it at position
                {
                    motor::string_t const mat_name = base_name + ".default.material";
                    motor::graphics::msl_object_t mslo( mat_name );

                    {
                        motor::string_t shd = "config " + mat_name;
                        shd +=
                            R"(
                            {
                                vertex_shader
                                {
                                    mat4_t proj : projection ;
                                    mat4_t view : view ;
                                    mat4_t world : world ;

                                    in vec3_t pos : position ;
                                    in vec3_t nrm : normal ;
                                    //in vec2_t tx : texcoord ;

                                    out vec4_t pos : position ;
                                    out vec2_t tx : texcoord ; 

                                    void main()
                                    {
                                        vec3_t pos = in.pos ;
                                        //pos.xyz = pos.xyz;
                                        //out.tx = in.tx ;
                                        out.pos = proj * view * world * vec4_t( pos, 1.0 ) ;
                                    }
                                }

                                pixel_shader
                                {
                                    vec4_t base_color ;

                                    in vec2_t tx : texcoord ;

                                    out vec4_t color : color0 ;

                                    void main()
                                    {
                                        out.color = base_color ;
                                        out.color = vec4_t(1.0,1.0,1.0,1.0) ;
                                    }
                                }
                            })";

                        mslo.add( motor::graphics::msl_api_type::msl_4_0, shd );
                        msls[ 0 ] = motor::shared( std::move( mslo ) );
                    }
                }

                // use this for shader generation
                {
                    cgltf_module_file::material_creator::params p;
                    // fill p
                    auto shader = cgltf_module_file::material_creator::create_msl_shader( p );
                }

                for( size_t midx = 0; midx < data->materials_count; ++midx )
                {
                    auto const & cgltf_mat = data->materials[ midx ];

                    motor::string_t const mat_name = base_name + "." +
                                                     motor::string_t( cgltf_mat.name ) + "." +
                                                     motor::to_string( midx );

                    motor::graphics::msl_object_t mslo( mat_name );

                    {
                        motor::format::scene_item::material_item mi;
                        mi.name = motor::string_t( cgltf_mat.name );
                        if( cgltf_mat.has_pbr_metallic_roughness )
                        {
                            auto & c = cgltf_mat.pbr_metallic_roughness.base_color_factor;
                            mi.base_color = motor::math::vec4f_t( c[ 0 ], c[ 1 ], c[ 2 ], c[ 3 ] );
                        }
                        else
                        {
                            mi.base_color = motor::math::vec4f_t( 1.0f );
                        }

                        ret.materials[ midx ] = std::move( mi );
                    }

                    {
                        motor::string_t shd = "config " + mat_name;
                        shd +=
                            R"(
                            {
                                vertex_shader
                                {
                                    mat4_t proj : projection ;
                                    mat4_t view : view ;
                                    mat4_t world : world ;

                                    in vec3_t pos : position ;
                                    in vec3_t nrm : normal ;

                                    out vec4_t pos : position ;

                                    void main()
                                    {
                                        out.pos = proj * view * world * vec4_t( in.pos, 1.0 ) ;
                                    }
                                }

                                pixel_shader
                                {
                                    vec4_t base_color ;

                                    out vec4_t color : color0 ;

                                    void main()
                                    {
                                        out.color = base_color ;
                                    }
                                }
                            })";

                        mslo.add( motor::graphics::msl_api_type::msl_4_0, shd );
                        msls[ midx + 1 ] = motor::shared( std::move( mslo ) );
                    }
                } // for each cglf materials
            }

            using node_to_idx_map_t = motor::hash_map< cgltf_node const *, size_t >;
            node_to_idx_map_t nti_map;

            // maps a gltf node idx to a motor scene node
            using node_node_vec_t = motor::vector< motor::scene::logic_group_mtr_t >;
            node_node_vec_t nn_vec( data->nodes_count, nullptr );

            // # : fill vectors with nodes
            // no hierarchy is build here. This section just checks the nodes and
            // creates motor node objects.
            // @note components are still handeled here. if a node has a camera/mesh/etc.
            // attached, a corresponding motor component is created here and is attached.
            // The next section handles building up groups. At the moment, I couldn't
            // figure out is a camera tagged gltf node can have children. So the current
            // setup works, if a camera had children.
            {
                for( size_t ni = 0; ni < data->nodes_count; ++ni )
                {
                    auto const & gltf_node = data->nodes[ ni ];
                    auto motor_node = motor::shared( motor::scene::logic_group_t() );

                    nti_map[ &gltf_node ] = ni;

                    // attach name
                    {
                        motor::string_t const node_name = gltf_node.name == nullptr
                                                              ? "node " + motor::to_string( ni )
                                                              : gltf_node.name;

                        motor_node->add_component(
                            motor::shared( motor::scene::name_component_t( node_name ) ) );
                    }

                    // check transformation
                    // make parent trafo3d_node decorator
                    // if a node has a transformation, remember in the
                    // nt_vec array. When building the group hierarchy,
                    // we can check the nt_vec array and determine if
                    // we need to attach the transformation decorator
                    // of the group node. See next section.
                    {
                        bool_t attach = gltf_node.has_matrix || gltf_node.has_scale ||
                                        gltf_node.has_rotation || gltf_node.has_translation;

                        motor::math::m3d::trafof_t trafo;

                        if( gltf_node.has_matrix )
                        {
                            // colum major
                            auto const & glm = gltf_node.matrix;

                            motor::math::vec4f_t const col0(
                                glm[ 0 ], glm[ 1 ], glm[ 2 ], glm[ 3 ] );
                            motor::math::vec4f_t const col1(
                                glm[ 4 ], glm[ 5 ], glm[ 6 ], glm[ 7 ] );
                            motor::math::vec4f_t const col2(
                                glm[ 8 ], glm[ 9 ], glm[ 10 ], glm[ 11 ] );
                            motor::math::vec4f_t const col3(
                                glm[ 12 ], glm[ 13 ], glm[ 14 ], glm[ 15 ] );

                            motor::math::mat4f_t mat;

                            mat.set_column( 0, col0 );
                            mat.set_column( 1, col1 );
                            mat.set_column( 2, col2 );
                            mat.set_column( 3, col3 );

                            // thoughts:
                            // in a TRS matrix, ths RS matrix should look like this
                            // a b * sx 0  = asx bsy
                            // c d   0  sy   csx dsy
                            // so decomposing requires the length of the column vectors
                            // asx = a * sx
                            // csx   c
                            // so computing the length of the [ac]^T column vector should
                            // result in the sx scaling value.
                            // so to be the rotation matrix R, we need to divide the
                            // column vectors by the length. I would like to store not the
                            // matrix, but the particular parameters for translation,
                            // scaling and roation(quaternion)

                            // has [sx, sy, sz]^T

                            // fortunately, the trafo3 class already does all of this!
                            trafo.set_transformation( mat );
                        }
                        else // has no matrix
                        {
                            if( gltf_node.has_scale )
                            {
                                trafo.set_scale(
                                    motor::math::vec3f_t::from_array( gltf_node.scale ) );
                            }

                            if( gltf_node.has_rotation )
                            {
                                auto const & q__ = gltf_node.rotation;

                                // #1 in this engine, z is going into the screen.
                                //      gltf defines is out of the sceen.
                                // #2 I think, the engines' rotation direction is CW.
                                //      so we have to negate.
                                motor::math::quat4f_t const q(
                                    q__[ 3 ], q__[ 0 ], q__[ 1 ], q__[ 2 ] );

                                // trafo.rotate_by_matrix_fl( q.to_matrix() );
                                trafo.rotate_by_quaternion_fl( q );
                            }

                            if( gltf_node.has_translation )
                            {
                                motor::math::m3d::trafof_t t;
                                t.set_translation(
                                    motor::math::vec3f_t::from_array( gltf_node.translation ) );

                                trafo = t * trafo;
                            }
                        }

                        if( attach )
                        {
                            motor::scene::trafo3d_component_t tc( std::move( trafo ) );
                            motor_node->add_component( motor::shared( std::move( tc ) ) );
                        }
                    } // transformation

                    // attach meshes to this node.
                    if( gltf_node.mesh != nullptr )
                    {
                        auto const * gltf_mesh = gltf_node.mesh;

                        for( size_t pidx = 0; pidx < gltf_mesh->primitives_count; ++pidx )
                        {
                            cgltf_primitive & prim = gltf_mesh->primitives[ pidx ];
                            size_t const mid =
                                cgltf_module_file::compute_msl_index( data, prim.material );

                            auto [ box, geo ] = geos[ cgltf_mesh_index( data, gltf_mesh ) ][ pidx ];

                            motor::graphics::msl_object_mtr_t msl = msls[ mid ];

                            size_t const geo_link_idx = msl->link_geometry( geo->name() );

                            motor::scene::leaf_t render_node;

                            // add name compoent
                            {
                                motor::string_t const name =
                                    gltf_mesh->name != nullptr ? motor::string_t( gltf_mesh->name )
                                                               : "";

                                motor::scene::name_component_t nc( name );
                                render_node.add_component( motor::shared( std::move( nc ) ) );
                            }

                            // add geometry name component
                            {
                                auto comp = motor::scene::geometry_name_component_t( geo->name() );
                                render_node.add_component( motor::shared( std::move( comp ) ) );
                            }

                            // add msl compoent
                            {
                                auto comp = motor::scene::msl_component_t(
                                    motor::share( msl ), geo_link_idx, geo_link_idx );

                                // do default inputs
                                if( prim.material != nullptr )
                                {
                                    auto const mat_name =
                                        prim.material->name != nullptr
                                            ? motor::string_t( prim.material->name )
                                            : "";
                                    auto mat_comp =
                                        motor::scene::material_info_component_t( mat_name );

                                    using vec4_is_t =
                                        motor::wire::input_slot< motor::math::vec4f_t >;

                                    using vec4_os_t =
                                        motor::wire::output_slot< motor::math::vec4f_t >;

                                    auto const mat_idx =
                                        cgltf_material_index( data, prim.material );

                                    // not sure if we need this any longer.
                                    // use the material_info_component instead!
                                    comp.borrow_shader_inputs().borrow_or_add( "base_color",
                                        motor::shared(
                                            vec4_is_t( ret.materials[ mat_idx ].base_color ) ) );

                                    mat_comp.borrow_var_set()
                                        ->data_variable< motor::math::vec4f_t >( "base_color" )
                                        ->set( ret.materials[ mat_idx ].base_color );

                                    // propagate variables from the variable set
                                    // as output slots in the bridge.
                                    mat_comp.update_bridge();

                                    render_node.add_component(
                                        motor::shared( std::move( mat_comp ) ) );
                                }

                                auto set_comp = motor::scene::msl_set_component_t(
                                    0, motor::shared( std::move( comp ) ) );

                                render_node.add_component( motor::shared( std::move( set_comp ) ) );
                            }

                            // bounding volume comp
                            {
                                motor::scene::bounds_component_t comp( box );
                                render_node.add_component( motor::shared( std::move( comp ) ) );
                            }
#if 1
                            // add msl configuration comp
                            {
                                auto comp = motor::scene::config_graphics_component_t();
                                // comp.set_msl( motor::share( msl ) );
                                comp.set_geo( motor::share( geo ) );
                                render_node.add_component( motor::shared( std::move( comp ) ) );
                            }
#endif

                            motor_node->add_child( motor::shared( std::move( render_node ) ) );
                        }
                    }

                    // check camera
                    if( gltf_node.camera != nullptr )
                    {
                        auto const & gltf_cam = *gltf_node.camera;

                        // make child camera node
                        // attach to current group
                        // motor_node->add_child( /*camera_node*/) ;

                        motor::gfx::generic_camera cam;

                        switch( gltf_cam.type )
                        {
                        case cgltf_camera_type::cgltf_camera_type_perspective: //
                        {

                            float_t w = 1000.0f;
                            float_t h = 1000.0f;
                            float_t f = 1000.0f;

                            float_t const n = gltf_cam.data.perspective.znear;
                            float_t const fov = gltf_cam.data.perspective.yfov;

                            if( gltf_cam.data.perspective.has_aspect_ratio )
                            {
                                w = h * gltf_cam.data.perspective.aspect_ratio;
                            }

                            if( gltf_cam.data.perspective.has_zfar )
                            {
                                f = gltf_cam.data.perspective.zfar;
                            }

                            cam.make_perspective_fov( w, h, fov, n, f );

                            // cam.make_perspective_fov();
                            break;
                        }
                        case cgltf_camera_type::cgltf_camera_type_orthographic: //
                        {
                            float_t const w = gltf_cam.data.orthographic.xmag * 2.0f;
                            float_t const h = gltf_cam.data.orthographic.ymag * 2.0f;
                            float_t const n = gltf_cam.data.orthographic.znear;
                            float_t const f = gltf_cam.data.orthographic.zfar;

                            cam.make_orthographic( w, h, n, f );
                            break;
                        }
                        default:
                            break;
                        }

                        // handle camera component
                        {
                            auto cam_comp = motor::scene::camera_component_t(
                                motor::shared( std::move( cam ) ) );
                            motor_node->add_component( motor::shared( std::move( cam_comp ) ) );
                        }

                        // add node and camera to cameras
                        {
                            motor::format::scene_item::camera_item ci;
                            ci.camera_name =
                                motor::string_t( gltf_cam.name != nullptr ? gltf_cam.name : "" );

                            ci.node = motor::share( motor_node );
                            ci.cam =
                                motor_node->borrow_component< motor::scene::camera_component_t >()
                                    ->get_camera();
                            ret.cameras.emplace_back( std::move( ci ) );
                        }
                    }

                    // handle motor gltf export extras
                    if( gltf_node.extras.data != nullptr )
                    {
                        using json = nlohmann::json;

                        json extras = json::parse( gltf_node.extras.data );
                        auto const type_iter = extras.find( "motor.type" );
                        if( type_iter != extras.end() && *type_iter == "camera_shot" )
                        {
                            motor::format::scene_item::camera_sequence_item csi;

                            size_t order = 0;

                            // seq order
                            {
                                auto const iter = extras.find( "motor.seq_order" );
                                if( iter != extras.end() ) order = size_t( *iter );
                            }

                            // seq start
                            {
                                auto const iter = extras.find( "motor.seq_start" );
                                if( iter != extras.end() )
                                    csi.start =
                                        motor::math::time_ms_t( float_t( *iter ) * 1000.0f );
                            }

                            // seq end
                            {
                                auto const iter = extras.find( "motor.seq_end" );
                                if( iter != extras.end() )
                                    csi.end = motor::math::time_ms_t( float_t( *iter ) * 1000.0f );
                            }

                            // name of the node the camera is attached to
                            {
                                auto const iter = extras.find( "motor.camera" );
                                if( iter != extras.end() ) csi.node_name = motor::string_t( *iter );
                            }

                            if( ret.camera_sequence.size() <= order )
                            {
                                ret.camera_sequence.resize( order + 1 );
                            }

                            ret.camera_sequence[ order ] = std::move( csi );
                        }
                    }

                    nn_vec[ ni ] = motor::move( motor_node );
                }
            }

            // post process camera sequence
            // and lookup the cameras
            {
                for( auto & csi : ret.camera_sequence )
                {
                    for( auto * n : nn_vec )
                    {
                        auto * comp = n->borrow_component< motor::scene::name_component_t >();
                        if( comp != nullptr && comp->get_name() == csi.node_name )
                        {
                            auto * cam_comp =
                                n->borrow_component< motor::scene::camera_component_t >();

                            if( cam_comp != nullptr )
                            {
                                csi.cam = cam_comp->get_camera();
                            }
                            else
                            {
                                motor::log::global_t::error(
                                    "[gltf_module] : node has no camera component" );
                            }
                            break;
                        }
                    }
                }
            }

            // add light component and lights
            {
                for( size_t i = 0; i < nn_vec.size(); ++i )
                {
                    auto * node = nn_vec[ i ];
                    auto const & gltf_node = data->nodes[ i ];

                    if( gltf_node.light == nullptr ) continue;

                    auto const lidx = cgltf_light_index( data, gltf_node.light );

                    auto light = lights[ lidx ];

                    {
                        auto check_for_cast_shadow = [ light ]( char const * data )
                        {
                            if( !data ) return false;

                            using json = nlohmann::json;

                            json extras = json::parse( data );
                            auto const type_iter = extras.find( "motor.cast_shadow" );
                            if( type_iter != extras.end() )
                            {
                                bool_t const do_cast = *type_iter;
                                light->set_shadow_casting( do_cast );
                            }
                            return true;
                        };

                        check_for_cast_shadow( gltf_node.extras.data );
                        check_for_cast_shadow( gltf_node.light->extras.data );
                    }

                    motor::scene::light_component_mtr_t ptr;
                    if( !node->has_component_and_borrow< motor::scene::light_component_t >( ptr ) )
                    {
                        auto const res = node->add_component< motor::scene::light_component_t >(
                            motor::shared( motor::scene::light_component_t() ) );

                        if( !res )
                        {
                            motor::log::global_t::error< 1024 >(
                                "[gltf_module] : can not add light component" );
                            continue;
                        }

                        ptr = node->borrow_component< motor::scene::light_component_t >();
                    }

                    // add light here.
                    ptr->add_light( motor::share( light ) );
                }
            }

            // handle animations
            {
                auto start_node = motor::shared( motor::wire::time_node_t() );
                auto merger_node = motor::shared(
                    motor::wire::funk_node_t( [ = ]( motor::wire::funk_node_ptr_t ) {} ) );

                motor::string_t scene_name = data->scene ? data->scene->name : "scene";

                start_node->set_name( scene_name + ".animations:begin" );
                merger_node->set_name( scene_name + ".animations:merger" );

                struct per_animation_data
                {
                    motor::string_t name;
                    motor::scene::animation_clip_node_mtr_t node = nullptr;
                    motor::wire::os_float_mtr_t weight = nullptr;
                    motor::scene::weighted_mixer_node_t::mix_mode mm =
                        motor::scene::weighted_mixer_node_t::mix_mode::blend;
                };
                motor::vector< per_animation_data > animation_datas;

                animation_datas.resize( data->animations_count );

                for( size_t ani_idx = 0; ani_idx < data->animations_count; ++ani_idx )
                {
                    auto const & ani = data->animations[ ani_idx ];

                    // clip node
                    {
                        motor::scene::animation_clip_node_t clip(
                            motor::string_t( ani.name ) + ":clip" );
                        animation_datas[ ani_idx ].node = motor::shared( std::move( clip ) );
                        animation_datas[ ani_idx ].name = motor::string_t( ani.name );
                    }

                    // weights
                    {
                        animation_datas[ ani_idx ].weight =
                            motor::shared( motor::wire::os_float_t( 0.0f ) );
                    }

                    // check animation extras
                    if( ani.extras.data )
                    {
                        using json = nlohmann::json;

                        json extras = json::parse( ani.extras.data );
                        auto const type_iter = extras.find( "motor.mix_mode" );
                        if( type_iter != extras.end() )
                        {
                            if( *type_iter == "blend" )
                            {
                                animation_datas[ ani_idx ].mm =
                                    motor::scene::weighted_mixer_node::mix_mode::blend;
                            }
                            else if( *type_iter == "additive" )
                            {
                                animation_datas[ ani_idx ].mm =
                                    motor::scene::weighted_mixer_node::mix_mode::additive;
                            }
                        }
                    }

                    using component_to_composer_t =
                        motor::hash_map< motor::scene::trafo3d_component_mtr_t,
                            motor::wire::trs3f_composer_mtr_t >;

                    // a single animation can target multiple nodes => multiple transformation
                    // components. so this node remembers the composer, because for a single
                    // node and a single animation, we use a single composer.
                    // @note This is PER ANIMATION!
                    component_to_composer_t ctoc;

                    // compose the single animation paths
                    // cache the composer, because every channel of this animation
                    // need to be put into the composer.
                    // auto trafo_composer = motor::shared( motor::wire::trafo3f_composer_t() );

                    // handle channels. a channel contains the target and
                    // the sampler
                    for( size_t c = 0; c < ani.channels_count; ++c )
                    {
                        auto const & channel = ani.channels[ c ];

                        // handle samplers. a sampler contains the keyframe (input) and
                        // value (output) reference along with the interpolation.
                        auto const & sampler = *channel.sampler;

                        // the target node
                        auto * node = nn_vec[ cgltf_node_index( data, channel.target_node ) ];

                        // the transformation we need to animate
                        auto * trafo_component =
                            node->borrow_component< motor::scene::trafo3d_component_t >();

                        if( trafo_component == nullptr )
                        {
                            node->add_component(
                                motor::shared( motor::scene::trafo3d_component_t() ) );

                            trafo_component =
                                node->borrow_component< motor::scene::trafo3d_component_t >();
                        }

                        // the animation_comp we need to add more tracks
                        auto * ani_comp =
                            node->borrow_component< motor::scene::animation_component_t >();

                        if( ani_comp == nullptr )
                        {
                            node->add_component(
                                motor::shared( motor::scene::animation_component_t() ) );

                            ani_comp =
                                node->borrow_component< motor::scene::animation_component_t >();
                        }

                        // search the trafo composer for the trafo component.
                        // then attach the next channel to it. This must be PER animation!
                        motor::wire::trs3f_composer_mtr_t trafo_composer = nullptr;
                        if( auto iter = ctoc.find( trafo_component ); iter != ctoc.end() )
                        {
                            trafo_composer = iter->second;
                        }
                        else
                        {
                            trafo_composer = trafo_component->create_trafo_composer_and_borrow<
                                motor::wire::trs3f_composer_t >(
                                motor::string_t( ani.name ) + ":composer" );
                            ctoc[ trafo_component ] = trafo_composer;

                            motor::math::trs3f_t rest{}; // T = 0, R = Identität, S = 1

                            {
                                auto const & src = *channel.target_node;

                                if( src.has_translation )
                                    rest.translation =
                                        motor::math::vec3f_t::from_array( src.translation );

                                if( src.has_rotation )
                                {
                                    auto const & q = src.rotation; // glTF: x, y, z, w
                                    rest.rotation =
                                        motor::math::quat4f_t( q[ 3 ], q[ 0 ], q[ 1 ], q[ 2 ] );
                                }

                                if( src.has_scale )
                                    rest.scale = motor::math::vec3f_t::from_array( src.scale );
                            }

                            trafo_composer->ensure_and_borrow_position_is()->set_value(
                                rest.translation );
                            trafo_composer->ensure_and_borrow_rotation_is()->set_value(
                                rest.rotation );
                            trafo_composer->ensure_and_borrow_scaling_is()->set_value( rest.scale );
                            trafo_component->borrow_mixer()->set_rest( rest );

                            // set the nodes name to the mixer, so we can debug better.
                            {
                                if( auto * nc =
                                        node->borrow_component< motor::scene::name_component_t >() )
                                {
                                    trafo_component->borrow_mixer()->set_name(
                                        nc->get_name() + ".trafo_mixer" );
                                }
                            }
                        }

                        auto * in_ac = sampler.input;
                        auto * in_bv = in_ac->buffer_view;
                        auto * in_bf = in_bv->buffer;

                        auto * os_ac = sampler.output;
                        auto * os_bv = os_ac->buffer_view;
                        auto * os_bf = os_bv->buffer;

                        if( in_ac->count != os_ac->count )
                        {
                            motor::log::global_t::warning( "[gltf_module] : animatoin sampler "
                                                           "input/output count mismatch" );
                            continue;
                        }

                        if( in_ac->component_type != cgltf_component_type_r_32f )
                        {
                            motor::log::global_t::warning(
                                "[gltf_module] : animation comp_type for sampler input can "
                                "only be "
                                "cgltf_component_type_r_32f." );
                            continue;
                        }

                        size_t const num_elems = in_ac->count;

                        // for input (time keyframes):
                        // according to documentation
                        // in_ac->type == cgltf_type_scalar
                        // in_ac->component_type == cgltf_component_type_r_32f

                        // should always be 4 byte for float
                        size_t const in_stride = in_ac->stride == 0 ? 4 : in_ac->stride;

                        size_t const in_offset = in_ac->offset + in_bv->offset;
                        size_t const os_offset = os_ac->offset + os_bv->offset;

                        byte_ptr_t in_dptr =
                            reinterpret_cast< byte_ptr_t >( in_bf->data ) + in_offset;

                        byte_ptr_t os_dptr =
                            reinterpret_cast< byte_ptr_t >( os_bf->data ) + os_offset;

                        size_t out_stride = 0;

                        {
                            auto const interpolation_type = sampler.interpolation;

                            // cgltf_calc_size( os_ac->type, os_ac->component_type );
                            size_t const os_stride = os_ac->stride;

                            motor::scene::animation_controller_mtr_t ani_ctrl = nullptr;

                            if( channel.target_path ==
                                cgltf_animation_path_type::cgltf_animation_path_type_rotation )
                            {
                                using value_t = motor::math::quat4f_t;
                                using spline_t = motor::math::linear_bezier_spline< value_t >;
                                using kfs_t = motor::math::keyframe_sequence< spline_t >;
                                kfs_t kfs;

                                // #1 create keyframes

                                kfs = cgltf_module_file::keyframe_creator< kfs_t >::fill_kfs(
                                    num_elems, in_dptr, os_dptr, in_stride, os_stride,
                                    trafo_composer->ensure_and_borrow_rotation_is()->get_value() );

                                auto const time_range = kfs.get_time_range();
                                ret.update_keyframe_time_range( time_range );

                                // we also update the clip itself
                                animation_datas[ ani_idx ].node->update_time_range(
                                    motor::scene::animation_clip_node::time_range_t(
                                        time_range.first, time_range.second ) );

                                // #2 create animation track

                                auto ani_track = motor::shared(
                                    motor::scene::animation_track< spline_t >( std::move( kfs ),
                                        motor::string_t( ani.name ) + ":rotation" ) );

                                // #3 do data slot connections

                                // animation_clip:time_os -> animation_track:time_is
                                animation_datas[ ani_idx ].node->borrow_time_ms_os()->connect(
                                    ani_track->get_is() );

                                ani_track->borrow_os()->connect(
                                    trafo_composer->ensure_and_get_rotation_is() );

                                // #4 pass out

                                ani_ctrl = motor::move( ani_track );
                            }
                            else if( channel.target_path ==
                                     cgltf_animation_path_type::cgltf_animation_path_type_scale )
                            {
#if 0
                                if( interpolation_type == cgltf_interpolation_type_step )
                                {
                                    using value_t = motor::math::vec3f_t;

                                }
                                else if( interpolation_type == cgltf_interpolation_type_step )
#endif
                                {
                                    using value_t = motor::math::vec3f_t;
                                    using spline_t = motor::math::linear_bezier_spline< value_t >;
                                    using kfs_t = motor::math::keyframe_sequence< spline_t >;
                                    kfs_t kfs;

                                    // #1 create keyframes

                                    kfs = cgltf_module_file::keyframe_creator< kfs_t >::fill_kfs(
                                        num_elems, in_dptr, os_dptr, in_stride, os_stride );

                                    auto const time_range = kfs.get_time_range();
                                    ret.update_keyframe_time_range( time_range );

                                    // we also update the clip itself
                                    animation_datas[ ani_idx ].node->update_time_range(
                                        motor::scene::animation_clip_node::time_range_t(
                                            time_range.first, time_range.second ) );

                                    // #2 create animation track

                                    auto ani_track = motor::shared(
                                        motor::scene::animation_track< spline_t >( std::move( kfs ),
                                            motor::string_t( ani.name ) + ":scale" ) );

                                    // #3 do data slot connections

                                    // animation_clip:time_os -> animation_track:time_is
                                    animation_datas[ ani_idx ].node->borrow_time_ms_os()->connect(
                                        ani_track->get_is() );

                                    ani_track->borrow_os()->connect(
                                        trafo_composer->ensure_and_get_scaling_is() );

                                    // #4 pass out

                                    ani_ctrl = motor::move( ani_track );
                                }
                                #if 0
                                else
                                {
                                    motor::log::global_t::warning(
                                        "[gltf_module] : interpolation type not yet supported" );
                                }
                                #endif
                            }
                            else if( channel.target_path ==
                                     cgltf_animation_path_type::
                                         cgltf_animation_path_type_translation )
                            {
                                using value_t = motor::math::vec3f_t;
                                using spline_t = motor::math::linear_bezier_spline< value_t >;
                                using kfs_t = motor::math::keyframe_sequence< spline_t >;
                                kfs_t kfs;

                                // #1 create keyframes

                                kfs = cgltf_module_file::keyframe_creator< kfs_t >::fill_kfs(
                                    num_elems, in_dptr, os_dptr, in_stride, os_stride );

                                auto const time_range = kfs.get_time_range();
                                ret.update_keyframe_time_range( time_range );

                                // we also update the clip itself
                                animation_datas[ ani_idx ].node->update_time_range(
                                    motor::scene::animation_clip_node::time_range_t(
                                        time_range.first, time_range.second ) );

                                // #2 create animation track

                                auto ani_track = motor::shared(
                                    motor::scene::animation_track< spline_t >( std::move( kfs ),
                                        motor::string_t( ani.name ) + ":translation" ) );

                                // #3 do data slot connections

                                // animation_clip:time_os -> animation_track:time_is
                                animation_datas[ ani_idx ].node->borrow_time_ms_os()->connect(
                                    ani_track->get_is() );

                                ani_track->borrow_os()->connect(
                                    trafo_composer->ensure_and_get_position_is() );

                                // #4 pass out

                                ani_ctrl = motor::move( ani_track );
                            }

                            // #XX finally do execution slot connections

                            // animation clip -> animation track
                            animation_datas[ ani_idx ].node->then( ani_ctrl->get_node() );

                            // animation track -> trafo composer
                            ani_ctrl->then( motor::share( trafo_composer ) );

                            ani_comp->attach_controller( motor::move( ani_ctrl ) );
                        }

                        out_stride = os_bv->stride != 0 ? os_bv->stride : out_stride;
                    }

                    // data path:
                    // start_node:time_os -> animation_clib:time_is
                    animation_datas[ ani_idx ].node->connect_time_is( start_node->get_sec_os() );

                    // execution path:
                    // start node -> animation clip
                    start_node->then( motor::share( animation_datas[ ani_idx ].node ) );

                    // data path:
                    // allows to control the animation from the outside
                    // animation_clip:weight_is -> global:weight_os
                    animation_datas[ ani_idx ].node->borrow_weight_is()->connect(
                        motor::share( animation_datas[ ani_idx ].weight ) );

                    // connect composer to mixer here after all channels are done for
                    // this animation. Now we have all trafo components and all composers
                    // that are used for this animation, so we can connect to a data slot
                    // in the mixer of the trafo component.
                    {
                        for( auto & item : ctoc )
                        {
                            motor::scene::trafo3d_component_mtr_t trafo_component = item.first;
                            motor::wire::trs3f_composer_mtr_t trafo_composer = item.second;

                            // The mixer supplies the complete local pose, not an offset.
                            trafo_component->set_trafo_local( motor::math::m3d::trafof_t{} );
                            trafo_component->connect_mixer();

                            // execution path:
                            // trafo composer -> mixer -> merger
                            trafo_composer->then( trafo_component->get_mixer() )
                                ->then( motor::share( merger_node ) );

                            // data path:
                            // mixer:trafo_is -> composer:trafo_os
                            // mixer:weight_is -> animation_clip:weight_os
                            trafo_component->borrow_mixer()->add_input(
                                trafo_composer->ensure_and_get_os(),
                                animation_datas[ ani_idx ].node->get_weight_os(),
                                animation_datas[ ani_idx ].name, animation_datas[ ani_idx ].mm );
                        }
                    }

                } // animations

                // The clips need to be moved to the outside.
                {
                    // by default, set the first weight to 1.0f
                    if( data->animations_count > 0 )
                    {
                        animation_datas[ 0 ].weight->set_and_exchange( 1.0f );
                    }

                    for( size_t ani_idx = 0; ani_idx < data->animations_count; ++ani_idx )
                    {
                        animation_datas[ ani_idx ].weight->set_and_exchange( 1.0f );

                        motor::format::scene_item::animation_data ad{
                            .name = animation_datas[ ani_idx ].name,
                            .node = motor::move( animation_datas[ ani_idx ].node ),
                            .weight = motor::move( animation_datas[ ani_idx ].weight ) };

                        ret.animations.emplace_back( std::move( ad ) );
                    }
                    animation_datas.clear();
                }

                if( data->animations_count == 0 )
                {
                    start_node->then( motor::share( merger_node ) );
                }
                ret.start_node = motor::move( start_node );
                ret.merger_node = motor::move( merger_node );
            }

            // #x : connect group and transformation nodes in order to
            // form a scene graph tree.
            {
                motor::scene::switch_group_t root;

                // #2.1 : start with root nodes. need special handling
                // because those come from the scene data.
                for( size_t si = 0; si < data->scenes_count; ++si )
                {
                    auto const & gltf_scene = data->scenes[ si ];

                    motor::scene::logic_group_t cur_scene;

                    {
                        motor::string_t const name = gltf_scene.name == nullptr
                                                         ? "scene node " + motor::to_string( si )
                                                         : gltf_scene.name;

                        motor::scene::name_component_t nc( name );
                        cur_scene.add_component( motor::shared( std::move( nc ) ) );
                    }

                    for( size_t ni = 0; ni < gltf_scene.nodes_count; ++ni )
                    {
                        auto const * gltf_node = gltf_scene.nodes[ ni ];
                        size_t const idx = nti_map[ gltf_node ];
                        cur_scene.add_child( motor::share( nn_vec[ idx ] ) );
                    }

                    {
                        bool_t const active =
                            ( size_t( &gltf_scene ) - size_t( data->scene ) ) == 0;
                        root.add_child( motor::shared( std::move( cur_scene ) ), active );
                    }
                }

                // #2.2 : continue with connecting the nodes themselfs.
                // - if the node has a transformation, add the trafo node as a child
                // - if the node has no transformation, just add the group node.
                {
                    for( size_t i = 0; i < nn_vec.size(); ++i )
                    {
                        auto const & gltf_node = data->nodes[ i ];

                        auto * group_node = nn_vec[ i ];

                        for( size_t ci = 0; ci < gltf_node.children_count; ++ci )
                        {
                            size_t const idx = nti_map[ gltf_node.children[ ci ] ];
                            group_node->add_child( motor::share( nn_vec[ idx ] ) );
                        }
                    }
                }

                // finally, add the root node to the return value.
                {
                    motor::scene::name_component_t nc( "gltf root" );
                    root.add_component( motor::shared( std::move( nc ) ) );
                    ret.root = motor::shared( std::move( root ) );
                }
            }

            // release all object refs
            {
                for( auto * msl : msls )
                {
                    motor::release( motor::move( msl ) );
                }
                msls.clear();

                for( auto & mat : geos )
                {
                    for( auto & geo : mat )
                    {
                        motor::release( motor::move( geo.second ) );
                    }
                }
                geos.clear();

                for( auto i : nn_vec )
                {
                    motor::release( motor::move( i ) );
                }
                nn_vec.clear();

                for( auto * mtr : lights )
                {
                    motor::release( motor::move( mtr ) );
                }
                lights.clear();
            }
        }

        {
            size_t const milli = std::chrono::duration_cast< std::chrono::milliseconds >(
                _clock_t::now() - tp_begin )
                                     .count();

            motor::log::global_t::status( "[cgltf] : loading file " + loc.as_string() + " took " +
                                          motor::to_string( milli ) + " ms." );
        }

        cgltf_free( data );
        motor::release( mod_reg );

        return motor::shared( std::move( ret ), "[cgltf] : module item" );
    } );
}

// ***************************************************************************
motor::format::future_item_t cgltf_module::export_to( motor::io::location_cref_t loc,
    motor::io::database_mtr_t, motor::format::item_mtr_safe_t what,
    motor::format::module_registry_mtr_safe_t mod_reg_ ) noexcept
{
    return std::async( std::launch::async, [ = ]( void_t ) mutable -> item_mtr_t
    {
        motor::mtr_release_guard< motor::format::item_t > rel( what );
        motor::mtr_release_guard< motor::format::module_registry_t > mod_reg( mod_reg_ );

        return motor::shared( motor::format::status_item_t( "Cgltf export not implemented" ) );
    } );
}
