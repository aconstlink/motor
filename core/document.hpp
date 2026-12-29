// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include <motor/std/string>
#include <motor/std/vector>

#include <algorithm>
#include <cassert>
#include <cstring>
#include <functional>
#include <string_view>
#include <utility>

namespace motor
{
namespace core
{
class document
{
    motor_this_typedefs( document );

  private:

    struct token
    {
        size_t start;
        size_t length;
    };

    struct line
    {
        size_t start;
        size_t length;
        size_t indent;
        size_t first_token;
        size_t num_token;
    };

    // Offsets remain valid when the text or the index arrays grow.
    motor::string_t _text;
    motor::vector< line > _lines;
    motor::vector< token > _tokens;
    size_t _indent = 0;
    size_t _source_lines = 0;

  public:

    // The owner must outlive the view and must not be moved or reassigned.
    // A write or reserve may invalidate returned string_views. Reacquire them from the view.
    class line_view
    {
        friend class document;
        document const * _doc = nullptr;
        size_t _index = 0;

        line_view() noexcept = default;
        line_view( document const * const doc, size_t const index ) noexcept
            : _doc( doc ), _index( index )
        {
        }

      public:

        std::string_view get_line( void_t ) const noexcept
        {
            if( !_doc ) return {};
            auto const & l = _doc->_lines[ _index ];
            return { _doc->_text.data() + l.start, l.length };
        }

        size_t get_num_tokens( void_t ) const noexcept
        {
            return _doc ? _doc->_lines[ _index ].num_token : 0;
        }

        std::string_view get_token( size_t const index ) const noexcept
        {
            if( !_doc ) return {};
            auto const & l = _doc->_lines[ _index ];
            if( index >= l.num_token ) return {};
            auto const & t = _doc->_tokens[ l.first_token + index ];
            return { _doc->_text.data() + t.start, t.length };
        }

        size_t indent( void_t ) const noexcept
        {
            return _doc ? _doc->_lines[ _index ].indent : 0;
        }
    };

    class section_guard
    {
        document * _doc;

      public:

        section_guard( document * const owner ) noexcept : _doc( owner )
        {
            assert( _doc != nullptr );
            _doc->section_open();
        }

        ~section_guard( void_t ) noexcept
        {
            _doc->section_close();
        }
    };

    document( void_t ) noexcept = default;

    // Index the original buffer. Line views exclude LF and CRLF, and a final
    // line terminator does not create an additional empty line.
    document( motor::string_t text ) noexcept : _text( std::move( text ) )
    {
        size_t const size = _text.size();
        if( size == 0 ) return;

        auto const * const data = _text.data();
        size_t const newlines = std::count( data, data + size, '\n' );
        _lines.reserve( newlines + size_t( data[ size - 1 ] != '\n' ) );

        size_t start = 0;
        while( start < size )
        {
            size_t const end = size_t( std::find( data + start, data + size, '\n' ) - data );
            bool_t const crlf = end < size && end > start && data[ end - 1 ] == '\r';
            _lines.push_back( { start, end - start - size_t( crlf ), 0, 0, 0 } );
            index_tokens< true >( _lines.back() );
            start = end + 1;
        }
        _source_lines = _lines.size();
    }

    document( this_rref_t ) noexcept = default;
    this_ref_t operator=( this_rref_t ) noexcept = default;

    // Input files skip blank lines. Compact whitespace in the owned buffer, keeping a
    // separator between lines for readers that parse numbers from a token's data().
    static this_t from_normalized_text( motor::string_t text ) noexcept
    {
        this_t doc;
        size_t const size = text.size();
        if( size == 0 ) return doc;

        auto * const data = text.data();
        size_t const newlines = std::count( data, data + size, '\n' );
        doc._lines.reserve( newlines + size_t( data[ size - 1 ] != '\n' ) );

        size_t read = 0;
        size_t write = 0;
        size_t token_count = 0;
        while( read < size )
        {
            size_t const start = write;
            size_t indent = 0;
            bool_t space = false;
            while( read < size && data[ read ] != '\n' )
            {
                char_t const c = data[ read++ ];
                if( c == ' ' || c == '\t' || c == '\r' )
                {
                    if( write == start && c == '\t' ) ++indent;
                    space = true;
                    continue;
                }

                if( write == start || space )
                {
                    if( write != start ) data[ write++ ] = ' ';
                    ++token_count;
                    space = false;
                }
                data[ write++ ] = c;
            }

            bool_t const has_newline = read < size;
            if( has_newline ) ++read;
            if( write == start ) continue;
            doc._lines.push_back( { start, write - start, indent, 0, 0 } );
            if( has_newline ) data[ write++ ] = '\n';
        }
        text.resize( write );
        doc._text = std::move( text );

        doc._tokens.reserve( token_count );
        for( auto & l : doc._lines ) doc.index_tokens( l );
        return doc;
    }

    // Absolute capacities. Appends beyond them use the containers' geometric growth.
    this_ref_t reserve( size_t const bytes, size_t const lines, size_t const tokens ) noexcept
    {
        _text.reserve( bytes );
        _lines.reserve( lines );
        _tokens.reserve( tokens );
        return *this;
    }

    size_t get_num_lines( void_t ) const noexcept
    {
        return _lines.size();
    }

    // Out-of-range lookahead yields an empty view, including for an empty document.
    line_view get_line( size_t const index ) const noexcept
    {
        if( index >= _lines.size() ) return {};
        return line_view( this, index );
    }

    using line_string_funk_t = std::function< void_t( std::string_view const & ) >;
    void_t for_each_line( line_string_funk_t const & f ) const noexcept
    {
        for( size_t i = 0; i < _lines.size(); ++i ) f( get_line( i ).get_line() );
    }

    using line_view_funk_t = std::function< void_t( line_view const & ) >;
    void_t for_each_line( line_view_funk_t const & f ) const noexcept
    {
        for( size_t i = 0; i < _lines.size(); ++i ) f( get_line( i ) );
    }

    using for_each_token_funk_t =
        std::function< void_t( size_t const, size_t const, std::string_view const & ) >;

    void_t for_each_token( for_each_token_funk_t const & funk ) const noexcept
    {
        for( size_t i = 0; i < _lines.size(); ++i )
        {
            auto const view = get_line( i );
            for( size_t j = 0; j < view.get_num_tokens(); ++j )
            {
                funk( i, j, view.get_token( j ) );
            }
        }
    }

    this_ref_t section_open( void_t ) noexcept
    {
        ++_indent;
        return *this;
    }

    this_ref_t section_close( void_t ) noexcept
    {
        assert( _indent > 0 );
        --_indent;
        return *this;
    }

    // Preserve the supplied text, including blank lines and multiple spaces in MSL.
    this_ref_t println( char_cptrc_t text, size_t const len = size_t( -1 ) ) noexcept
    {
        size_t const length = len == size_t( -1 ) ? std::strlen( text ) : len;
        size_t const start = _text.size();
        if( length != 0 ) _text.append( text, length );
        _lines.push_back( { start, length, _indent, 0, 0 } );
        index_tokens( _lines.back() );
        return *this;
    }

    this_ref_t println( motor::string_in_t text ) noexcept
    {
        return println( text.data(), text.size() );
    }

    this_ref_t println_if( std::string_view const text, bool_t const cond ) noexcept
    {
        if( !cond ) return *this;
        return println( text.data(), text.size() );
    }

    motor::string_t to_string( void_t ) const noexcept
    {
        // Keep the original text verbatim, then format any appended lines.
        if( _source_lines >= _lines.size() ) return _text;

        motor::string_t result;
        result.reserve( _text.size() + _lines.size() );
        if( _source_lines != 0 )
        {
            result.append( _text.data(), _lines[ _source_lines ].start );
            if( !result.empty() && result.back() != '\n' ) result += '\n';
        }
        for( size_t i = _source_lines; i < _lines.size(); ++i )
        {
            auto const view = get_line( i );
            if( view.get_num_tokens() != 0 ) result.append( view.indent(), '\t' );
            for( size_t j = 0; j < view.get_num_tokens(); ++j )
            {
                if( j != 0 ) result += ' ';
                result += view.get_token( j );
            }
            result += '\n';
        }
        return result;
    }

  private:

    template < bool_t Source = false >
    void_t index_tokens( line & l ) noexcept
    {
        auto const separator = []( char_t const c )
        {
            return c == ' ' || ( Source && ( c == '\t' || c == '\r' ) );
        };
        auto const * const data = _text.data();
        size_t const end = l.start + l.length;
        l.first_token = _tokens.size();

        size_t i = l.start;
        while( i < end )
        {
            while( i < end && separator( data[ i ] ) )
            {
                if constexpr( Source )
                {
                    if( _tokens.size() == l.first_token && data[ i ] == '\t' ) ++l.indent;
                }
                ++i;
            }
            size_t const start = i;
            while( i < end && !separator( data[ i ] ) ) ++i;
            if( i > start ) _tokens.push_back( { start, i - start } );
        }
        l.num_token = _tokens.size() - l.first_token;
    }
};
} // namespace core
} // namespace motor
