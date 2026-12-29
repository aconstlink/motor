// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "essl3_generator.h"
#include "glsl4_generator.h"
#include "stage_generation.hpp"

using namespace motor::msl::essl;

// ES has no implicit integer-to-float promotion in arithmetic. Convert the
// operand at the operation, leaving integer sizes, indices and loop bounds alone.
motor::core::types::void_t motor::msl::detail::promote_es_operands(
    post_parse::config_t::shader_cref_t stage, std::string_view const op,
    motor::vector< motor::string_t > & args ) noexcept
{
    if( args.size() != 2 ||
        ( op != ":div:" && op != ":cmul:" && op != ":mmul:" && op != ":add:" && op != ":sub:" ) )
        return;

    auto const variable_type = [ & ]( std::string_view const name )
    {
        for( auto const & v : stage.variables )
        {
            if( name == v.name ) return v.type;
        }
        return type_t();
    };

    auto const floating = [ & ]( std::string_view expr )
    {
        // Component products are already expanded when processing matrix products.
        auto const product = expr.rfind( " * " );
        if( product != std::string_view::npos ) expr.remove_prefix( product + 3 );
        if( expr.starts_with( "__float__ (" ) || expr.starts_with( "float_t (" ) ||
            expr.starts_with( "vec2_t (" ) || expr.starts_with( "vec3_t (" ) ||
            expr.starts_with( "vec4_t (" ) )
            return true;
        auto const t = variable_type( expr );
        return t.base == type_base::tfloat && t.ext == type_ext::singular;
    };

    for( size_t i = 0; i < 2; ++i )
    {
        auto & value = args[ i ];
        if( value.starts_with( "__int__ (" ) && floating( args[ 1 - i ] ) )
        {
            value = "float_t ( " + value + " )";
            return;
        }

        constexpr std::string_view dims = ":texture_dims: ( ";
        if( !value.starts_with( dims ) || !floating( args[ 1 - i ] ) ) continue;
        auto const name = std::string_view( value ).substr( dims.size() );
        auto const t = variable_type( name.substr( 0, name.find( ' ' ) ) );
        if( t == type_t::as_tex2d() ) value = "vec2_t ( " + value + " )";
        if( t == type_t::as_tex2d_array() ) value = "vec3_t ( " + value + " )";
        return;
    }
}

// Select a single language version for every stage of a linked ES program.
// Ordinary vertex/fragment pairs only require ES 3.0.
motor::core::types::bool_t motor::msl::detail::requires_es32( generatable_cref_t source ) noexcept
{
    for( auto const & stage : source.config.shaders )
    {
        if( stage.type == shader_type::geometry_shader ) return true;
        for( auto const & v : stage.variables )
        {
            if( v.binding == binding::primitive_id || v.type == type_t::as_data_buffer() )
                return true;
        }
    }
    for( auto const & fragment : source.frags )
    {
        for( auto const & parameter : fragment.sig.args )
        {
            if( parameter.type == type_t::as_data_buffer() ) return true;
        }
    }
    return false;
}

motor::msl::generated_code_t::shaders_t essl3_generator::generate(
    motor::msl::generatable_cref_t input, motor::msl::variable_mappings_cref_t mappings ) noexcept
{
    return motor::msl::detail::generate_glsl( input, mappings, motor::msl::api_type::es3 );
}

motor::msl::generated_code_t::code_t essl3_generator::generate(
    motor::msl::generatable_cref_t input, motor::msl::post_parse::config_t::shader_cref_t stage,
    motor::msl::variable_mappings_cref_t mappings, motor::msl::api_type const type ) noexcept
{
    return motor::msl::glsl::glsl4_generator_t().generate( input, stage, mappings, type );
}
