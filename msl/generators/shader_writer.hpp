// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "generator_structs.hpp"

#include <motor/core/document.hpp>
#include <algorithm>
#include <string_view>

namespace motor::msl::detail
{
// Index only the MSL source lines. Native declarations stay in the backend.
template < typename Expand >
motor::core::document make_document(
    motor::vector< motor::string_t > const & lines, Expand const & expand ) noexcept
{
    size_t bytes = 0;
    size_t tokens = 0;
    for( auto const & line : lines )
    {
        bytes += line.size();
        tokens += 1 + std::count( line.data(), line.data() + line.size(), ' ' );
    }

    motor::core::document source;
    source.reserve( bytes, lines.size(), tokens );
    for( auto const & line : lines )
    {
        if( line.find( ':' ) == motor::string_t::npos )
            source.println( line );
        else
            source.println( expand( line ) );
    }
    return source;
}

inline motor::core::document make_document(
    motor::vector< motor::string_t > const & lines ) noexcept
{
    return make_document(
        lines, []( motor::string_in_t line ) -> motor::string_in_t { return line; } );
}

// Copy untouched spans, including the exact whitespace between adjacent tokens.
// The document must remain unchanged while the line is being written.
struct line_output
{
    motor::string_ref_t text;
    char_t const * cursor;
    char_t const * const end;

    motor::string_ref_t replace(
        std::string_view const first, std::string_view const last ) noexcept
    {
        text.append( cursor, size_t( first.data() - cursor ) );
        cursor = last.data() + last.size();
        return text;
    }
};

template < typename TypeName >
class shader_writer
{
    using line_view = motor::core::document::line_view;

    struct field
    {
        flow_qualifier flow;
        std::string_view name;
        motor::string_t prefix;
        motor::string_t member;
    };

    struct replacement
    {
        motor::string_t name;
        motor::string_t value;
    };

    struct local
    {
        std::string_view name;
        motor::string_t value;
        size_t last_line = 0;
    };

    TypeName const _type_name;
    motor::vector< field > _fields;
    motor::vector< replacement > _symbols;
    motor::vector< local > _locals;
    motor::string_t _length;
    motor::string_t _output;
    size_t _line = 0;
    bool_t _first_only = false;

    static bool_t digits( std::string_view const token ) noexcept
    {
        return !token.empty() && token.find_first_not_of( "0123456789" ) == std::string_view::npos;
    }

    static void_t number( line_view const & line, size_t & i, std::string_view const token,
        line_output & out ) noexcept
    {
        bool_t const decimal = token == "__float__";
        if( !decimal && token != "__int__" && token != "__uint__" ) return;
        size_t const last = i + ( decimal ? 5 : 3 );
        auto const close = line.get_token( last );
        if( line.get_token( i + 1 ) != "(" || close != ")" ) return;

        auto const integral = line.get_token( i + 2 );
        if( !digits( integral ) ) return;
        if( decimal )
        {
            auto const fraction = line.get_token( i + 4 );
            if( line.get_token( i + 3 ) != "," || !digits( fraction ) ) return;
            out.replace( token, close ) += integral;
            out.text += '.';
            out.text += fraction;
        }
        else
        {
            out.replace( token, close ) += integral;
            if( token == "__uint__" ) out.text += 'u';
        }
        i = last;
    }

    bool_t interface_field( line_view const & line, size_t & i, std::string_view const token,
        line_output & out ) const noexcept
    {
        auto const dot = token.find( '.' );
        auto const qualifier = token.substr( 0, dot );
        if( qualifier != "in" && qualifier != "out" ) return false;
        auto const flow = qualifier == "in" ? flow_qualifier::in : flow_qualifier::out;

        auto last = token;
        auto member = token;
        std::string_view index;
        size_t next = i;
        if( dot == std::string_view::npos )
        {
            // Geometry inputs have separate tokens for the index and member.
            if( line.get_token( i + 1 ) == "[" && line.get_token( i + 3 ) == "]" )
            {
                auto const first = line.get_token( i + 1 ).data();
                auto const end = line.get_token( i + 3 ).data() + 1;
                index = { first, size_t( end - first ) };
                next += 3;
            }
            last = line.get_token( ++next );
            if( !last.starts_with( "." ) ) return false;
            member = last.substr( 1 );
        }
        else
            member.remove_prefix( dot + 1 );

        auto const name = member.substr(
            0, member.find_first_not_of(
                   "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_" ) );
        for( auto const & f : _fields )
        {
            if( f.flow != flow || f.name != name ) continue;
            out.replace( token, last ) += f.prefix;
            if( !index.empty() ) out.text += index;
            out.text += f.member;
            out.text += member.substr( name.size() );
            i = next;
            return true;
        }
        return false;
    }

    void_t local_name( std::string_view const token, line_output & out ) noexcept
    {
        auto const name = token.substr( 0, token.find_first_of( ".,[" ) );
        for( auto & entry : _locals )
        {
            if( name != entry.name || ( _first_only && entry.last_line == _line ) ) continue;
            out.replace( name, name ) += entry.value;
            entry.last_line = _line;
            return;
        }
    }

    void_t write_token( line_view const & line, size_t & i, std::string_view const token,
        line_output & out, bool_t const types_only ) noexcept
    {
        if( token.empty() ) return;
        if( token.ends_with( "_t" ) )
        {
            auto const type = to_type( motor::string_t( token ) );
            if( type.base != type_base::unknown )
            {
                out.replace( token, token ) += _type_name( type );
                return;
            }
        }
        if( types_only ) return;

        if( token.starts_with( "__" ) )
        {
            number( line, i, token, out );
            return;
        }
        if( !_length.empty() && token == "in.length" && line.get_token( i + 1 ) == "(" &&
            line.get_token( i + 2 ) == ")" )
        {
            i += 2;
            out.replace( token, line.get_token( i ) ) += _length;
            while( out.cursor < out.end && *out.cursor == ' ' ) ++out.cursor;
            return;
        }
        if( ( token.front() == 'i' || token.front() == 'o' ) &&
            interface_field( line, i, token, out ) )
            return;
        if( !_symbols.empty() && token.starts_with( "msl." ) )
        {
            for( auto const & s : _symbols )
            {
                if( token != s.name ) continue;
                out.replace( token, token ) += s.value;
                return;
            }
        }
        if( !_locals.empty() ) local_name( token, out );
    }

  public:

    explicit shader_writer( TypeName const type_name ) noexcept : _type_name( type_name ) {}

    motor::string_t type_name( type_cref_t type ) const noexcept
    {
        return _type_name( type );
    }

    void_t map_field( flow_qualifier const flow, std::string_view const name,
        motor::string_t prefix, motor::string_t member ) noexcept
    {
        _fields.push_back( { flow, name, std::move( prefix ), std::move( member ) } );
    }

    void_t map_local( std::string_view const name, motor::string_t value ) noexcept
    {
        _locals.push_back( { name, std::move( value ) } );
    }

    void_t set_input_length( motor::string_t length ) noexcept
    {
        _length = std::move( length );
    }

    void_t first_local_per_line( void_t ) noexcept
    {
        _first_only = true;
    }

    template < typename Expand >
    void_t dependencies( generatable_cref_t genable, post_parse::config_t::shader_cref_t stage,
        Expand const & expand ) noexcept
    {
        for( auto const & v : genable.vars )
            _symbols.push_back( { v.sym_long.expand(), v.sym_long.expand( "_" ) } );

        auto const add = [ & ]( symbols_cref_t symbols )
        {
            for( auto const & dep : symbols )
                _symbols.push_back( { dep.expand(), dep.expand( "_" ) } );
        };
        for( auto const & fragment : genable.frags ) add( fragment.deps );
        add( stage.deps );

        // Preserve the resolver's substitution order. A value may reference a later
        // variable or a function, so prepare the replacements from back to front.
        for( size_t i = genable.vars.size(); i > 0; --i )
        {
            motor::core::document value;
            value.println( expand( genable.vars[ i - 1 ].value ) );
            _symbols[ i - 1 ].value = write( value.get_line( 0 ) );
        }
    }

    // The returned buffer is reused on the next write.
    motor::string_cref_t write( line_view const & line, bool_t const types_only = false ) noexcept
    {
        ++_line;
        auto const source = line.get_line();
        _output.clear();
        if( source.empty() ) return _output;
        if( source.size() > _output.capacity() ) _output.reserve( source.size() + 32 );
        line_output out{ _output, source.data(), source.data() + source.size() };
        bool_t const conditional = source.find( '?' ) != std::string_view::npos;
        size_t const count = line.get_num_tokens();
        for( size_t i = 0; i < count; ++i )
        {
            auto token = line.get_token( i );
            // The parser can leave '?' attached to both operands of a conditional.
            if( conditional )
            {
                auto const start = i;
                size_t split;
                while( ( split = token.find( '?' ) ) != std::string_view::npos )
                {
                    write_token( line, i, token.substr( 0, split ), out, types_only );
                    if( i != start ) break;
                    token.remove_prefix( split + 1 );
                }
                if( i != start ) continue;
            }
            write_token( line, i, token, out, types_only );
        }
        _output.append( out.cursor, size_t( out.end - out.cursor ) );
        return _output;
    }
};
} // namespace motor::msl::detail
