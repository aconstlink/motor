// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "es3.h"

#include <motor/graphics/shader/msl_bridge.hpp>
#include <motor/log/global.h>
#include <motor/memory/global.h>
#include <motor/msl/database.hpp>
#include <motor/msl/dependency_resolver.hpp>
#include <motor/msl/generators/essl3_generator.h>
#include <motor/msl/generators/generator.h>
#include <motor/msl/parser.h>
#include <motor/std/hash_map>

#include <Windows.h>
#include <GLES3/gl3.h>
#include <algorithm>
#include <bit>
#include <climits>
#include <cstdint>
#include <cstring>

namespace motor::platform::gen4
{
namespace g = motor::graphics;

namespace
{
constexpr size_t invalid_id = size_t( -1 );

g::result fail( motor::string_in_t message ) noexcept
{
    motor::log::global_t::error( "[es3] " + message );
    return g::result::failed;
}

// Resolve against the DLL paired with this EGL context. Desktop GL has its own dispatch.
struct es3_api
{
    decltype( &glGetError ) GetError = nullptr;
    decltype( &glGetIntegerv ) GetIntegerv = nullptr;
    decltype( &glBindVertexArray ) BindVertexArray = nullptr;
    decltype( &glDeleteVertexArrays ) DeleteVertexArrays = nullptr;
    decltype( &glGenVertexArrays ) GenVertexArrays = nullptr;
    decltype( &glGenBuffers ) GenBuffers = nullptr;
    decltype( &glBindBuffer ) BindBuffer = nullptr;
    decltype( &glBufferData ) BufferData = nullptr;
    decltype( &glDeleteBuffers ) DeleteBuffers = nullptr;
    decltype( &glEnableVertexAttribArray ) EnableVertexAttribArray = nullptr;
    decltype( &glDisableVertexAttribArray ) DisableVertexAttribArray = nullptr;
    decltype( &glVertexAttribPointer ) VertexAttribPointer = nullptr;
    decltype( &glBindBufferBase ) BindBufferBase = nullptr;
    decltype( &glBeginTransformFeedback ) BeginTransformFeedback = nullptr;
    decltype( &glEndTransformFeedback ) EndTransformFeedback = nullptr;
    decltype( &glTransformFeedbackVaryings ) TransformFeedbackVaryings = nullptr;
    decltype( &glGetTransformFeedbackVarying ) GetTransformFeedbackVarying = nullptr;
    decltype( &glDrawArrays ) DrawArrays = nullptr;
    decltype( &glDrawElements ) DrawElements = nullptr;
    decltype( &glCreateShader ) CreateShader = nullptr;
    decltype( &glShaderSource ) ShaderSource = nullptr;
    decltype( &glCompileShader ) CompileShader = nullptr;
    decltype( &glGetShaderiv ) GetShaderiv = nullptr;
    decltype( &glGetShaderInfoLog ) GetShaderInfoLog = nullptr;
    decltype( &glDeleteShader ) DeleteShader = nullptr;
    decltype( &glCreateProgram ) CreateProgram = nullptr;
    decltype( &glAttachShader ) AttachShader = nullptr;
    decltype( &glLinkProgram ) LinkProgram = nullptr;
    decltype( &glGetProgramiv ) GetProgramiv = nullptr;
    decltype( &glGetProgramInfoLog ) GetProgramInfoLog = nullptr;
    decltype( &glDeleteProgram ) DeleteProgram = nullptr;
    decltype( &glUseProgram ) UseProgram = nullptr;
    decltype( &glGetActiveAttrib ) GetActiveAttrib = nullptr;
    decltype( &glGetAttribLocation ) GetAttribLocation = nullptr;
    decltype( &glGetActiveUniform ) GetActiveUniform = nullptr;
    decltype( &glGetUniformLocation ) GetUniformLocation = nullptr;
    decltype( &glUniform1fv ) Uniform1fv = nullptr;
    decltype( &glUniform2fv ) Uniform2fv = nullptr;
    decltype( &glUniform3fv ) Uniform3fv = nullptr;
    decltype( &glUniform4fv ) Uniform4fv = nullptr;
    decltype( &glUniformMatrix4fv ) UniformMatrix4fv = nullptr;
    decltype( &glUniform1i ) Uniform1i = nullptr;
    decltype( &glActiveTexture ) ActiveTexture = nullptr;
    decltype( &glGenTextures ) GenTextures = nullptr;
    decltype( &glBindTexture ) BindTexture = nullptr;
    decltype( &glTexImage2D ) TexImage2D = nullptr;
    decltype( &glTexImage3D ) TexImage3D = nullptr;
    decltype( &glTexSubImage2D ) TexSubImage2D = nullptr;
    decltype( &glTexParameteri ) TexParameteri = nullptr;
    decltype( &glPixelStorei ) PixelStorei = nullptr;
    decltype( &glDeleteTextures ) DeleteTextures = nullptr;
    decltype( &glGetStringi ) GetStringi = nullptr;
    decltype( &glGenFramebuffers ) GenFramebuffers = nullptr;
    decltype( &glDeleteFramebuffers ) DeleteFramebuffers = nullptr;
    decltype( &glBindFramebuffer ) BindFramebuffer = nullptr;
    decltype( &glFramebufferTexture2D ) FramebufferTexture2D = nullptr;
    decltype( &glCheckFramebufferStatus ) CheckFramebufferStatus = nullptr;
    decltype( &glDrawBuffers ) DrawBuffers = nullptr;
    decltype( &glReadBuffer ) ReadBuffer = nullptr;
    decltype( &glTexStorage2D ) TexStorage2D = nullptr;
    decltype( &glClearColor ) ClearColor = nullptr;
    decltype( &glClearDepthf ) ClearDepthf = nullptr;
    decltype( &glClear ) Clear = nullptr;
    decltype( &glViewport ) Viewport = nullptr;
    decltype( &glEnable ) Enable = nullptr;
    decltype( &glDisable ) Disable = nullptr;
    decltype( &glDepthFunc ) DepthFunc = nullptr;
    decltype( &glDepthMask ) DepthMask = nullptr;
    decltype( &glFrontFace ) FrontFace = nullptr;
    decltype( &glCullFace ) CullFace = nullptr;
    decltype( &glScissor ) Scissor = nullptr;
    decltype( &glBlendEquation ) BlendEquation = nullptr;
    decltype( &glBlendFunc ) BlendFunc = nullptr;

    static constexpr GLint target_limit = 8;
    size_t max_targets = 0;
    uint_t max_texture_size = 0;
    uint_t max_array_layers = 0;
    GLint max_feedback_components = 0;
    bool_t float_linear = false;

    bool_t load( HMODULE const module ) noexcept
    {
        if( module == nullptr ) return false;
#define MOTOR_ES3_LOAD( name )                                                                     \
    name = std::bit_cast< decltype( name ) >( GetProcAddress( module, "gl" #name ) );              \
    if( name == nullptr )                                                                          \
    {                                                                                              \
        fail( "Missing gl" #name );                                                                \
        return false;                                                                              \
    }
        MOTOR_ES3_LOAD( GetError )
        MOTOR_ES3_LOAD( GetIntegerv )
        MOTOR_ES3_LOAD( BindVertexArray )
        MOTOR_ES3_LOAD( DeleteVertexArrays )
        MOTOR_ES3_LOAD( GenVertexArrays )
        MOTOR_ES3_LOAD( GenBuffers )
        MOTOR_ES3_LOAD( BindBuffer )
        MOTOR_ES3_LOAD( BufferData )
        MOTOR_ES3_LOAD( DeleteBuffers )
        MOTOR_ES3_LOAD( EnableVertexAttribArray )
        MOTOR_ES3_LOAD( DisableVertexAttribArray )
        MOTOR_ES3_LOAD( VertexAttribPointer )
        MOTOR_ES3_LOAD( BindBufferBase )
        MOTOR_ES3_LOAD( BeginTransformFeedback )
        MOTOR_ES3_LOAD( EndTransformFeedback )
        MOTOR_ES3_LOAD( TransformFeedbackVaryings )
        MOTOR_ES3_LOAD( GetTransformFeedbackVarying )
        MOTOR_ES3_LOAD( DrawArrays )
        MOTOR_ES3_LOAD( DrawElements )
        MOTOR_ES3_LOAD( CreateShader )
        MOTOR_ES3_LOAD( ShaderSource )
        MOTOR_ES3_LOAD( CompileShader )
        MOTOR_ES3_LOAD( GetShaderiv )
        MOTOR_ES3_LOAD( GetShaderInfoLog )
        MOTOR_ES3_LOAD( DeleteShader )
        MOTOR_ES3_LOAD( CreateProgram )
        MOTOR_ES3_LOAD( AttachShader )
        MOTOR_ES3_LOAD( LinkProgram )
        MOTOR_ES3_LOAD( GetProgramiv )
        MOTOR_ES3_LOAD( GetProgramInfoLog )
        MOTOR_ES3_LOAD( DeleteProgram )
        MOTOR_ES3_LOAD( UseProgram )
        MOTOR_ES3_LOAD( GetActiveAttrib )
        MOTOR_ES3_LOAD( GetAttribLocation )
        MOTOR_ES3_LOAD( GetActiveUniform )
        MOTOR_ES3_LOAD( GetUniformLocation )
        MOTOR_ES3_LOAD( Uniform1fv )
        MOTOR_ES3_LOAD( Uniform2fv )
        MOTOR_ES3_LOAD( Uniform3fv )
        MOTOR_ES3_LOAD( Uniform4fv )
        MOTOR_ES3_LOAD( UniformMatrix4fv )
        MOTOR_ES3_LOAD( Uniform1i )
        MOTOR_ES3_LOAD( ActiveTexture )
        MOTOR_ES3_LOAD( GenTextures )
        MOTOR_ES3_LOAD( BindTexture )
        MOTOR_ES3_LOAD( TexImage2D )
        MOTOR_ES3_LOAD( TexImage3D )
        MOTOR_ES3_LOAD( TexSubImage2D )
        MOTOR_ES3_LOAD( TexParameteri )
        MOTOR_ES3_LOAD( PixelStorei )
        MOTOR_ES3_LOAD( DeleteTextures )
        MOTOR_ES3_LOAD( GetStringi )
        MOTOR_ES3_LOAD( GenFramebuffers )
        MOTOR_ES3_LOAD( DeleteFramebuffers )
        MOTOR_ES3_LOAD( BindFramebuffer )
        MOTOR_ES3_LOAD( FramebufferTexture2D )
        MOTOR_ES3_LOAD( CheckFramebufferStatus )
        MOTOR_ES3_LOAD( DrawBuffers )
        MOTOR_ES3_LOAD( ReadBuffer )
        MOTOR_ES3_LOAD( TexStorage2D )
        MOTOR_ES3_LOAD( ClearColor )
        MOTOR_ES3_LOAD( ClearDepthf )
        MOTOR_ES3_LOAD( Clear )
        MOTOR_ES3_LOAD( Viewport )
        MOTOR_ES3_LOAD( Enable )
        MOTOR_ES3_LOAD( Disable )
        MOTOR_ES3_LOAD( DepthFunc )
        MOTOR_ES3_LOAD( DepthMask )
        MOTOR_ES3_LOAD( FrontFace )
        MOTOR_ES3_LOAD( CullFace )
        MOTOR_ES3_LOAD( Scissor )
        MOTOR_ES3_LOAD( BlendEquation )
        MOTOR_ES3_LOAD( BlendFunc )
#undef MOTOR_ES3_LOAD
        GLint version = 0;
        GetIntegerv( GL_MAJOR_VERSION, &version );
        if( version < 3 ) return false;
        GLint colors = 0;
        GLint outputs = 0;
        GLint size = 0;
        GLint layers = 0;
        GetIntegerv( GL_MAX_COLOR_ATTACHMENTS, &colors );
        GetIntegerv( GL_MAX_DRAW_BUFFERS, &outputs );
        GetIntegerv( GL_MAX_TEXTURE_SIZE, &size );
        GetIntegerv( GL_MAX_ARRAY_TEXTURE_LAYERS, &layers );
        GetIntegerv( GL_MAX_TRANSFORM_FEEDBACK_INTERLEAVED_COMPONENTS, &max_feedback_components );
        max_targets = size_t( std::min( { colors, outputs, target_limit } ) );
        max_texture_size = uint_t( size );
        max_array_layers = uint_t( layers );
        GLint extensions = 0;
        GetIntegerv( GL_NUM_EXTENSIONS, &extensions );
        for( GLint i = 0; i < extensions; ++i )
        {
            auto const * const ext = GetStringi( GL_EXTENSIONS, GLuint( i ) );
            if( ext && std::strcmp( reinterpret_cast< char_cptr_t >( ext ),
                           "GL_OES_texture_float_linear" ) == 0 )
            {
                float_linear = true;
                break;
            }
        }
        return GetError() == GL_NO_ERROR;
    }

    g::result check( char const * const operation ) const noexcept
    {
        auto error = GetError();
        if( error == GL_NO_ERROR ) return g::result::ok;
        do
        {
            fail( motor::string_t( operation ) + " failed with GL error " +
                  motor::to_string( error ) );
            error = GetError();
        } while( error != GL_NO_ERROR );
        return g::result::failed;
    }
};

struct vertex_element
{
    g::vertex_attribute semantic;
    GLint components;
    size_t offset;

    bool_t operator==( vertex_element const & ) const noexcept = default;
};

struct geometry
{
    motor::string_t name;
    GLuint vao = 0;
    GLuint vbo = 0;
    GLuint ibo = 0;
    GLenum mode = 0;
    GLenum index_type = 0;
    size_t index_size = 0;
    size_t count = 0;
    size_t vertices = 0;
    GLsizei stride = 0;
    motor::vector< vertex_element > layout;
};

struct attribute
{
    g::vertex_attribute semantic;
    GLuint location;
};

struct uniform
{
    motor::string_t name;
    GLint location;
    GLenum type;
    g::type_struct shape;
    GLenum sampler_target;
};

struct program
{
    motor::string_t name;
    GLuint id = 0;
    motor::vector< attribute > attributes;
    motor::vector< uniform > uniforms;
    motor::vector< vertex_element > outputs;
    bool_t discard = false;
};

struct texture
{
    motor::string_t name;
    GLuint id = 0;
    GLenum target = GL_TEXTURE_2D;
    size_t owner = invalid_id;
};

struct array_texture : texture
{
    GLsizei width = 0;
    GLsizei height = 0;
};

struct streamout
{
    motor::string_t name;
    size_t capacity = 0;
    geometry buffers[ 2 ];
    size_t read = 0;
    bool_t captured = false;

    // Only materialize a texture for shaders that use fetch_data on this stream.
    array_texture view;
    bool_t dirty = false;
};

struct framebuffer
{
    motor::string_t name;
    GLuint id = 0;
    GLsizei width = 0;
    GLsizei height = 0;
    motor::vector< size_t > attachments;
};

struct uniform_value
{
    GLfloat data[ 16 ] = {};
    GLint integer = 0;
    size_t texture_id = invalid_id;
    size_t array_id = invalid_id;
    size_t stream_id = invalid_id;
};

// The app thread can change variable sets once execute_prepare finishes.
struct draw
{
    size_t program_id = invalid_id;
    size_t geometry_id = invalid_id;
    size_t stream_id = invalid_id;
    motor::vector< uniform_value > values;
    bool_t ready = false;
};

template < typename T >
using resources = motor::hash_map< size_t, T >;

template < typename T >
size_t find_name( resources< T > const & entries, motor::string_in_t name ) noexcept
{
    for( auto const & entry : entries )
        if( entry.second.name == name ) return entry.first;
    return invalid_id;
}
} // namespace

struct es3_backend::pimpl : es3_api
{
    bool_t active = false;
    size_t bid = invalid_id;
    size_t next_id = 0;
    window_info_t window;
    resources< geometry > geometries;
    resources< program > programs;
    resources< texture > textures;
    resources< array_texture > arrays;
    resources< streamout > streams;
    size_t capture_target = invalid_id;
    resources< framebuffer > framebuffers;
    size_t target = invalid_id;
    resources< motor::vector< g::render_state_sets_t > > states;
    resources< motor::string_t > renders;
    motor::vector< g::render_state_sets_t > stack;
    motor::vector< draw > pending;
    motor::vector< draw > frame;
    size_t cursor = 0;

    void_t destroy( geometry const & mesh ) const noexcept
    {
        if( mesh.vao ) DeleteVertexArrays( 1, &mesh.vao );
        if( mesh.vbo ) DeleteBuffers( 1, &mesh.vbo );
        if( mesh.ibo ) DeleteBuffers( 1, &mesh.ibo );
    }

    void_t destroy( program const & shader ) const noexcept
    {
        if( shader.id ) DeleteProgram( shader.id );
    }

    void_t destroy( texture const & image ) const noexcept
    {
        if( image.id ) DeleteTextures( 1, &image.id );
    }

    void_t destroy( streamout const & stream ) const noexcept
    {
        for( auto const & buffer : stream.buffers ) destroy( buffer );
        destroy( stream.view );
    }

    void_t destroy( motor::vector< g::render_state_sets_t > const & ) const noexcept {}
    void_t destroy( motor::string_in_t ) const noexcept {}

    ~pimpl( void_t ) noexcept
    {
        if( !active ) return;
        UseProgram( 0 );
        BindVertexArray( 0 );
        for( auto const & entry : geometries ) destroy( entry.second );
        for( auto const & entry : programs ) destroy( entry.second );
        BindFramebuffer( GL_FRAMEBUFFER, 0 );
        for( auto const & entry : framebuffers ) destroy( entry.second );
        for( auto const & entry : textures ) destroy( entry.second );
        for( auto const & entry : arrays ) destroy( entry.second );
        for( auto const & entry : streams ) destroy( entry.second );
    }

    template < typename T >
    g::result release( g::object_ptr_t const obj, resources< T > & entries ) noexcept
    {
        if( !active || obj == nullptr ) return g::result::invalid_argument;
        auto const iter = entries.find( obj->get_oid( bid ) );
        if( iter == entries.end() ) return g::result::invalid;
        destroy( iter->second );
        entries.erase( iter );
        obj->set_oid( bid, invalid_id );
        return check( "Release" );
    }

    template < typename T >
    g::result install( g::object_ptr_t const obj, resources< T > & entries, T && resource ) noexcept
    {
        auto const old = obj->get_oid( bid );
        if constexpr( requires { resource.name; } )
        {
            size_t const match = find_name( entries, resource.name );
            if( resource.name.empty() || ( match != invalid_id && match != old ) )
            {
                destroy( resource );
                return fail( "Empty or duplicate resource name " + resource.name );
            }
        }
        if( old != invalid_id && release( obj, entries ) != g::result::ok )
        {
            destroy( resource );
            return g::result::failed;
        }
        // Never reuse an ID. A release or reconfiguration invalidates queued draws.
        size_t const id = next_id++;
        entries.emplace( id, std::move( resource ) );
        obj->set_oid( bid, id );
        return g::result::ok;
    }

    static bool_t set_layout( geometry & mesh, g::vertex_buffer_cref_t vertices ) noexcept
    {
        auto const stride = vertices.get_layout_sib();
        if( !stride || stride > INT_MAX ) return false;
        mesh.stride = GLsizei( stride );
        size_t offset = 0;
        vertices.for_each_layout_element( [ & ]( g::vertex_buffer_t::data_cref_t element )
        {
            if( element.type != g::type::tfloat || element.type_struct < g::type_struct::vec1 ||
                element.type_struct > g::type_struct::vec4 )
                return;
            auto const count = g::size_of( element.type_struct );
            mesh.layout.push_back( { element.va, GLint( count ), offset } );
            offset += sizeof( GLfloat ) * count;
        } );
        return offset == stride && mesh.layout.size() == vertices.get_num_layout_elements();
    }

    g::result create_stream( g::streamout_object_mtr_t const obj, bool_t const update ) noexcept
    {
        auto const id = obj->get_oid( bid );
        if( id != invalid_id && id == capture_target )
            return fail( "Cannot resize the active stream " + obj->name() );
        if( obj->num_buffers() != 1 || !obj->size() || obj->size() > INT_MAX )
            return fail( "Expected one interleaved stream with positive capacity " + obj->name() );

        streamout stream;
        stream.name = obj->name();
        stream.capacity = obj->size();
        auto & first = stream.buffers[ 0 ];
        first.name = stream.name;
        if( !set_layout( first, obj->get_buffer( 0 ) ) ||
            first.stride / GLsizei( sizeof( GLfloat ) ) > max_feedback_components ||
            stream.capacity > size_t( INTPTR_MAX ) / size_t( first.stride ) )
            return fail( "Invalid stream layout " + stream.name );

        if( update )
        {
            auto const it = streams.find( id );
            if( it == streams.end() || it->second.name != stream.name )
                return g::result::invalid_argument;
            auto const & previous = it->second;
            if( previous.capacity == stream.capacity &&
                previous.buffers[ 0 ].layout == first.layout )
                return g::result::ok;
        }

        stream.buffers[ 1 ] = first;
        for( auto & buffer : stream.buffers )
        {
            GenVertexArrays( 1, &buffer.vao );
            GenBuffers( 1, &buffer.vbo );
            BindBuffer( GL_TRANSFORM_FEEDBACK_BUFFER, buffer.vbo );
            BufferData( GL_TRANSFORM_FEEDBACK_BUFFER, GLsizeiptr( stream.capacity * buffer.stride ),
                nullptr, GL_DYNAMIC_COPY );
        }
        BindBuffer( GL_TRANSFORM_FEEDBACK_BUFFER, 0 );
        if( check( "Stream allocation" ) != g::result::ok )
        {
            destroy( stream );
            return g::result::failed;
        }
        return install( obj, streams, std::move( stream ) );
    }

    g::result upload( g::geometry_object_mtr_t const obj ) noexcept
    {
        geometry mesh;
        mesh.name = obj->name();
        auto const & vertices = obj->vertex_buffer();
        auto const & indices = obj->index_buffer();
        // Dynamic geometry (e.g. ImGui) can be configured before its first update.
        if( ( vertices.get_num_elements() && !vertices.data() ) ||
            vertices.get_num_elements() > INT_MAX || !set_layout( mesh, vertices ) )
            return fail( "Invalid vertex buffer " + mesh.name );

        switch( obj->primitive_type() )
        {
        case g::primitive_type::triangles:
            mesh.mode = GL_TRIANGLES;
            break;
        case g::primitive_type::lines:
            mesh.mode = GL_LINES;
            break;
        case g::primitive_type::points:
            mesh.mode = GL_POINTS;
            break;
        default:
            return fail( "Unsupported primitive " + mesh.name );
        }

        mesh.count = vertices.get_num_elements();
        mesh.vertices = mesh.count;

        if( indices.get_num_elements() > 0 )
        {
            mesh.count = indices.get_num_elements();
            mesh.index_size = indices.get_element_sib();
            if( indices.data() == nullptr || mesh.count > INT_MAX )
                return fail( "Invalid index buffer " + mesh.name );
            switch( mesh.index_size )
            {
            case 1:
                mesh.index_type = GL_UNSIGNED_BYTE;
                break;
            case 2:
                mesh.index_type = GL_UNSIGNED_SHORT;
                break;
            case 4:
                mesh.index_type = GL_UNSIGNED_INT;
                break;
            default:
                return fail( "Unsupported index size " + mesh.name );
            }
            auto const * const bytes = static_cast< GLubyte const * >( indices.data() );
            for( size_t i = 0; i < mesh.count; ++i )
            {
                GLuint idx = 0;
                std::memcpy( &idx, bytes + i * mesh.index_size, mesh.index_size );
                if( idx >= vertices.get_num_elements() )
                    return fail( "Index out of bounds " + mesh.name );
            }
        }

        GenVertexArrays( 1, &mesh.vao );
        BindVertexArray( mesh.vao );
        GenBuffers( 1, &mesh.vbo );
        BindBuffer( GL_ARRAY_BUFFER, mesh.vbo );
        BufferData(
            GL_ARRAY_BUFFER, GLsizeiptr( vertices.get_sib() ), vertices.data(), GL_STATIC_DRAW );
        if( mesh.index_size )
        {
            GenBuffers( 1, &mesh.ibo );
            BindBuffer( GL_ELEMENT_ARRAY_BUFFER, mesh.ibo );
            BufferData( GL_ELEMENT_ARRAY_BUFFER, GLsizeiptr( indices.get_sib() ), indices.data(),
                GL_STATIC_DRAW );
        }
        BindVertexArray( 0 );
        BindBuffer( GL_ARRAY_BUFFER, 0 );
        if( check( "Geometry upload" ) != g::result::ok )
        {
            destroy( mesh );
            return g::result::failed;
        }
        return install( obj, geometries, std::move( mesh ) );
    }

    // The FBO owns its attachments. They share the sampler namespace with images,
    // but their IDs and lifetime follow the framebuffer, including on resize.
    void_t destroy( framebuffer const & fb ) noexcept
    {
        if( fb.id ) DeleteFramebuffers( 1, &fb.id );
        for( auto const key : fb.attachments )
        {
            auto const it = textures.find( key );
            destroy( it->second );
            textures.erase( it );
        }
    }

    void_t default_viewport( void_t ) const noexcept
    {
        if( target == invalid_id )
            Viewport( 0, 0, GLsizei( window.width ), GLsizei( window.height ) );
        else
        {
            auto const & fb = framebuffers.at( target );
            Viewport( 0, 0, fb.width, fb.height );
        }
    }

    g::result bind_framebuffer( size_t const key ) noexcept
    {
        BindFramebuffer( GL_FRAMEBUFFER, key == invalid_id ? 0 : framebuffers.at( key ).id );
        if( check( "Bind framebuffer" ) != g::result::ok ) return g::result::failed;

        target = key;
        // A state may be pushed before use(), for example by the Bloom passes.
        if( stack.empty() || !stack.back().view_s.ss.do_activate ) default_viewport();
        return check( "Framebuffer viewport" );
    }

    g::result allocate_attachments( framebuffer & fb, motor::vector< texture > & images,
        size_t const colors, GLenum const color_format, GLenum const depth_format ) const noexcept
    {
        GenFramebuffers( 1, &fb.id );
        if( check( "Generate framebuffer" ) != g::result::ok || !fb.id )
            return fail( "Cannot allocate framebuffer " + fb.name );

        GLint previous_texture = 0;
        GetIntegerv( GL_TEXTURE_BINDING_2D, &previous_texture );
        BindFramebuffer( GL_FRAMEBUFFER, fb.id );
        if( check( "Bind new framebuffer" ) != g::result::ok ) return g::result::failed;

        GLenum const depth_slot =
            depth_format == GL_DEPTH24_STENCIL8 ? GL_DEPTH_STENCIL_ATTACHMENT : GL_DEPTH_ATTACHMENT;
        GLenum outputs[ target_limit ] = {};
        for( size_t i = 0; i < images.size(); ++i )
        {
            auto & image = images[ i ];
            auto const format = i < colors ? color_format : depth_format;
            auto const slot = i < colors ? GLenum( GL_COLOR_ATTACHMENT0 + i ) : depth_slot;
            if( i < colors ) outputs[ i ] = slot;

            GenTextures( 1, &image.id );
            if( !image.id ) break;
            BindTexture( GL_TEXTURE_2D, image.id );
            TexStorage2D( GL_TEXTURE_2D, 1, format, fb.width, fb.height );
            GLint const filter =
                i < colors && ( format != GL_RGBA32F || float_linear ) ? GL_LINEAR : GL_NEAREST;
            TexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter );
            TexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter );
            TexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE );
            TexParameteri( GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE );
            FramebufferTexture2D( GL_FRAMEBUFFER, slot, GL_TEXTURE_2D, image.id, 0 );
        }

        // Depth-only targets have neither a color output nor a color read buffer.
        DrawBuffers( GLsizei( colors ), outputs );
        ReadBuffer( colors ? GL_COLOR_ATTACHMENT0 : GL_NONE );
        auto const status = CheckFramebufferStatus( GL_FRAMEBUFFER );
        BindTexture( GL_TEXTURE_2D, GLuint( previous_texture ) );
        BindFramebuffer( GL_FRAMEBUFFER, target == invalid_id ? 0 : framebuffers.at( target ).id );

        if( check( "Framebuffer allocation" ) != g::result::ok ||
            status != GL_FRAMEBUFFER_COMPLETE || !images.back().id )
        {
            auto const format = color_format == GL_RGBA32F ? " (RGBA32F, status " : " (status ";
            return fail(
                "Incomplete framebuffer " + fb.name + format + motor::to_string( status ) + ")" );
        }
        return g::result::ok;
    }

    g::result create_framebuffer( g::framebuffer_object_mtr_t const obj ) noexcept
    {
        auto const & name = obj->name();
        auto const dims = obj->get_dims();
        auto const colors = obj->get_num_color_targets();
        auto const depth = obj->get_depth_target();
        bool_t const has_depth = depth != g::depth_stencil_target_type::unknown;
        if( name.empty() || ( !colors && !has_depth ) || dims.x() == 0 || dims.y() == 0 ||
            dims.x() > max_texture_size || dims.y() > max_texture_size || colors > max_targets )
            return fail( "Invalid framebuffer size or attachment count for " + name );

        GLenum color_format = GL_NONE;
        if( colors )
        {
            switch( obj->get_color_target() )
            {
            case g::color_target_type::rgba_uint_8:
                color_format = GL_RGBA8;
                break;
            case g::color_target_type::rgba_float_32:
                color_format = GL_RGBA32F;
                break;
            default:
                return fail( "Unsupported framebuffer color format for " + name );
            }
        }

        GLenum depth_format = GL_NONE;
        switch( depth )
        {
        case g::depth_stencil_target_type::unknown:
            break;
        case g::depth_stencil_target_type::depth32:
            depth_format = GL_DEPTH_COMPONENT32F;
            break;
        case g::depth_stencil_target_type::depth24_stencil8:
            depth_format = GL_DEPTH24_STENCIL8;
            break;
        default:
            return fail( "Unsupported framebuffer depth format for " + name );
        }

        auto const old = obj->get_oid( bid );
        auto const match = find_name( framebuffers, name );
        if( ( match != invalid_id && match != old ) ||
            ( old != invalid_id && !framebuffers.contains( old ) ) )
            return fail( "Duplicate or stale framebuffer " + name );

        // Validate every name before allocating. A failed replacement must leave
        // the previous framebuffer and all of its texture bindings available.
        motor::vector< texture > images( colors + size_t( has_depth ) );
        for( size_t i = 0; i < images.size(); ++i )
        {
            auto & image = images[ i ];
            image.name = i < colors ? name + "." + motor::to_string( i ) : name + ".depth";
            auto const key = find_name( textures, image.name );
            if( key != invalid_id && ( old == invalid_id || textures.at( key ).owner != old ) )
                return fail( "Duplicate attachment name " + image.name );
        }

        framebuffer fb;
        fb.name = name;
        fb.width = GLsizei( dims.x() );
        fb.height = GLsizei( dims.y() );
        bool_t const replace_active = old != invalid_id && old == target;
        auto const result = allocate_attachments( fb, images, colors, color_format, depth_format );
        if( result != g::result::ok ||
            ( replace_active && bind_framebuffer( invalid_id ) != g::result::ok ) )
        {
            destroy( fb );
            for( auto const & image : images ) destroy( image );
            return g::result::failed;
        }

        if( old != invalid_id )
        {
            destroy( framebuffers.at( old ) );
            framebuffers.erase( old );
        }
        auto const key = next_id++;
        fb.attachments.reserve( images.size() );
        for( auto & image : images )
        {
            image.owner = key;
            auto const id = next_id++;
            textures.emplace( id, std::move( image ) );
            fb.attachments.push_back( id );
        }
        framebuffers.emplace( key, std::move( fb ) );
        obj->set_oid( bid, key );
        return replace_active ? bind_framebuffer( key ) : g::result::ok;
    }

    static GLint wrap( g::texture_wrap_type const w ) noexcept
    {
        switch( w )
        {
        case g::texture_wrap_type::clamp:
        case g::texture_wrap_type::clamp_edge:
            return GL_CLAMP_TO_EDGE;
        case g::texture_wrap_type::repeat:
            return GL_REPEAT;
        case g::texture_wrap_type::mirror:
            return GL_MIRRORED_REPEAT;
        default:
            return 0;
        }
    }

    g::result upload( g::image_object_mtr_t const obj ) noexcept
    {
        auto const & image = obj->image();
        auto const dim = image.get_dims();
        auto const format = image.get_image_format();
        auto const s = wrap( obj->get_wrap( g::texture_wrap_mode::wrap_s ) );
        auto const t = wrap( obj->get_wrap( g::texture_wrap_mode::wrap_t ) );
        auto const mag = obj->get_filter( g::texture_filter_mode::mag_filter );
        auto const min = obj->get_filter( g::texture_filter_mode::min_filter );
        bool_t const layered = obj->get_type() == g::texture_type::texture_2d_array;
        if( !layered && obj->get_type() != g::texture_type::texture_2d )
            return fail( "Expected a 2D texture or 2D texture array " + obj->name() );
        if( !dim.x() || !dim.y() || !dim.z() || dim.x() > max_texture_size ||
            dim.y() > max_texture_size || dim.z() > ( layered ? max_array_layers : 1u ) )
            return fail( "Invalid texture dimensions " + obj->name() );
        if( !s || !t || mag >= g::texture_filter_type::size ||
            min >= g::texture_filter_type::size || image.get_image_ptr() == nullptr ||
            image.get_image_element_type() != g::image_element_type::uint8 ||
            ( format != g::image_format::rgb && format != g::image_format::rgba ) )
            return fail( "Expected RGB8 or RGBA8 with ES3 sampler settings " + obj->name() );

        texture tex;
        tex.name = obj->name();
        tex.target = layered ? GL_TEXTURE_2D_ARRAY : GL_TEXTURE_2D;
        GenTextures( 1, &tex.id );
        if( !tex.id ) return fail( "Cannot allocate texture " + tex.name );
        BindTexture( tex.target, tex.id );
        TexParameteri( tex.target, GL_TEXTURE_WRAP_S, s );
        TexParameteri( tex.target, GL_TEXTURE_WRAP_T, t );
        TexParameteri( tex.target, GL_TEXTURE_MAG_FILTER,
            mag == g::texture_filter_type::linear ? GL_LINEAR : GL_NEAREST );
        TexParameteri( tex.target, GL_TEXTURE_MIN_FILTER,
            min == g::texture_filter_type::linear ? GL_LINEAR : GL_NEAREST );
        GLenum const channels = format == g::image_format::rgba ? GL_RGBA : GL_RGB;
        PixelStorei( GL_UNPACK_ALIGNMENT, 1 );
        if( layered )
        {
            TexImage3D( tex.target, 0, GLint( channels ), GLsizei( dim.x() ), GLsizei( dim.y() ),
                GLsizei( dim.z() ), 0, channels, GL_UNSIGNED_BYTE, image.get_image_ptr() );
        }
        else
        {
            TexImage2D( tex.target, 0, GLint( channels ), GLsizei( dim.x() ), GLsizei( dim.y() ), 0,
                channels, GL_UNSIGNED_BYTE, image.get_image_ptr() );
        }
        PixelStorei( GL_UNPACK_ALIGNMENT, 4 );
        BindTexture( tex.target, 0 );
        if( check( "Texture upload" ) != g::result::ok )
        {
            destroy( tex );
            return g::result::failed;
        }
        return install( obj, textures, std::move( tex ) );
    }

    void_t size_array( array_texture & tex, size_t const capacity ) const noexcept
    {
        auto const width =
            std::min( size_t( max_texture_size ), std::max( capacity, size_t( 1 ) ) );
        tex.width = GLsizei( width );
        tex.height = GLsizei( std::max( size_t( 1 ), ( capacity + width - 1 ) / width ) );
    }

    // Both CPU arrays and streamout VBOs are linear sequences of float4s.
    // Upload the partial last row separately to avoid reading past the source.
    g::result write_array( array_texture & tex, size_t const count, void_cptr_t const data,
        GLuint const unpack = 0 ) const noexcept
    {
        bool_t const allocate = !tex.id;
        if( allocate )
        {
            GenTextures( 1, &tex.id );
            if( !tex.id ) return fail( "Cannot allocate data texture" );
        }

        GLint previous = 0;
        GetIntegerv( GL_TEXTURE_BINDING_2D, &previous );
        BindTexture( GL_TEXTURE_2D, tex.id );
        if( allocate )
        {
            TexStorage2D( GL_TEXTURE_2D, 1, GL_RGBA32F, tex.width, tex.height );
            TexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST );
            TexParameteri( GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST );
        }

        GLint previous_unpack = 0;
        GetIntegerv( GL_PIXEL_UNPACK_BUFFER_BINDING, &previous_unpack );
        if( GLuint( previous_unpack ) != unpack ) BindBuffer( GL_PIXEL_UNPACK_BUFFER, unpack );
        auto const rows = GLsizei( count / tex.width );
        auto const tail = GLsizei( count % tex.width );
        if( rows )
            TexSubImage2D( GL_TEXTURE_2D, 0, 0, 0, tex.width, rows, GL_RGBA, GL_FLOAT, data );
        if( tail )
        {
            auto const offset = ( count - tail ) * 4 * sizeof( GLfloat );
            // With a pixel unpack buffer the pointer represents a byte offset.
            auto const * const last = unpack ? reinterpret_cast< void_cptr_t >( offset )
                                             : static_cast< GLubyte const * >( data ) + offset;
            TexSubImage2D( GL_TEXTURE_2D, 0, 0, rows, tail, 1, GL_RGBA, GL_FLOAT, last );
        }
        if( GLuint( previous_unpack ) != unpack )
            BindBuffer( GL_PIXEL_UNPACK_BUFFER, GLuint( previous_unpack ) );
        BindTexture( GL_TEXTURE_2D, GLuint( previous ) );

        if( check( "Data texture upload" ) == g::result::ok ) return g::result::ok;
        if( allocate )
        {
            destroy( tex );
            tex.id = 0;
        }
        return g::result::failed;
    }

    g::result refresh_view( size_t const id ) noexcept
    {
        auto const it = streams.find( id );
        if( it == streams.end() ) return fail( "Stale stream sampler" );
        auto & stream = it->second;
        if( !stream.captured ) return fail( "Stream has no captured data " + stream.name );
        if( !stream.dirty ) return g::result::ok;

        auto const & source = stream.buffers[ stream.read ];
        auto const fields = source.layout.size();
        if( source.stride != GLsizei( fields * 4 * sizeof( GLfloat ) ) ||
            stream.capacity > size_t( max_texture_size ) * max_texture_size / fields )
            return fail( "Expected a float4 stream fitting a 2D texture " + stream.name );

        if( !stream.view.id ) size_array( stream.view, stream.capacity * fields );
        auto const result = write_array( stream.view, source.count * fields, nullptr, source.vbo );
        if( result == g::result::ok ) stream.dirty = false;
        return result;
    }

    // A record can contain multiple float4 fields.
    g::result upload( g::array_object_mtr_t const obj, bool_t const update ) noexcept
    {
        auto & buffer = obj->data_buffer();
        size_t fields = 0;
        bool_t valid_layout = true;
        buffer.for_each_layout_element( [ & ]( g::data_buffer_t::layout_element_cref_t field )
        {
            ++fields;
            if( field.type != g::type::tfloat || field.type_struct != g::type_struct::vec4 )
                valid_layout = false;
        } );

        auto const & name = obj->name();
        if( !valid_layout || fields == 0 )
            return fail( "Expected float4 array fields for " + name );

        size_t const limit = max_texture_size;
        if( !limit || buffer.get_num_elements() > limit * limit / fields ||
            ( buffer.get_num_elements() && !buffer.data() ) )
            return fail( "Invalid array size for " + name );

        size_t const count = buffer.get_num_elements() * fields;
        array_texture tex;
        size_array( tex, count );
        if( update )
        {
            auto const it = arrays.find( obj->get_oid( bid ) );
            if( it == arrays.end() || it->second.name != name ) return g::result::invalid_argument;
            auto & current = it->second;
            if( current.width == tex.width && current.height == tex.height )
                return write_array( current, count, buffer.data() );
        }

        tex.name = name;
        if( write_array( tex, count, buffer.data() ) != g::result::ok ) return g::result::failed;
        return install( obj, arrays, std::move( tex ) );
    }

    bool_t compiled( GLuint const id, bool_t const link, motor::string_in_t label ) const noexcept
    {
        auto const status = link ? GetProgramiv : GetShaderiv;
        auto const log = link ? GetProgramInfoLog : GetShaderInfoLog;
        GLint ok = 0;
        status( id, link ? GL_LINK_STATUS : GL_COMPILE_STATUS, &ok );
        if( ok == GL_TRUE ) return true;
        GLint length = 0;
        status( id, GL_INFO_LOG_LENGTH, &length );
        motor::vector< GLchar > buffer( size_t( length > 0 ? length : 1 ), 0 );
        log( id, GLsizei( buffer.size() ), nullptr, buffer.data() );
        fail( label + " failed: " + buffer.data() );
        return false;
    }

    bool_t attach(
        program const & shader, GLenum const stage, motor::string_in_t source ) const noexcept
    {
        GLuint const id = CreateShader( stage );
        if( !id ) return false;
        // Raw string literals often put a newline before the ES version directive.
        auto const first = source.find_first_not_of( " \t\r\n" );
        auto const * const code = source.c_str() + ( first == motor::string_t::npos ? 0 : first );
        ShaderSource( id, 1, &code, nullptr );
        CompileShader( id );
        auto const ok = compiled(
            id, false, shader.name + ( stage == GL_VERTEX_SHADER ? " vertex" : " pixel" ) );
        if( ok ) AttachShader( shader.id, id );
        DeleteShader( id );
        return ok;
    }

    bool_t reflect( program & shader, g::shader_bindings_cref_t bindings ) const noexcept
    {
        GLint count = 0, length = 0, size = 0;
        GLenum type = 0;
        GetProgramiv( shader.id, GL_ACTIVE_ATTRIBUTES, &count );
        GetProgramiv( shader.id, GL_ACTIVE_ATTRIBUTE_MAX_LENGTH, &length );
        motor::vector< GLchar > name( size_t( length ) + 1 );
        for( GLint i = 0; i < count; ++i )
        {
            GetActiveAttrib( shader.id, GLuint( i ), length, nullptr, &size, &type, name.data() );
            // ANGLE may enumerate built-ins such as gl_VertexID alongside vertex inputs.
            if( std::strncmp( name.data(), "gl_", 3 ) == 0 ) continue;
            auto const loc = GetAttribLocation( shader.id, name.data() );
            auto va = g::vertex_attribute::undefined;
            if( loc < 0 || size != 1 ||
                ( type != GL_FLOAT && type != GL_FLOAT_VEC2 && type != GL_FLOAT_VEC3 &&
                    type != GL_FLOAT_VEC4 ) ||
                !bindings.find_vertex_input_binding_by_name( name.data(), va ) )
            {
                fail( shader.name + " unsupported or unbound vertex input " + name.data() );
                return false;
            }
            shader.attributes.push_back( { va, GLuint( loc ) } );
        }
        GetProgramiv( shader.id, GL_ACTIVE_UNIFORMS, &count );
        GetProgramiv( shader.id, GL_ACTIVE_UNIFORM_MAX_LENGTH, &length );
        name.resize( size_t( length ) + 1 );
        for( GLint i = 0; i < count; ++i )
        {
            GetActiveUniform( shader.id, GLuint( i ), length, nullptr, &size, &type, name.data() );
            auto const loc = GetUniformLocation( shader.id, name.data() );
            auto shape = g::type_struct::undefined;
            GLenum sampler = GL_NONE;
            switch( type )
            {
            case GL_SAMPLER_2D:
                sampler = GL_TEXTURE_2D;
                break;
            case GL_SAMPLER_2D_ARRAY:
                sampler = GL_TEXTURE_2D_ARRAY;
                break;
            case GL_INT:
            case GL_BOOL:
            case GL_FLOAT:
                shape = g::type_struct::vec1;
                break;
            case GL_FLOAT_VEC2:
                shape = g::type_struct::vec2;
                break;
            case GL_FLOAT_VEC3:
                shape = g::type_struct::vec3;
                break;
            case GL_FLOAT_VEC4:
                shape = g::type_struct::vec4;
                break;
            case GL_FLOAT_MAT4:
                shape = g::type_struct::mat4;
                break;
            default:
                break;
            }
            if( loc < 0 || size != 1 ||
                ( shape == g::type_struct::undefined && sampler == GL_NONE ) )
            {
                fail( shader.name + " unsupported uniform " + name.data() );
                return false;
            }
            shader.uniforms.push_back( { name.data(), loc, type, shape, sampler } );
        }
        return true;
    }

    bool_t bind_outputs( program & shader, g::shader_bindings_cref_t bindings ) const noexcept
    {
        motor::vector< GLchar const * > names;
        bindings.for_each_vertex_output_binding(
            [ & ]( size_t const, g::vertex_attribute const semantic, g::ctype const,
                motor::string_in_t name )
        {
            names.push_back( name.c_str() );
            shader.outputs.push_back( { semantic, 0, 0 } );
        } );
        if( names.empty() )
        {
            fail( "Missing streamout bindings for " + shader.name );
            return false;
        }

        TransformFeedbackVaryings(
            shader.id, GLsizei( names.size() ), names.data(), GL_INTERLEAVED_ATTRIBS );
        return true;
    }

    bool_t reflect_outputs( program & shader ) const noexcept
    {
        size_t offset = 0;
        for( size_t i = 0; i < shader.outputs.size(); ++i )
        {
            GLsizei size = 0;
            GLenum type = 0;
            GLchar name[ 1 ] = {};
            GetTransformFeedbackVarying( shader.id, GLuint( i ), 1, nullptr, &size, &type, name );
            auto & output = shader.outputs[ i ];
            if( size != 1 || ( type != GL_FLOAT && type != GL_FLOAT_VEC2 && type != GL_FLOAT_VEC3 &&
                                 type != GL_FLOAT_VEC4 ) )
            {
                fail( "Expected floating-point streamout values in " + shader.name );
                return false;
            }
            output.components = type == GL_FLOAT ? 1 : GLint( type - GL_FLOAT_VEC2 ) + 2;
            output.offset = offset;
            offset += sizeof( GLfloat ) * output.components;
        }
        return true;
    }

    g::result build( g::object_ptr_t const owner, g::shader_object_cref_t obj ) noexcept
    {
        g::shader_set_t set;
        auto const mode = obj.get_streamout_mode();
        bool_t const feedback = mode == g::streamout_mode::interleaved;
        if( mode == g::streamout_mode::separate )
            return fail( "Expected interleaved streamout " + obj.name() );
        if( !obj.shader_set( g::shader_api_type::glsles_3_0, set ) || !set.has_vertex_shader() ||
            ( !feedback && !set.has_pixel_shader() ) || set.has_geometry_shader() )
            return fail( "Expected an ES 3.0 shader pair or vertex streamout " + obj.name() );

        program shader;
        shader.name = obj.name();
        shader.id = CreateProgram();
        // ES requires a linked fragment shader even for a vertex-only capture.
        shader.discard = !set.has_pixel_shader();
        bool_t ok = shader.id && attach( shader, GL_VERTEX_SHADER, set.vertex_shader().code() );
        if( ok )
            ok = shader.discard
                     ? attach( shader, GL_FRAGMENT_SHADER, "#version 300 es\nvoid main() {}" )
                     : attach( shader, GL_FRAGMENT_SHADER, set.pixel_shader().code() );
        if( ok && feedback ) ok = bind_outputs( shader, obj.shader_bindings() );
        if( ok )
        {
            LinkProgram( shader.id );
            ok = compiled( shader.id, true, shader.name + " link" ) &&
                 reflect( shader, obj.shader_bindings() ) && reflect_outputs( shader );
        }
        if( check( "Program creation" ) != g::result::ok || !ok )
        {
            destroy( shader );
            return g::result::failed;
        }
        return install( owner, programs, std::move( shader ) );
    }

    static void_t collect_defaults(
        motor::msl::post_parse::config_cref_t config, g::variable_set_ref_t defaults ) noexcept
    {
        for( auto const & stage : config.shaders )
        {
            for( auto const & var : stage.variables )
            {
                if( var.def_val >= config.def_values.size() ) continue;
                auto const * const source = config.def_values[ var.def_val ];
                auto const assign = [ & ]< typename T >( T const & value )
                {
                    defaults.data_variable< T >( var.name )->set( value );
                };

                using namespace motor::msl;
                if( auto const * const scalar = dynamic_cast< float_dv_t const * >( source ) )
                    assign( scalar->get() );
                else if( auto const * const number = dynamic_cast< int_dv_t const * >( source ) )
                    assign( number->get() );
                else if( auto const * const flag =
                             dynamic_cast< generic_default_value< bool_t > const * >( source ) )
                    assign( flag->get() );
                else if( auto const * const v2 = dynamic_cast< vec2f_dv_t const * >( source ) )
                    assign( v2->get() );
                else if( auto const * const v3 = dynamic_cast< vec3f_dv_t const * >( source ) )
                    assign( v3->get() );
                else if( auto const * const v4 = dynamic_cast< vec4f_dv_t const * >( source ) )
                    assign( v4->get() );
                else if( auto const * const image = dynamic_cast< texture_dv_t const * >( source ) )
                    defaults.texture_variable( var.name )->set( image->get().name );
            }
        }
    }

    g::result translate( g::msl_object_mtr_t const obj, g::shader_object_ref_t shader ) noexcept
    {
        motor::msl::database_t db;
        motor::msl::symbols_t configurations;
        obj->for_each_msl( g::msl_api_type::msl_4_0, [ & ]( motor::string_in_t source )
        {
            motor::msl::symbols_t symbols;
            db.insert( motor::msl::parser_t( obj->name() ).process( source ), symbols );
            configurations.insert( configurations.end(), symbols.begin(), symbols.end() );
        } );
        if( configurations.size() != 1 )
            return fail( obj->name() + " requires one self-contained MSL configuration" );

        auto resolved = motor::msl::dependency_resolver_t().resolve( &db, configurations.front() );
        if( !resolved.missing.empty() ) return fail( obj->name() + " unresolved MSL dependencies" );
        g::variable_set_t defaults;
        collect_defaults( resolved.config, defaults );
        motor::msl::generator_t generator( std::move( resolved ) );
        auto code = generator.generate< motor::msl::essl::essl3_generator_t >();
        // MSL names the desktop interface block. ES emits standalone varyings.
        if( code.streamout != motor::msl::streamout_type::none )
        {
            for( auto & output : code.geometry_outs )
            {
                if( output.name.starts_with( "streamout." ) )
                    output.name.erase( 0, sizeof( "streamout." ) - 1 );
            }
        }
        g::msl_bridge::create_by_api_type( g::shader_api_type::glsles_3_0, code, shader );
        auto const result = build( obj, shader );
        if( result != g::result::ok ) return result;

        // Publish defaults before compilation listeners bind the variable sets.
        for( auto const & entry : obj->borrow_variable_sets() )
        {
            if( entry.vs ) entry.vs->clone_from_if_not_exist( &defaults );
        }
        return g::result::ok;
    }

    g::result prepare( draw & command, g::render_object_mtr_t const ro, size_t const program_id,
        render_detail_cref_t rd ) const noexcept
    {
        if( !active || ro == nullptr ) return g::result::invalid_argument;
        if( rd.ro_idx != 0 || rd.state_set != invalid_id )
            return fail( "Unsupported render detail" );
        if( rd.geo >= ro->get_num_geometry() ||
            rd.varset >= std::max( size_t( 1 ), ro->get_num_variable_sets() ) )
            return fail( "Invalid geometry or variable set index" );

        auto const it = programs.find( program_id );
        if( it == programs.end() ) return fail( "No linked ES3 program" );
        auto const & shader = it->second;
        auto const & link = ro->get_geometry_link( rd.geo );
        command.geometry_id = find_name( geometries, link.name );
        if( command.geometry_id == invalid_id ) return fail( "Missing geometry " + link.name );
        command.program_id = program_id;
        if( rd.feed_from_streamout || rd.use_streamout_count )
        {
            if( !ro->has_streamout_link() ) return fail( "Missing input stream link" );
            command.stream_id = find_name( streams, ro->get_streamout() );
            if( command.stream_id == invalid_id )
                return fail( "Missing input stream " + ro->get_streamout() );
        }

        auto * const vs =
            ro->get_num_variable_sets() ? ro->borrow_variable_set( rd.varset ).vs : nullptr;
        for( auto const & u : shader.uniforms )
        {
            if( !vs ) return fail( shader.name + " missing variable set" );
            auto & value = command.values.emplace_back();
            if( u.sampler_target != GL_NONE )
            {
                auto const * const image = vs->find_texture_variable( u.name.c_str() );
                auto const * const array = vs->find_array_variable( u.name.c_str() );
                auto const * const stream = vs->find_streamout_variable( u.name.c_str() );
                bool_t const has_image = image && !image->get().name().empty();
                bool_t const has_array = array && !array->get().name().empty();
                bool_t const has_stream = stream && !stream->get().name().empty();
                if( has_image + has_array + has_stream > 1 )
                    return fail( "Ambiguous sampler " + u.name );
                // Array objects and streamout views are flat data textures.
                if( u.sampler_target == GL_TEXTURE_2D_ARRAY && !has_image )
                    return fail( "Expected a texture array for " + u.name );
                if( has_stream )
                {
                    value.stream_id = find_name( streams, stream->get().name() );
                    if( value.stream_id == invalid_id )
                        return fail( "Missing stream " + stream->get().name() );
                    continue;
                }
                if( has_array )
                {
                    value.array_id = find_name( arrays, array->get().name() );
                    if( value.array_id == invalid_id )
                        return fail( "Missing array " + array->get().name() );
                    continue;
                }

                if( !has_image ) return fail( "Missing sampler " + u.name );
                value.texture_id = find_name( textures, image->get().name() );
                if( value.texture_id == invalid_id )
                    return fail( "Missing texture " + image->get().name() );
                if( textures.at( value.texture_id ).target != u.sampler_target )
                    return fail( "Incompatible texture target for " + u.name );
                continue;
            }

            auto const * const name = u.name.c_str();
            if( u.type == GL_INT )
            {
                auto const * const integer = vs->find_data_variable< int_t >( name );
                if( !integer ) return fail( "Missing or incompatible uniform " + u.name );
                value.integer = GLint( integer->get() );
                continue;
            }
            if( u.type == GL_BOOL )
            {
                auto const * const flag = vs->find_data_variable< bool_t >( name );
                if( !flag ) return fail( "Missing or incompatible uniform " + u.name );
                value.integer = flag->get() ? GL_TRUE : GL_FALSE;
                continue;
            }

            g::ivariable_ptr_t var = nullptr;
            switch( u.shape )
            {
            case g::type_struct::vec1:
                var = vs->find_data_variable< float_t >( name );
                break;
            case g::type_struct::vec2:
                var = vs->find_data_variable< motor::math::vec2f_t >( name );
                break;
            case g::type_struct::vec3:
                var = vs->find_data_variable< motor::math::vec3f_t >( name );
                break;
            case g::type_struct::vec4:
                var = vs->find_data_variable< motor::math::vec4f_t >( name );
                break;
            case g::type_struct::mat4:
                var = vs->find_data_variable< motor::math::mat4f_t >( name );
                break;
            default:
                break;
            }
            if( !var || !var->data_ptr() )
                return fail( "Missing or incompatible uniform " + u.name );
            std::memcpy( value.data, var->data_ptr(), g::size_of( u.shape ) * sizeof( GLfloat ) );
            // Motor stores row-major matrices. ES requires GL_FALSE for transpose.
            if( u.shape == g::type_struct::mat4 )
                for( size_t i = 0; i < 4; ++i )
                    for( size_t j = i + 1; j < 4; ++j )
                        std::swap( value.data[ i * 4 + j ], value.data[ j * 4 + i ] );
        }
        command.ready = true;
        return g::result::ok;
    }

    g::result prepare(
        draw & command, g::msl_object_mtr_t const obj, render_detail_cref_t rd ) const noexcept
    {
        if( !obj ) return g::result::invalid_argument;
        return prepare( command, obj->borrow_render_object(), obj->get_oid( bid ), rd );
    }

    g::result prepare(
        draw & command, g::render_object_mtr_t const obj, render_detail_cref_t rd ) const noexcept
    {
        if( !obj ) return g::result::invalid_argument;
        auto const iter = renders.find( obj->get_oid( bid ) );
        if( iter == renders.end() ) return fail( "Render object has not been configured" );
        return prepare( command, obj, find_name( programs, iter->second ), rd );
    }

    // Each successful capture becomes the input to the next draw, even in the same frame.
    bool_t capture( streamout & stream, bool_t const discard, GLenum const mode, GLint const start,
        GLsizei const count ) const noexcept
    {
        auto & dst = stream.buffers[ 1 - stream.read ];
        BindBufferBase( GL_TRANSFORM_FEEDBACK_BUFFER, 0, dst.vbo );
        if( discard ) Enable( GL_RASTERIZER_DISCARD );
        bool_t ok = check( "Bind streamout" ) == g::result::ok;
        if( ok )
        {
            BeginTransformFeedback( mode );
            ok = check( "Begin streamout" ) == g::result::ok;
        }
        if( ok )
        {
            DrawArrays( mode, start, count );
            EndTransformFeedback();
        }
        if( discard ) Disable( GL_RASTERIZER_DISCARD );
        BindBufferBase( GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0 );
        if( check( "Capture vertices" ) != g::result::ok || !ok ) return false;

        dst.mode = mode;
        dst.count = size_t( count );
        dst.vertices = dst.count;
        stream.read = 1 - stream.read;
        stream.captured = true;
        stream.dirty = true;
        return true;
    }

    g::result execute( draw const & command, render_detail_cref_t rd ) noexcept
    {
        if( !active || !command.ready ) return g::result::not_prepared;
        auto const p = programs.find( command.program_id );
        auto const m = geometries.find( command.geometry_id );
        if( p == programs.end() || m == geometries.end() ) return fail( "Stale draw" );
        auto const & shader = p->second;
        // Resolve the read buffer here. A preceding execute may have just swapped it.
        geometry const * input = &m->second;
        size_t available = input->count;
        if( rd.feed_from_streamout || rd.use_streamout_count )
        {
            auto const it = streams.find( command.stream_id );
            if( it == streams.end() || !it->second.captured )
                return fail( "Missing or uninitialized input stream" );

            auto const & stream = it->second;
            auto const & src = stream.buffers[ stream.read ];
            if( rd.feed_from_streamout ) input = &src;
            available = src.count;
            if( available > input->vertices ) return fail( "Stream count exceeds vertex buffer" );
        }
        auto const & mesh = *input;
        bool_t const indexed = mesh.ibo && !rd.use_streamout_count;
        if( rd.start > available ||
            ( rd.num_elems != invalid_id && rd.num_elems > available - rd.start ) )
            return fail( "Draw exceeds buffer " + mesh.name );
        auto count = GLsizei( rd.num_elems == invalid_id ? available - rd.start : rd.num_elems );

        streamout * output = nullptr;
        if( capture_target != invalid_id )
        {
            auto const it = streams.find( capture_target );
            if( it == streams.end() ) return fail( "Stale streamout target" );
            output = &it->second;
            if( indexed ) return fail( "ES 3.0 cannot capture indexed draws" );
            if( shader.outputs != output->buffers[ 0 ].layout )
                return fail( "Incompatible streamout layout " + output->name );

            // ES 3.0 has no geometry stage. Each complete input primitive emits
            // exactly its own vertices, so no query or CPU readback is needed.
            GLsizei const arity = mesh.mode == GL_TRIANGLES ? 3 : mesh.mode == GL_LINES ? 2 : 1;
            count -= count % arity;
            if( size_t( count ) > output->capacity )
                return fail( "Streamout capacity exceeded " + output->name );
        }
        else if( shader.discard )
            return fail( "Vertex-only shader requires an active streamout target" );

        for( auto const & val : command.values )
        {
            if( val.stream_id != invalid_id && refresh_view( val.stream_id ) != g::result::ok )
                return g::result::failed;
            if( val.array_id != invalid_id && arrays.find( val.array_id ) == arrays.end() )
                return fail( "Stale array" );
            if( val.texture_id == invalid_id ) continue;
            auto const it = textures.find( val.texture_id );
            if( it == textures.end() ) return fail( "Stale texture" );
            // use() runs after preparation, so the destination is known only here.
            if( target != invalid_id && it->second.owner == target )
                return fail( "Cannot sample the active framebuffer attachment " + it->second.name );
        }

        BindVertexArray( mesh.vao );
        BindBuffer( GL_ARRAY_BUFFER, mesh.vbo );
        bool_t bound = true;
        for( auto const & a : shader.attributes )
        {
            auto const e = std::find_if( mesh.layout.begin(), mesh.layout.end(),
                [ & ]( vertex_element const & v ) { return v.semantic == a.semantic; } );
            if( e == mesh.layout.end() )
            {
                bound = false;
                fail( "Missing vertex attribute for " + shader.name + " on " + mesh.name );
                break;
            }
            EnableVertexAttribArray( a.location );
            VertexAttribPointer( a.location, e->components, GL_FLOAT, GL_FALSE, mesh.stride,
                reinterpret_cast< void_cptr_t >( e->offset ) );
        }

        UseProgram( shader.id );
        GLint unit = 0;
        for( size_t i = 0; i < shader.uniforms.size(); ++i )
        {
            auto const & u = shader.uniforms[ i ];
            auto const & val = command.values[ i ];
            switch( u.type )
            {
            case GL_INT:
            case GL_BOOL:
                Uniform1i( u.location, val.integer );
                break;
            case GL_FLOAT:
                Uniform1fv( u.location, 1, val.data );
                break;
            case GL_FLOAT_VEC2:
                Uniform2fv( u.location, 1, val.data );
                break;
            case GL_FLOAT_VEC3:
                Uniform3fv( u.location, 1, val.data );
                break;
            case GL_FLOAT_VEC4:
                Uniform4fv( u.location, 1, val.data );
                break;
            case GL_FLOAT_MAT4:
                UniformMatrix4fv( u.location, 1, GL_FALSE, val.data );
                break;
            case GL_SAMPLER_2D:
            case GL_SAMPLER_2D_ARRAY:
                ActiveTexture( GL_TEXTURE0 + unit );
                if( val.stream_id != invalid_id )
                    BindTexture( GL_TEXTURE_2D, streams.at( val.stream_id ).view.id );
                else if( val.array_id != invalid_id )
                    BindTexture( GL_TEXTURE_2D, arrays.at( val.array_id ).id );
                else
                    BindTexture( u.sampler_target, textures.at( val.texture_id ).id );
                Uniform1i( u.location, unit++ );
                break;
            default:
                bound = false;
                break;
            }
        }
        if( bound && check( "Bind draw" ) == g::result::ok )
        {
            if( output )
                bound = capture( *output, shader.discard, mesh.mode, GLint( rd.start ), count );
            else if( indexed )
                DrawElements( mesh.mode, count, mesh.index_type,
                    reinterpret_cast< void_cptr_t >( rd.start * mesh.index_size ) );
            else
                DrawArrays( mesh.mode, GLint( rd.start ), count );
        }
        else
            bound = false;

        for( auto const & a : shader.attributes ) DisableVertexAttribArray( a.location );
        for( auto it = shader.uniforms.rbegin(); unit > 0 && it != shader.uniforms.rend(); ++it )
        {
            if( it->sampler_target == GL_NONE ) continue;
            ActiveTexture( GL_TEXTURE0 + --unit );
            BindTexture( it->sampler_target, 0 );
        }
        BindVertexArray( 0 );
        BindBuffer( GL_ARRAY_BUFFER, 0 );
        UseProgram( 0 );
        return check( "Draw" ) == g::result::ok && bound ? g::result::ok : g::result::failed;
    }

    g::result apply( g::render_state_sets_cref_t rs, bool_t const clear ) const noexcept
    {
        static constexpr GLenum factors[] = { GL_ZERO, GL_ONE, GL_SRC_COLOR, GL_ONE_MINUS_SRC_COLOR,
            GL_DST_COLOR, GL_ONE_MINUS_DST_COLOR, GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA,
            GL_DST_ALPHA, GL_ONE_MINUS_DST_ALPHA, GL_CONSTANT_COLOR, GL_ONE_MINUS_CONSTANT_COLOR,
            GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA, GL_SRC_ALPHA_SATURATE };
        static constexpr GLenum equations[] = {
            GL_FUNC_ADD, GL_FUNC_SUBTRACT, GL_FUNC_REVERSE_SUBTRACT, GL_MIN, GL_MAX };
        auto const & polygon = rs.polygon_s.ss;
        auto const & blend = rs.blend_s.ss;
        auto const & depth = rs.depth_s.ss;
        if( rs.stencil_s.ss.do_activate ||
            ( polygon.do_activate && polygon.fm != g::fill_mode::fill ) ||
            ( blend.do_activate && ( size_t( blend.src_blend_factor ) >= std::size( factors ) ||
                                       size_t( blend.dst_blend_factor ) >= std::size( factors ) ||
                                       size_t( blend.blend_func ) >= std::size( equations ) ) ) )
            return fail( "Unsupported ES3 polygon, blend or stencil state" );

        auto const & vp = rs.view_s.ss.vp;
        if( rs.view_s.ss.do_activate )
            Viewport( vp.x(), vp.y(), vp.z(), vp.w() );
        else
            default_viewport();

        if( rs.scissor_s.ss.do_activate )
        {
            auto const & rect = rs.scissor_s.ss.rect;
            Enable( GL_SCISSOR_TEST );
            Scissor( rect.x(), rect.y(), rect.z(), rect.w() );
        }
        else
            Disable( GL_SCISSOR_TEST );

        if( blend.do_activate )
        {
            Enable( GL_BLEND );
            BlendFunc( factors[ size_t( blend.src_blend_factor ) ],
                factors[ size_t( blend.dst_blend_factor ) ] );
            BlendEquation( equations[ size_t( blend.blend_func ) ] );
        }
        else
            Disable( GL_BLEND );

        if( polygon.do_activate && polygon.cm != g::cull_mode::none )
        {
            Enable( GL_CULL_FACE );
            FrontFace( polygon.ff == g::front_face::clock_wise ? GL_CW : GL_CCW );
            CullFace( polygon.cm == g::cull_mode::back ? GL_BACK : GL_FRONT );
        }
        else
            Disable( GL_CULL_FACE );

        if( depth.do_activate )
        {
            Enable( GL_DEPTH_TEST );
            DepthFunc( depth.compare_funk == g::depth_compare::less ? GL_LESS : GL_LEQUAL );
        }
        else
            Disable( GL_DEPTH_TEST );

        auto const & clears = rs.clear_s.ss;
        if( clear && clears.do_activate )
        {
            GLbitfield mask = 0;
            if( clears.do_color_clear )
            {
                auto const & color = clears.clear_color;
                ClearColor( color.x(), color.y(), color.z(), color.w() );
                mask |= GL_COLOR_BUFFER_BIT;
            }
            if( clears.do_depth_clear )
            {
                DepthMask( GL_TRUE );
                ClearDepthf( 1.0f );
                mask |= GL_DEPTH_BUFFER_BIT;
            }
            Clear( mask );
        }
        DepthMask( depth.do_depth_write ? GL_TRUE : GL_FALSE );
        return check( "Apply render state" );
    }
};

es3_backend::es3_backend( void_ptr_t const gles_module ) noexcept
{
    _pimpl = motor::memory::global_t::alloc< pimpl >( "es3_backend::pimpl" );
    _pimpl->bid = get_bid();
    _pimpl->active = _pimpl->load( static_cast< HMODULE >( gles_module ) );
    if( !valid() ) fail( "GLES 3.0 could not be initialized" );
}

es3_backend::~es3_backend( void_t ) noexcept
{
    motor::memory::global_t::dealloc( _pimpl );
}

bool_t es3_backend::valid( void_t ) const noexcept
{
    return _pimpl->active;
}

void_t es3_backend::on_context_destruction( void_t ) noexcept
{
    _pimpl->active = false;
}

void_t es3_backend::set_window_info( window_info_cref_t info ) noexcept
{
    _pimpl->window = info;
}

g::result es3_backend::configure( g::msl_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    g::shader_object_t shader( obj->name() );
    auto const result = _pimpl->translate( obj, shader );
    using state = g::compilation_listener_t::state;
    obj->for_each( [ & ]( g::compilation_listener_mtr_t const listener )
    {
        if( listener )
            listener->set( result == g::result::ok ? state::successful : state::failed,
                shader.shader_bindings() );
    } );
    return result;
}

g::result es3_backend::configure( g::shader_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    return _pimpl->build( obj, *obj );
}

g::result es3_backend::configure( g::render_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    if( obj->get_num_geometry() == 0 || obj->get_shader().empty() )
        return fail( "Expected a render object linked to geometry and a shader" );
    return _pimpl->install( obj, _pimpl->renders, motor::string_t( obj->get_shader() ) );
}

g::result es3_backend::configure( g::state_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    motor::vector< g::render_state_sets_t > sets;
    obj->for_each(
        [ & ]( size_t const, g::render_state_sets_cref_t rs ) { sets.push_back( rs ); } );
    // A dynamic list can be empty until the first frame. push() checks its index.
    return _pimpl->install( obj, _pimpl->states, std::move( sets ) );
}

g::result es3_backend::configure( g::geometry_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    return _pimpl->upload( obj );
}

g::result es3_backend::update( g::geometry_object_mtr_t const obj ) noexcept
{
    if( !obj || obj->get_oid( get_bid() ) == invalid_id ) return g::result::invalid_argument;
    return configure( obj );
}

g::result es3_backend::configure( g::image_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    return _pimpl->upload( obj );
}

g::result es3_backend::update( g::image_object_mtr_t const obj ) noexcept
{
    if( !obj || obj->get_oid( get_bid() ) == invalid_id ) return g::result::invalid_argument;
    return configure( obj );
}

g::result es3_backend::release( g::msl_object_mtr_t const obj ) noexcept
{
    return _pimpl->release( obj, _pimpl->programs );
}

g::result es3_backend::release( g::shader_object_mtr_t const obj ) noexcept
{
    return _pimpl->release( obj, _pimpl->programs );
}

g::result es3_backend::release( g::geometry_object_mtr_t const obj ) noexcept
{
    return _pimpl->release( obj, _pimpl->geometries );
}

g::result es3_backend::release( g::image_object_mtr_t const obj ) noexcept
{
    return _pimpl->release( obj, _pimpl->textures );
}

g::result es3_backend::release( g::state_object_mtr_t const obj ) noexcept
{
    return _pimpl->release( obj, _pimpl->states );
}

g::result es3_backend::release( g::render_object_mtr_t const obj ) noexcept
{
    return _pimpl->release( obj, _pimpl->renders );
}

g::result es3_backend::push(
    g::state_object_mtr_t const obj, size_t const index, bool_t const ) noexcept
{
    auto & stack = _pimpl->stack;
    if( !valid() || !obj || stack.empty() ) return g::result::invalid_argument;
    if( obj->check_and_reset_changed( get_bid() ) && configure( obj ) != g::result::ok )
        return g::result::failed;
    auto const iter = _pimpl->states.find( obj->get_oid( get_bid() ) );
    if( iter == _pimpl->states.end() || index >= iter->second.size() )
        return fail( "Invalid render state" );

    auto const & delta = iter->second[ index ];
    auto const next = stack.back() + delta;
    auto const result = _pimpl->apply( next, delta.clear_s.do_change );
    if( result != g::result::ok ) return result;
    // Gen4 clients pair every push with a pop, including ImGui's push(..., false).
    stack.push_back( next );
    return result;
}

g::result es3_backend::pop( pop_type const type ) noexcept
{
    auto & stack = _pimpl->stack;
    if( !valid() || type != pop_type::render_state || stack.size() < 2 )
        return fail( "Render state stack underflow" );
    stack.pop_back();
    return _pimpl->apply( stack.back(), false );
}

// Keep a placeholder for every failed prepare so the next execute still gets its own draw.
g::result es3_backend::prepare_render(
    g::msl_object_mtr_t const obj, render_detail_cref_t rd ) noexcept
{
    return _pimpl->prepare( _pimpl->pending.emplace_back(), obj, rd );
}

g::result es3_backend::prepare_render(
    g::render_object_mtr_t const obj, render_detail_cref_t rd ) noexcept
{
    return _pimpl->prepare( _pimpl->pending.emplace_back(), obj, rd );
}

void_t es3_backend::commit_frame_snapshot( void_t ) noexcept
{
    _pimpl->frame.swap( _pimpl->pending );
    _pimpl->pending.clear();
    _pimpl->cursor = 0;
}

g::result es3_backend::render( render_detail_cref_t rd ) noexcept
{
    if( _pimpl->cursor >= _pimpl->frame.size() ) return g::result::not_prepared;
    return _pimpl->execute( _pimpl->frame[ _pimpl->cursor++ ], rd );
}

g::result es3_backend::render( g::msl_object_mtr_t const obj, render_detail_cref_t rd ) noexcept
{
    draw command;
    auto const result = _pimpl->prepare( command, obj, rd );
    return result == g::result::ok ? _pimpl->execute( command, rd ) : result;
}

g::result es3_backend::render( g::render_object_mtr_t const obj, render_detail_cref_t rd ) noexcept
{
    draw command;
    auto const result = _pimpl->prepare( command, obj, rd );
    return result == g::result::ok ? _pimpl->execute( command, rd ) : result;
}

void_t es3_backend::render_begin( void_t ) noexcept
{
    if( !valid() ) return;
    _pimpl->stack.clear();
    _pimpl->stack.emplace_back( default_render_states() );

    // As on GL4, clear the window once per frame. Keep the clear out of the
    // state stack so restoring a state never erases a pass.
    auto initial = _pimpl->stack.back();
    initial.clear_s.ss.do_activate = true;
    initial.clear_s.ss.do_color_clear = true;
    initial.clear_s.ss.do_depth_clear = true;
    _pimpl->apply( initial, _pimpl->target == invalid_id );
}

void_t es3_backend::render_end( void_t ) noexcept
{
    _pimpl->stack.clear();
    _pimpl->capture_target = invalid_id;
    if( valid() && _pimpl->target != invalid_id ) _pimpl->bind_framebuffer( invalid_id );
    _pimpl->frame.clear();
    _pimpl->cursor = 0;
}

g::result es3_backend::configure( g::streamout_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    return _pimpl->create_stream( obj, false );
}

g::result es3_backend::release( g::streamout_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    if( _pimpl->capture_target == obj->get_oid( get_bid() ) ) _pimpl->capture_target = invalid_id;
    return _pimpl->release( obj, _pimpl->streams );
}

g::result es3_backend::update( g::streamout_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    return _pimpl->create_stream( obj, true );
}

g::result es3_backend::use( g::streamout_object_mtr_t const obj ) noexcept
{
    if( !valid() ) return g::result::invalid;
    if( !obj ) return unuse( unuse_type::streamout );
    auto const id = obj->get_oid( get_bid() );
    if( !_pimpl->streams.contains( id ) )
    {
        _pimpl->capture_target = invalid_id;
        return fail( "Streamout has not been configured: " + obj->name() );
    }
    _pimpl->capture_target = id;
    return g::result::ok;
}

g::result es3_backend::configure( g::array_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    return _pimpl->upload( obj, false );
}

g::result es3_backend::release( g::array_object_mtr_t const obj ) noexcept
{
    return _pimpl->release( obj, _pimpl->arrays );
}

g::result es3_backend::update( g::array_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    return _pimpl->upload( obj, true );
}

g::result es3_backend::configure( g::framebuffer_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    return _pimpl->create_framebuffer( obj );
}

g::result es3_backend::release( g::framebuffer_object_mtr_t const obj ) noexcept
{
    if( !valid() || !obj ) return g::result::invalid_argument;
    if( _pimpl->target != invalid_id && _pimpl->target == obj->get_oid( get_bid() ) )
    {
        auto const result = _pimpl->bind_framebuffer( invalid_id );
        if( result != g::result::ok ) return result;
    }
    return _pimpl->release( obj, _pimpl->framebuffers );
}

g::result es3_backend::use( g::framebuffer_object_mtr_t const obj ) noexcept
{
    if( !valid() ) return g::result::invalid;
    if( !obj ) return unuse( unuse_type::framebuffer );
    auto const key = obj->get_oid( get_bid() );
    // A copied object can still refer to the ID from before a resize. Never
    // let the next pass accidentally draw into the previously bound target.
    if( key == invalid_id || !_pimpl->framebuffers.contains( key ) )
    {
        _pimpl->bind_framebuffer( invalid_id );
        return fail( "Framebuffer has not been configured: " + obj->name() );
    }
    return _pimpl->bind_framebuffer( key );
}

g::result es3_backend::unuse( unuse_type const type ) noexcept
{
    if( !valid() ) return g::result::invalid;
    if( type == unuse_type::streamout )
    {
        _pimpl->capture_target = invalid_id;
        return g::result::ok;
    }
    if( type != unuse_type::framebuffer ) return g::result::invalid_argument;
    return _pimpl->bind_framebuffer( invalid_id );
}
} // namespace motor::platform::gen4
