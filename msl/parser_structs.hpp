// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "api.h"
#include "typedefs.h"
#include "symbol.hpp"
#include "enums.hpp"
#include "default_variable.hpp"

#include <motor/std/vector>
#include <motor/std/string>

#include <cstdlib>
#include <cstring>

namespace motor
{
namespace msl
{
//*******************************************************************************************
namespace parse
{
using variable_default_values_t = motor::vector< std::pair< motor::string_t, motor::string_t > >;

struct config
{
    struct render_states
    {
        motor::vector< motor::string_t > lines;
    };
    motor::vector< render_states > rstates;

    struct code
    {
        motor::vector< motor::string_t > versions;
        motor::vector< motor::string_t > lines;
    };

    // geometry shader in/out primitive types
    struct primitive_decl
    {
        motor::string_t flow_qualifier;
        motor::string_t primitive_type;
        motor::string_t attributes;
    };

    struct variable
    {
        motor::string_t flow_qualifier;
        motor::string_t type;
        motor::string_t name;
        motor::string_t binding;
        motor::string_t line;
        variable_default_values_t default_value;
    };

    struct shader
    {
        motor::string_t type;
        motor::vector< primitive_decl > prim_decls;
        motor::vector< variable > variables;
        motor::vector< code > codes;
    };
    motor::vector< shader > shaders;

    motor::string_t name;
};
motor_typedef( config );
motor_typedefs( motor::vector< config_t >, configs );

struct library
{
    struct lib_function
    {
        motor::string_t sig;
        motor::vector< motor::string_t > body;
    };
    motor::vector< lib_function > functions;

    struct variable
    {
        motor::string_t type;
        motor::string_t name;
        motor::string_t value;
        motor::string_t line;
    };

    motor::vector< variable > variables;
    motor::vector< motor::string_t > names;
};
motor_typedef( library );
motor_typedefs( motor::vector< library_t >, libraries );
} // namespace parse

//*******************************************************************************************
namespace post_parse
{
struct used_buildin
{
    size_t line;
    size_t token;
    motor::msl::build_in_t bi;
};
motor_typedef( used_buildin );
motor_typedefs( motor::vector< used_buildin_t >, used_buildins );

// ***********************************************
struct config
{
    struct shader
    {
        struct primitive_decl
        {
            motor::msl::flow_qualifier fq;
            motor::msl::primitive_decl_type pdt;
            size_t max_vertices; // output
        };
        motor_typedef( primitive_decl );
        motor::vector< primitive_decl > primitive_decls;

        struct variable
        {
            motor::msl::flow_qualifier fq;
            motor::msl::type_t type;
            motor::string_t name;
            motor::msl::binding binding;
            motor::string_t line;
            size_t def_val;
        };
        motor_typedef( variable );
        motor::vector< variable > variables;

        struct code
        {
            motor::msl::language_class version;
            motor::vector< motor::string_t > lines;
            used_buildins_t buildins;
        };
        motor_typedef( code );
        motor::vector< code > codes;

        symbols_t deps;

        shader_type type;
    };
    motor_typedef( shader );

    motor::vector< shader > shaders;
    motor::vector< motor::msl::idefault_value_mtr_t > def_values;

    motor::string_t name;

    config( void_t ) noexcept {}

    config( config const & rhv ) noexcept : shaders( rhv.shaders ), name( rhv.name )
    {
        for( auto * ptr : def_values ) motor::release( motor::move( ptr ) );

        def_values.resize( rhv.def_values.size() );

        size_t i = size_t( -1 );
        for( auto * ptr : rhv.def_values ) def_values[ ++i ] = motor::share( ptr );
    }

    config( config && rhv ) noexcept
        : shaders( std::move( rhv.shaders ) ), name( std::move( rhv.name ) )
    {
        for( auto * ptr : def_values ) motor::release( motor::move( ptr ) );
        def_values = std::move( rhv.def_values );
    }

    config & operator=( config const & rhv ) noexcept
    {
        shaders = rhv.shaders;
        name = rhv.name;

        for( auto * ptr : def_values ) motor::release( motor::move( ptr ) );

        def_values.resize( rhv.def_values.size() );

        size_t i = size_t( -1 );
        for( auto * ptr : rhv.def_values ) def_values[ ++i ] = motor::share( ptr );

        return *this;
    }
    config & operator=( config && rhv ) noexcept
    {
        shaders = std::move( rhv.shaders );
        name = std::move( rhv.name );

        for( auto * ptr : def_values ) motor::release( motor::move( ptr ) );
        def_values = std::move( rhv.def_values );
        return *this;
    }
    ~config( void_t ) noexcept
    {
        for( auto * ptr : def_values ) motor::release( motor::move( ptr ) );
    }
};
motor_typedef( config );
motor_typedefs( motor::vector< config >, configs );

// ***********************************************
struct library
{
    struct fragment
    {
        motor::msl::signature_t sig;

        // more accurately, the code lines
        motor::vector< motor::string_t > fragments;
        used_buildins_t buildins;

        symbols_t deps;

        motor::msl::symbol_t sym_long;

        bool_t operator==( fragment const & other ) const
        {
            if( sym_long != other.sym_long ) return false;
            return sig == other.sig;
        }
    };
    motor_typedef( fragment );
    motor_typedefs( motor::vector< fragment >, fragments );
    fragments_t fragments;

    struct variable
    {
        motor::msl::symbol_t sym_long;

        motor::msl::type_t type;
        motor::string_t name;
        motor::string_t value;
        motor::string_t line;

        bool_t operator==( variable const & rhv ) const
        {
            return sym_long == rhv.sym_long;
        }

        bool_t operator!=( variable const & rhv ) const
        {
            return sym_long != rhv.sym_long;
        }
    };
    motor_typedef( variable );
    motor_typedefs( motor::vector< variable >, variables );

    variables_t variables;

    // @todo not required
    // motor::vector< motor::string_t > names ;
};
motor_typedef( library );
motor_typedefs( motor::vector< library_t >, libraries );

struct MOTOR_MSL_API document
{
    // the use statement in the file
    // at the moment, only one use statement
    // can be used in a file.
    symbol_t use_config;
    configs_t configs;
    libraries_t libraries;

    libraries_t find_all( motor::msl::symbol_cref_t sym ) const noexcept
    {
        libraries_t ret;

        for( auto const & l : libraries )
        {
            for( auto const & s : l.fragments )
            {
                if( sym == s.sym_long )
                {
                    ret.emplace_back( l );
                }
            }

            // if shader found, it can not be a variable anymore
            if( ret.size() > 0 ) continue;

            for( auto const & v : l.variables )
            {
                if( sym == v.sym_long )
                {
                    ret.emplace_back( l );
                }
            }
        }

        return std::move( ret );
    }
};
motor_typedef( document );
} // namespace post_parse

static motor::msl::idefault_value_mtr_t create_default_value(
    motor::msl::type const t, motor::msl::parse::variable_default_values_t const & values ) noexcept
{
    if( values.empty() ) return nullptr;
    auto const & first = values.front().second;
    auto const component = [ & ]( size_t const i )
    {
        return float_t( std::atof( values[ i ].second.c_str() ) );
    };

    if( t == type::as_bool() )
    {
        return motor::shared( generic_default_value< bool_t >( first == "true" ) );
    }
    if( t == type::as_float() )
    {
        return motor::shared( float_dv_t( component( 0 ) ) );
    }
    if( t == type::as_int() )
    {
        return motor::shared( int_dv_t( std::atoi( first.c_str() ) ) );
    }
    if( t == type::as_uint() )
    {
        return motor::shared( uint_dv_t( uint_t( std::atol( first.c_str() ) ) ) );
    }
    if( t == type::as_vec2( type_base::tfloat ) && values.size() >= 2 )
    {
        return motor::shared(
            vec2f_dv_t( motor::math::vec2f_t( component( 0 ), component( 1 ) ) ) );
    }
    if( t == type::as_vec3( type_base::tfloat ) && values.size() >= 3 )
    {
        return motor::shared(
            vec3f_dv_t( motor::math::vec3f_t( component( 0 ), component( 1 ), component( 2 ) ) ) );
    }
    if( t == type::as_vec4( type_base::tfloat ) && values.size() >= 4 )
    {
        return motor::shared( vec4f_dv_t( motor::math::vec4f_t(
            component( 0 ), component( 1 ), component( 2 ), component( 3 ) ) ) );
    }
    if( t == type::as_tex1d() || t == type::as_tex2d() )
    {
        auto const tag =
            t == type::as_tex1d() ? texture_tag_dv::type::tex1d : texture_tag_dv::type::tex2d;
        return motor::shared( texture_dv_t( texture_tag_dv{ tag, first } ) );
    }
    return nullptr;
}
} // namespace msl
} // namespace motor
