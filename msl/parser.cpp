// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "parser.h"
#include "function_declaration_analyser.hpp"

#include <motor/core/document.hpp>
#include <motor/log/global.h>

#include <algorithm>
#include <charconv>
#include <string_view>

using namespace motor::msl;

namespace
{
// A logical MSL statement is one document line. All views stay local to process().
struct statement
{
    motor::core::document::line_view line;

    size_t size() const noexcept
    {
        return line.get_num_tokens();
    }

    std::string_view operator[]( size_t const i ) const noexcept
    {
        return line.get_token( i );
    }

    std::string_view text() const noexcept
    {
        return line.get_line();
    }

    bool_t starts_with( std::string_view const first, std::string_view const second ) const noexcept
    {
        return ( *this )[ 0 ] == first && ( *this )[ 1 ] == second;
    }
};

struct lines_t
{
    motor::core::document const & document;

    size_t size() const noexcept
    {
        return document.get_num_lines();
    }

    statement operator[]( size_t const index ) const noexcept
    {
        return { document.get_line( index ) };
    }
};

using shader_t = post_parse::config_t::shader_t;
using library_t = post_parse::library_t;

// The opener is at start. Return the matching brace, or the end on incomplete input.
size_t closing_brace( lines_t const & lines, size_t const start )
{
    size_t depth = 0;
    for( size_t i = start; i < lines.size(); ++i )
    {
        if( lines[ i ].text() == "{" )
            ++depth;
        else if( lines[ i ].text() == "}" && --depth == 0 )
            return i;
    }
    return lines.size();
}

// Record token positions before the document goes away. Only the result owns the code.
void_t append_code( statement const & line, motor::vector< motor::string_t > & code,
    symbols_ref_t deps, post_parse::used_buildins_ref_t used )
{
    size_t const index = code.size();
    code.emplace_back( line.text() );

    for( size_t i = 0; i < line.size(); ++i )
    {
        auto const token = line[ i ];
        // A conditional expression can put '?' directly before the symbol.
        auto const symbol = token.find( "msl." );
        if( symbol != std::string_view::npos )
        {
            deps.emplace_back( motor::string_t( token.substr( symbol ) ) );
        }
        if( token.size() < 3 || token.front() != ':' || token.back() != ':' ) continue;

        for( auto const & builtin : buildins )
        {
            if( builtin.t == buildin_type::unknown || token != builtin._opcode ) continue;
            used.push_back( { index, i, builtin } );
            break;
        }
    }
}

parse::variable_default_values_t default_values( statement const & line )
{
    parse::variable_default_values_t values;
    size_t start = 0;
    size_t end = 0;
    for( size_t i = 0; i < line.size(); ++i )
    {
        if( line[ i ] == "(" && start == 0 ) start = i + 1;
        if( line[ i ] == ")" ) end = i;
    }
    if( !start || start >= end ) return values;

    auto const first = line.text().find( '"' );
    auto const last = line.text().rfind( '"' );
    if( first != std::string_view::npos && first < last )
    {
        values.emplace_back( "string_t", line.text().substr( first + 1, last - first - 1 ) );
        return values;
    }

    for( size_t i = start; i + 2 < end; ++i )
    {
        auto const marker = line[ i ];
        if( marker == "__float__" && i + 4 < end )
        {
            motor::string_t value( line[ i + 2 ] );
            value += '.';
            value += line[ i + 4 ];
            values.emplace_back( "float_t", std::move( value ) );
            i += 4;
        }
        else if( marker == "__int__" || marker == "__uint__" || marker == "__bool__" )
        {
            auto const type = marker == "__int__"    ? "int_t"
                              : marker == "__uint__" ? "uint_t"
                                                     : "bool_t";
            values.emplace_back( type, line[ i + 2 ] );
            i += 2;
        }
    }
    return values;
}

void_t read_declaration(
    statement const & line, shader_t & shader, post_parse::config_ref_t config )
{
    auto const first = line[ 0 ];
    bool_t const qualified = first == "in" || first == "out" || first == "inout";
    size_t const base = qualified ? 1 : 0;
    auto const flow = to_flow_qualifier( qualified ? motor::string_t( first ) : motor::string_t{} );

    if( ( first == "in" && line.size() == 3 ) || line[ 2 ] == "[" )
    {
        shader_t::primitive_decl_t decl{};
        decl.fq = flow;
        decl.pdt = to_primitive_decl_type( motor::string_t( line[ 1 ] ) );
        for( size_t i = 3; i + 2 < line.size(); ++i )
        {
            if( line[ i ] != "max_verts" || line[ i + 1 ] != "=" ) continue;
            size_t const pos = line[ i + 2 ] == "__int__" ? i + 4 : i + 2;
            auto const value = line[ pos ];
            if( value.empty() ||
                std::from_chars( value.data(), value.data() + value.size(), decl.max_vertices )
                        .ec != std::errc{} )
            {
                motor::log::global_t::error( "can not read max_verts in " + config.name );
            }
            break;
        }
        shader.primitive_decls.emplace_back( decl );
        return;
    }

    if( line.size() < base + 3 ) return;
    motor::string_t binding_name;
    for( size_t i = base + 2; i + 1 < line.size(); ++i )
    {
        if( line[ i ] == ":" )
        {
            binding_name = line[ i + 1 ];
            break;
        }
    }

    shader_t::variable_t var;
    var.line = line.text();
    var.name = line[ base + 1 ];
    var.type = to_type( motor::string_t( line[ base ] ) );
    var.binding = to_binding( binding_name );
    var.fq = flow_qualifier_from_binding( flow, var.binding );
    var.def_val = size_t( -1 );

    if( auto * const value = motor::msl::create_default_value( var.type, default_values( line ) ) )
    {
        var.def_val = config.def_values.size();
        config.def_values.emplace_back( value );
    }
    if( var.fq == flow_qualifier::inout )
    {
        var.fq = flow_qualifier::in;
        shader.variables.emplace_back( var );
        var.fq = flow_qualifier::out;
    }
    shader.variables.emplace_back( std::move( var ) );
}

void_t read_shader( lines_t const & lines, size_t & i, post_parse::config_ref_t config )
{
    auto const name = lines[ i ][ 1 ];
    shader_t shader;
    shader.type = to_shader_type( motor::string_t( name ) );
    while( ++i < lines.size() )
    {
        auto const line = lines[ i ];
        if( line.starts_with( "close", name ) ) break;
        if( line[ line.size() - 1 ] == ";" )
        {
            read_declaration( line, shader, config );
        }
        else if( i + 1 < lines.size() && lines[ i + 1 ].text() == "{" )
        {
            size_t const end = closing_brace( lines, i + 1 );
            if( end == lines.size() ) break;

            shader_t::code_t code;
            code.version = language_class::msl;
            code.lines.reserve( end - i + 1 );
            for( size_t j = i; j <= end; ++j )
            {
                append_code( lines[ j ], code.lines, shader.deps, code.buildins );
            }
            shader.codes.emplace_back( std::move( code ) );
            i = end;
        }
    }
    config.shaders.emplace_back( std::move( shader ) );
}

// The declaration analyser takes owned tokens. Materialize just the signature.
signature_t read_signature( statement const & line )
{
    motor::vector< motor::string_t > tokens;
    tokens.reserve( line.size() );
    for( size_t i = 0; i < line.size(); ++i ) tokens.emplace_back( line[ i ] );
    return function_declaration_analyser( tokens ).process();
}

void_t read_library(
    lines_t const & lines, size_t & i, symbol_cref_t parent, post_parse::libraries_ref_t libraries )
{
    symbol_t prefix = parent;
    prefix += motor::string_t( lines[ i ][ 2 ] );
    library_t lib;
    while( ++i < lines.size() )
    {
        auto const line = lines[ i ];
        if( line.starts_with( "close", "library" ) )
        {
            libraries.emplace_back( std::move( lib ) );
            return;
        }
        if( line.starts_with( "open", "library" ) )
        {
            read_library( lines, i, prefix, libraries );
        }
        else if( i + 1 < lines.size() && lines[ i + 1 ].text() == "{" &&
                 line[ line.size() - 1 ] != ";" )
        {
            size_t const end = closing_brace( lines, i + 1 );
            if( end == lines.size() ) return;

            library_t::fragment_t fragment;
            fragment.sig = read_signature( line );
            fragment.sym_long = prefix;
            fragment.sym_long += fragment.sig.name;
            fragment.fragments.reserve( end - i - 2 );
            for( size_t j = i + 2; j < end; ++j )
            {
                append_code( lines[ j ], fragment.fragments, fragment.deps, fragment.buildins );
            }
            lib.fragments.emplace_back( std::move( fragment ) );
            i = end;
        }
        else if( line.size() > 4 )
        {
            library_t::variable_t var;
            var.type = to_type( motor::string_t( line[ 0 ] ) );
            var.name = line[ 1 ];
            var.sym_long = prefix;
            var.sym_long += var.name;
            var.line = line.text();
            size_t pos = 2;
            while( pos < line.size() && line[ pos ] != "=" ) ++pos;
            for( ++pos; pos < line.size() && line[ pos ] != ";"; ++pos )
            {
                if( !var.value.empty() ) var.value += ' ';
                var.value += line[ pos ];
            }
            lib.variables.emplace_back( std::move( var ) );
        }
    }
}

post_parse::document_t read_document( motor::core::document const & document )
{
    lines_t const lines{ document };

    post_parse::document_t result;
    for( size_t i = 0; i < lines.size(); ++i )
    {
        auto const line = lines[ i ];
        if( line.starts_with( "use", "config" ) )
        {
            result.use_config = motor::string_t( line[ 2 ] );
        }
        else if( line.starts_with( "open", "library" ) )
        {
            read_library( lines, i, symbol_t( "msl" ), result.libraries );
        }
        else if( line.starts_with( "open", "config" ) )
        {
            post_parse::config_t config;
            config.name = line[ 2 ];
            while( ++i < lines.size() && !lines[ i ].starts_with( "close", "config" ) )
            {
                auto const stage = lines[ i ][ 1 ];
                if( lines[ i ][ 0 ] == "open" &&
                    ( stage == "vertex_shader" || stage == "geometry_shader" ||
                        stage == "pixel_shader" ) )
                {
                    read_shader( lines, i, config );
                }
            }
            if( i < lines.size() ) result.configs.emplace_back( std::move( config ) );
        }
    }
    return result;
}

// Strip comments and normalize whitespace in the owned input buffer before taking views.
bool_t normalize( motor::string_ref_t file )
{
    size_t written = 0;
    bool_t space = false;
    for( size_t i = 0; i < file.size(); ++i )
    {
        char_t const c = file[ i ];
        if( c == '/' && i + 1 < file.size() )
        {
            if( file[ i + 1 ] == '/' )
            {
                i = file.find( '\n', i + 2 );
                if( i == motor::string_t::npos ) break;
                space = true;
                continue;
            }
            if( file[ i + 1 ] == '*' )
            {
                i = file.find( "*/", i + 2 );
                if( i == motor::string_t::npos ) return false;
                ++i;
                continue;
            }
        }
        if( c == ' ' || c == '\t' || c == '\n' || c == '\r' )
        {
            space = true;
            continue;
        }
        if( space && written != 0 ) file[ written++ ] = ' ';
        file[ written++ ] = c;
        space = false;
    }
    file.resize( written );
    return true;
}

bool_t is_group( std::string_view const name )
{
    return name == "library" || name == "config" || name == "shader" || name == "render_states" ||
           name == "vertex_shader" || name == "geometry_shader" || name == "pixel_shader";
}

// Keep the fragments as ranges in the input. Function calls and loop headers
// are joined before handling array initializers and statement terminators.
parser::statements_t scan( std::string_view const input )
{
    motor::vector< std::string_view > parts;
    size_t start = 0;
    while( start < input.size() )
    {
        size_t const pos = input.find_first_of( "{}();", start );
        auto text = input.substr( start, pos - start );
        if( text.starts_with( ' ' ) ) text.remove_prefix( 1 );
        if( text.ends_with( ' ' ) ) text.remove_suffix( 1 );
        if( !text.empty() ) parts.emplace_back( text );
        if( pos == std::string_view::npos ) break;

        // Only compact {} is elided. Keep explicitly spaced groups and empty function bodies.
        if( input[ pos ] == '}' && pos == start && !parts.empty() && parts.back() == "{" &&
            ( parts.size() < 2 || parts[ parts.size() - 2 ] != ")" ) )
        {
            parts.pop_back();
        }
        else
            parts.emplace_back( input.substr( pos, 1 ) );
        start = pos + 1;
    }

    parser::statements_t statements;
    motor::vector< std::string_view > scopes;
    for( size_t i = 0; i < parts.size(); ++i )
    {
        auto const part = parts[ i ];
        if( part == "(" )
        {
            if( statements.empty() )
                statements.emplace_back( "(" );
            else
                statements.back() += " (";
            size_t depth = 1;
            while( ++i < parts.size() )
            {
                statements.back() += ' ';
                statements.back() += parts[ i ];
                if( parts[ i ] == "(" )
                    ++depth;
                else if( parts[ i ] == ")" && --depth == 0 )
                    break;
            }
        }
        else if( part == "{" )
        {
            std::string_view const prev = i == 0 ? std::string_view{} : parts[ i - 1 ];
            auto const name = prev.substr( 0, prev.find( ' ' ) );
            if( is_group( name ) && !statements.empty() )
            {
                scopes.emplace_back( name );
                statements.back().insert( 0, "open " );
            }
            else
            {
                scopes.emplace_back();
                statements.emplace_back( part );
            }
        }
        else if( part == "}" && !scopes.empty() )
        {
            if( scopes.back().empty() )
                statements.emplace_back( part );
            else
            {
                statements.emplace_back( "close " );
                statements.back() += scopes.back();
            }
            scopes.pop_back();
        }
        else
            statements.emplace_back( part );
    }
    return statements;
}

void_t repackage( parser::statements_ref_t statements )
{
    size_t written = 0;
    for( size_t i = 0; i < statements.size(); ++i )
    {
        auto & line = statements[ i ];
        if( line.ends_with( '=' ) && i + 1 < statements.size() && statements[ i + 1 ] == "{" )
        {
            size_t end = i + 2;
            while( end < statements.size() && statements[ end ] != "}" ) ++end;
            if( end == statements.size() ) return;
            auto const split = line.find( ' ' );
            if( split == motor::string_t::npos ) return;
            auto const last = line.find_first_of( " =", split + 1 );
            if( last == motor::string_t::npos ) return;
            line = "__make_array__ ( " + line.substr( 0, split ) + " , " +
                   line.substr( split + 1, last - split - 1 ) + " , " +
                   motor::to_string( end - i - 2 );
            for( size_t j = i + 2; j < end; ++j )
            {
                std::string_view arg( statements[ j ] );
                if( arg.starts_with( ',' ) ) arg.remove_prefix( 1 );
                if( arg.starts_with( ' ' ) ) arg.remove_prefix( 1 );
                line += " , ";
                line += arg;
            }
            line += "  ) ";
            i = end;
        }

        if( line == ";" && written != 0 )
        {
            size_t first = written - 1;
            while( first > 0 && statements[ first ].front() != '}' )
            {
                auto const & prev = statements[ first - 1 ];
                if( prev == "{" || prev == "}" || prev.find( ';' ) != motor::string_t::npos ||
                    prev.starts_with( "open " ) )
                    break;
                --first;
            }
            for( size_t j = first + 1; j < written; ++j )
            {
                statements[ first ] += ' ';
                statements[ first ] += statements[ j ];
            }
            statements[ first ] += " ;";
            written = first + 1;
        }
        else
        {
            if( &line != &statements[ written ] ) statements[ written ] = std::move( line );
            ++written;
        }
    }
    statements.resize( written );

    // A control expression can be followed by a single unbraced statement.
    for( size_t i = 0; i + 1 < statements.size(); ++i )
    {
        if( !statements[ i ].ends_with( ')' ) || statements[ i + 1 ] == "{" ) continue;
        statements[ i ] += ' ';
        statements[ i ] += statements[ i + 1 ];
        statements.erase( statements.begin() + i + 1 );
    }
}

// Recognize the same space-delimited literals as the generators expect.
// Copy the original digits so precision and leading zeros survive translation.
void_t replace_numbers( motor::string_ref_t line, motor::string_ref_t scratch )
{
    std::string_view const text( line );
    scratch.clear();
    size_t copied = 0;
    size_t pos = text.find( ' ' );
    while( pos != std::string_view::npos )
    {
        size_t const start = pos + 1;
        pos = text.find( ' ', start );
        if( pos == std::string_view::npos ) break;
        auto const word = text.substr( start, pos - start );
        std::string_view marker;
        auto whole = word;
        std::string_view fraction;
        if( word == "true" || word == "false" )
            marker = "__bool__";
        else
        {
            auto const digits = word.find_first_not_of( "0123456789" );
            if( word.empty() || digits == 0 ) continue;
            whole = word.substr( 0, digits );
            if( digits == std::string_view::npos )
                marker = "__int__";
            else if( word.find_first_not_of( 'u', digits ) == std::string_view::npos )
                marker = "__uint__";
            else if( word[ digits ] == '.' )
            {
                fraction = word.substr( digits + 1 );
                if( fraction.ends_with( 'f' ) ) fraction.remove_suffix( 1 );
                if( fraction.empty() ||
                    fraction.find_first_not_of( "0123456789" ) != std::string_view::npos )
                    continue;
                marker = "__float__";
            }
            else
                continue;
        }

        scratch += text.substr( copied, start - copied );
        scratch += marker;
        scratch += " ( ";
        scratch += whole;
        if( !fraction.empty() )
        {
            scratch += " , ";
            scratch += fraction;
        }
        scratch += " )";
        copied = pos;
    }
    if( copied == 0 ) return;
    scratch += text.substr( copied );
    line.swap( scratch );
}

void_t replace_buildins( parser::statements_ref_t statements )
{
    for( size_t i = 0; i < size_t( buildin_type::num_build_ins ); ++i )
    {
        auto const bi = get_build_in( buildin_type( i ) );
        if( bi.t == buildin_type::unknown ) continue;
        std::string_view const name( bi._fname );
        for( auto & line : statements )
        {
            size_t pos = line.find( name );
            while( pos != motor::string_t::npos )
            {
                size_t const end = pos + name.size();
                if( ( pos == 0 || line[ pos - 1 ] == ' ' ) && end + 1 < line.size() &&
                    line[ end ] == ' ' && line[ end + 1 ] == '(' )
                {
                    line.replace( pos, name.size(), bi._opcode );
                }
                pos = line.find( name, pos + 1 );
            }
        }
    }
}

// Validate nesting while positions still refer to the normalized input.
bool_t balanced( std::string_view const source, char_t const open, char_t const close )
{
    size_t depth = 0;
    for( char_t const c : source )
    {
        if( c == open )
            ++depth;
        else if( c == close )
        {
            if( depth == 0 ) return false;
            --depth;
        }
    }
    return depth == 0;
}

bool_t is_logical_operator_char( char_t const c )
{
    return c == '&' || c == '|';
}

void_t insert_spaces( motor::string_ref_t s, bool_t const test_operators )
{
    if( s.size() <= 2 ) return;

    // test operators
    if( test_operators )
    {
        char_t const operators[] = { '+', '-', '*', '\'', '/', '<', '>', '/', '!', '=' };

        size_t const num_ops = sizeof( operators );

        auto const test_insert = [ & ]( motor::string_in_t aline, size_t const ic, size_t const io )
        {
            char_t const cur = aline[ ic ];
            if( cur == ' ' ) return false;

            // Keep && and || intact, even next to a unary operator in e.g. a&&!b.
            if( is_logical_operator_char( cur ) ) return cur != aline[ io ];

            for( size_t o = 0; o < num_ops; ++o )
            {
                if( cur != operators[ o ] ) continue;

                char_t const other = aline[ io ];
                for( size_t o2 = 0; o2 < num_ops; ++o2 )
                {
                    if( other == operators[ o2 ] ) return false;
                }
                return true;
            }
            return false;
        };

        // @note here we test previous and next first so
        // we can start at 1 and end at -1
        for( size_t i = 1; i < s.size() - 1; ++i )
        {
            if( s[ i ] == ' ' ) continue;

            // before
            if( test_insert( s, i - 1, i ) )
            {
                s.insert( i, 1, ' ' );
                ++i;
            }

            // behind
            if( test_insert( s, i + 1, i ) )
            {
                s.insert( i + 1, 1, ' ' );
                ++i;
            }
        }
    }

    // test other characters which need whitespaces
    {
        char_t const specials[] = { ',', ':', '[', ']', '(', ')', ';' };

        size_t const num_spec = sizeof( specials );

        for( size_t i = 0; i < s.size() - 1; ++i )
        {
            char_t const cur = s[ i + 0 ];
            char_t const nxt = s[ i + 1 ];

            if( cur == ' ' ) continue;

            for( size_t o = 0; o < num_spec; ++o )
            {
                // behind
                if( cur == specials[ o ] && nxt != ' ' )
                {
                    s.insert( ++i, 1, ' ' );
                    break;
                }

                // before
                if( nxt != specials[ o ] ) continue;

                s.insert( ++i, 1, ' ' );

                break;
            }
        }
    }
}

void_t replace_operators( parser::statements_ref_t ss )
{
    struct repl
    {
        std::string_view what;
        std::string_view with;

        // a + b -> false
        // a /= b -> false
        // ++a -> true
        // ^b -> true
        bool_t single = false;
    };

    motor::string_t replacement;
    auto const do_replacement = [ &replacement ](
                                    motor::string_ref_t line, repl const & r, auto const & is_stop )
    {
        size_t off = 0;
        while( true )
        {
            size_t const p0 = line.find( r.what, off );
            if( p0 == std::string::npos ) break;

            std::string_view const text( line );
            size_t begin = 0;
            size_t end = p0 + r.what.size();

            // Skip balanced subexpressions while locating the two arguments.
            size_t depth = 0;
            for( size_t i = p0; i > 0; )
            {
                char_t const c = text[ --i ];
                if( c == ')' )
                    ++depth;
                else if( c == '(' )
                    --depth;
                if( is_stop( c, depth ) )
                {
                    begin = i + 2;
                    break;
                }
            }

            depth = 0;
            while( end < text.size() )
            {
                char_t const c = text[ end ];
                if( c == '(' )
                    ++depth;
                else if( c == ')' )
                    --depth;
                if( is_stop( c, depth ) ) break;
                ++end;
            }

            size_t const right = p0 + r.what.size() + 1;
            auto const lhs =
                p0 > begin + 1 ? text.substr( begin, p0 - begin - 1 ) : std::string_view{};
            auto const rhs =
                end > right + 1 ? text.substr( right, end - right - 1 ) : std::string_view{};

            // A binary + or - is handled later, after the unary operators.
            if( !r.single || lhs.empty() || rhs.empty() )
            {
                replacement = r.with;
                if( r.single && !lhs.empty() )
                {
                    replacement.pop_back();
                    replacement += "_post:";
                }
                replacement += " ( ";
                replacement += lhs;
                if( !lhs.empty() && !rhs.empty() ) replacement += " , ";
                replacement += rhs;
                replacement += " ) ";
                line.replace( begin, end - begin, replacement );
            }

            // find another
            off = p0 + 1;
        }
    };

    // Expand returns before assignments, comparisons and arithmetic.
    for( auto & line : ss )
    {
        do_replacement(
            line, { "return", ":ret:" }, []( char_t const c, size_t const ) { return c == ';'; } );
    }

    // Match compound operators before their single-character forms.
    {
        static constexpr repl assignments[] = { { "*=", ":mul_asg:" }, { "/=", ":div_asg:" },
            { "+=", ":add_asg:" }, { "-=", ":sub_asg:" } };
        static constexpr repl comparisons[] = {
            { "<=", ":leq:" }, { ">=", ":geq:" }, { "!=", ":neq:" }, { "==", ":eqeq:" } };

        auto const is_assignment_stop = []( char_t const c, size_t const depth )
        {
            return depth == size_t( -1 ) || ( depth == 0 && ( c == ';' || c == ',' ) );
        };

        auto const is_comparison_stop = [ & ]( char_t const c, size_t const depth )
        {
            return is_assignment_stop( c, depth ) ||
                   ( depth == 0 && is_logical_operator_char( c ) );
        };

        for( auto & line : ss )
        {
            for( auto const & r : assignments )
            {
                do_replacement( line, r, is_assignment_stop );
            }
            for( auto const & r : comparisons )
            {
                do_replacement( line, r, is_comparison_stop );
            }
        }
    }

    // Keep the order used by the MSL generators.
    {
        static constexpr repl repls[] = { { "++", ":inc:", true }, { "--", ":dec:", true },
            { "+", ":plus:", true }, { "-", ":minus:", true },
            { "*", ":mmul:" }, // math multiplication
            { "'", ":cmul:" }, // component-wise multiplication
            { "/", ":div:" }, { "+", ":add:" }, { "-", ":sub:" }, { ">>", ":rs:" },
            { "<<", ":ls:" }, { "<", ":lt:" }, { ">", ":gt:" }, { "&&", ":land:" },
            { "||", ":lor:" } };

        auto const is_stop = []( char_t const t, size_t const l )
        {
            if( l == size_t( -1 ) ) return true;
            if( l != 0 ) return false;
            if( t == '*' || t == '/' || t == '+' || t == '-' || t == '=' || t == ';' || t == ',' ||
                t == '>' || t == '<' || is_logical_operator_char( t ) )
                return true;
            return false;
        };

        for( auto & line : ss )
        {
            if( line.find( "config " ) != std::string::npos ) continue;
            if( line.find( "tex2d_t " ) != std::string::npos ) continue;

            for( auto const & r : repls )
            {
                do_replacement( line, r, is_stop );
            }
        }
    }
}

} // namespace

post_parse::document_t parser::process( motor::string_cref_t file ) noexcept
{
    return process( motor::string_t( file ) );
}

post_parse::document_t parser::process( motor::string_rref_t file ) noexcept
{
    if( !normalize( file ) )
    {
        motor::log::global_t::error( "[parser] : unterminated comment in [" + _name + "]" );
        return {};
    }
    if( !balanced( file, '{', '}' ) || !balanced( file, '(', ')' ) )
    {
        motor::log::global_t::error( "[parser] : unbalanced delimiters in [" + _name + "]" );
        return {};
    }

    motor::core::document document;
    {
        auto statements = scan( file );
        repackage( statements );

        // Array initializers and texture defaults need their original delimiters.
        motor::string_t scratch;
        for( auto & line : statements )
        {
            if( line.find( "config " ) == motor::string_t::npos )
            {
                bool_t const texture = line.find( "tex1d_t " ) != motor::string_t::npos ||
                                       line.find( "tex2d_t " ) != motor::string_t::npos ||
                                       line.find( "tex3d_t " ) != motor::string_t::npos;
                insert_spaces( line, !texture );
            }
            replace_numbers( line, scratch );
        }
        replace_operators( statements );
        replace_buildins( statements );
        // A space starts at most one more token, including on lines with repeated spaces.
        size_t bytes = 0;
        size_t tokens = 0;
        for( auto const & line : statements )
        {
            bytes += line.size();
            tokens += 1 + std::count( line.data(), line.data() + line.size(), ' ' );
        }
        document.reserve( bytes, statements.size(), tokens );
        for( auto const & line : statements )
        {
            if( !line.empty() ) document.println( line );
        }
    }

    // Read the finished document directly, including lookahead across statements.
    return read_document( document );
}
