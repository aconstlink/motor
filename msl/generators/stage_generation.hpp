// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "shader_writer.hpp"

#include <motor/log/global.h>
#include <motor/std/sstream>

#include <array>

namespace motor::msl::detail
{
using builtin_types = motor::vector< buildin_type >;

// Preserve first use order for overloaded helpers and their dependencies.
inline builtin_types collect_builtins( generatable_cref_t input ) noexcept
{
    std::array< bool_t, size_t( buildin_type::num_build_ins ) > seen{};
    builtin_types types;
    auto const collect = [ & ]( post_parse::used_buildins_cref_t used )
    {
        for( auto const & entry : used )
        {
            auto const i = size_t( entry.bi.t );
            if( i >= seen.size() || seen[ i ] ) continue;
            seen[ i ] = true;
            types.push_back( entry.bi.t );
        }
    };
    for( auto const & stage : input.config.shaders )
    {
        for( auto const & block : stage.codes ) collect( block.buildins );
    }
    for( auto const & fragment : input.frags ) collect( fragment.buildins );
    return types;
}

inline variable_mappings_t split_inout( variable_mappings_cref_t mappings ) noexcept
{
    variable_mappings_t result;
    result.reserve( mappings.size() );
    for( auto const & v : mappings )
    {
        result.push_back( v );
        if( v.fq != flow_qualifier::inout ) continue;
        result.back().fq = flow_qualifier::out;
        result.push_back( v );
        result.back().fq = flow_qualifier::in;
    }
    return result;
}

inline generated_code_t::shaders_t emit_stages( auto & generator, api_type const api,
    generatable_cref_t source, variable_mappings_cref_t mappings ) noexcept
{
    generated_code_t::shaders_t shaders;
    shaders.reserve( source.config.shaders.size() );
    for( auto const & stage : source.config.shaders )
    {
        if( stage.type == shader_type::unknown )
        {
            motor::log::global_t::warning( "[MSL generator] Unknown shader stage" );
            continue;
        }
        auto & shader = shaders.emplace_back();
        shader.type = stage.type;
        for( auto const & v : mappings )
        {
            if( v.st == stage.type ) shader.variables.push_back( { v.new_name, v.binding, v.fq } );
        }
        shader.codes.emplace_back( generator.generate( source, stage, mappings, api ) );
    }
    return shaders;
}

// Library fragments belong to the resolver. Only make a writable copy when
// the target needs to expand fragments or inject native helper functions.
template < typename Generator, typename Expand, typename Helpers >
generated_code_t::shaders_t generate_stages( Generator & generator, api_type const api,
    generatable_cref_t input, variable_mappings_cref_t mappings, Expand const & expand,
    Helpers const & helpers ) noexcept
{
    auto const used = collect_builtins( input );
    api_specific_buildins_t definitions;
    if( !used.empty() ) helpers( used, definitions );
    if( input.frags.empty() && definitions.empty() )
        return emit_stages( generator, api, input, mappings );

    generatable_t source = input;
    for( auto & fragment : source.frags )
    {
        for( auto & line : fragment.fragments ) line = expand( std::move( line ) );
    }

    for( auto & def : definitions )
    {
        auto const exists = [ & ]( post_parse::library_t::fragment_cref_t f )
        {
            return f.sig == def.sig;
        };
        if( std::any_of( source.frags.begin(), source.frags.end(), exists ) ) continue;

        auto & fragment = source.frags.emplace_back();
        fragment.sym_long = symbol_t( def.sig.name );
        fragment.sig = std::move( def.sig );
        fragment.fragments = std::move( def.fragments );
    }
    return emit_stages( generator, api, source, mappings );
}

inline shader_type_array_t stage_order( generatable_cref_t source ) noexcept
{
    shader_type_array_t stages{};
    size_t i = 0;
    for( auto const & stage : source.config.shaders )
    {
        if( i == stages.size() ) break;
        stages[ i++ ] = stage.type;
    }
    sort_shader_type_array( stages );
    return stages;
}

// Forward declarations allow library functions to call one another in any order.
template < typename TypeName >
void_t write_functions( motor::stringstream_t & text, generatable_cref_t source,
    shader_writer< TypeName > & writer, bool_t const named_prototypes ) noexcept
{
    auto const signature = [ & ]( post_parse::library_t::fragment_cref_t f, bool_t const names )
    {
        text << writer.type_name( f.sig.return_type ) << " " << f.sym_long.expand( "_" ) << " ( ";
        bool_t first = true;
        for( auto const & arg : f.sig.args )
        {
            if( !first ) text << ", ";
            text << writer.type_name( arg.type );
            if( names ) text << " " << arg.name;
            first = false;
        }
        text << " )";
    };

    text << "// Declarations // \n";
    for( auto const & f : source.frags )
    {
        signature( f, named_prototypes );
        text << " ; \n";
    }
    text << "\n// Definitions // \n";
    for( auto const & f : source.frags )
    {
        signature( f, true );
        text << "\n{\n";
        auto const doc = make_document( f.fragments );
        for( size_t i = 0; i < doc.get_num_lines(); ++i )
        {
            text << writer.write( doc.get_line( i ) ) << '\n';
        }
        text << "}\n";
    }
    text << '\n';
}

void_t promote_es_operands( post_parse::config_t::shader_cref_t, std::string_view,
    motor::vector< motor::string_t > & ) noexcept;

bool_t requires_es32( generatable_cref_t ) noexcept;

// Both GLSL front ends share opcode expansion, system bindings and stage emission.
generated_code_t::shaders_t generate_glsl(
    generatable_cref_t, variable_mappings_cref_t, api_type const ) noexcept;
} // namespace motor::msl::detail
