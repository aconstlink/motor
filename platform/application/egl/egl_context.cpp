// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "egl_context.h"
#include "../../graphics/gl/es3.h"

#include <motor/log/global.h>
#include <motor/memory/global.h>

#include <EGL/egl.h>

#include <bit>
#include <filesystem>
#include <optional>

using namespace motor::platform;
using namespace motor::platform::egl;

namespace
{
std::filesystem::path angle_directory( void_t ) noexcept
{
    constexpr DWORD capacity = 32768;
    wchar_t path[ capacity ];
    DWORD const length = GetEnvironmentVariableW( L"MOTOR_ANGLE_DIR", path, capacity );
    if( length != 0 )
    {
        if( length >= capacity || !std::filesystem::path( path ).is_absolute() )
        {
            motor::log::global_t::error( "[EGL] MOTOR_ANGLE_DIR must be an absolute directory." );
            return {};
        }

        return path;
    }

    if( GetLastError() != ERROR_ENVVAR_NOT_FOUND )
    {
        motor::log::global_t::error( "[EGL] Could not read MOTOR_ANGLE_DIR." );
        return {};
    }

    DWORD const size = GetModuleFileNameW( nullptr, path, capacity );
    if( size == 0 || size >= capacity )
    {
        motor::log::global_t::error( "[EGL] Cannot locate the executable directory." );
        return {};
    }

    return std::filesystem::path( path ).parent_path();
}

HMODULE load_module( std::filesystem::path const & path ) noexcept
{
    HMODULE const module = LoadLibraryExW(
        path.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32 );
    if( !module )
    {
        DWORD const error = GetLastError();
        motor::log::global_t::error(
            motor::string_t( "[EGL] Failed to load " ) + path.filename().string().c_str() +
            " (Win32 " + motor::to_string( error ) +
            "). Set MOTOR_ANGLE_DIR to an absolute directory containing both ANGLE DLLs "
            "or put them beside the executable." );
    }
    return module;
}

// ANGLE returns the same default EGLDisplay for all the carrier's windows.
// Terminate it and unload the matching DLLs only after the last window closes.
struct angle_display
{
    HMODULE gles = nullptr;
    HMODULE egl = nullptr;
    EGLDisplay display = EGL_NO_DISPLAY;
    EGLConfig config = nullptr;

    PFNEGLGETERRORPROC get_error = nullptr;
    PFNEGLGETDISPLAYPROC get_display = nullptr;
    PFNEGLINITIALIZEPROC initialize = nullptr;
    PFNEGLTERMINATEPROC terminate = nullptr;
    PFNEGLBINDAPIPROC bind_api = nullptr;
    PFNEGLCHOOSECONFIGPROC choose_config = nullptr;
    PFNEGLCREATEWINDOWSURFACEPROC create_surface = nullptr;
    PFNEGLDESTROYSURFACEPROC destroy_surface = nullptr;
    PFNEGLCREATECONTEXTPROC create_context = nullptr;
    PFNEGLDESTROYCONTEXTPROC destroy_context = nullptr;
    PFNEGLMAKECURRENTPROC make_current = nullptr;
    PFNEGLSWAPINTERVALPROC swap_interval = nullptr;
    PFNEGLSWAPBUFFERSPROC swap_buffers = nullptr;

    ~angle_display( void_t ) noexcept
    {
        if( display != EGL_NO_DISPLAY ) terminate( display );
        if( egl ) FreeLibrary( egl );
        if( gles ) FreeLibrary( gles );
    }

    result failure( char_cptr_t const operation ) const noexcept
    {
        EGLint const code = get_error();
        motor::log::global_t::error( motor::string_t( "[EGL] " ) + operation + " failed (EGL " +
                                     motor::to_string( code ) + ")." );
        return result::failed;
    }

    template < typename T >
    bool_t resolve( T & function, char_cptr_t const name ) const noexcept
    {
        function = std::bit_cast< T >( GetProcAddress( egl, name ) );
        return !motor::log::global_t::error(
            !function, motor::string_t( "[EGL] Missing libEGL.dll export " ) + name );
    }

    result open( void_t ) noexcept
    {
        auto const dir = angle_directory();
        if( dir.empty() ) return result::failed;

        gles = load_module( dir / L"libGLESv2.dll" );
        if( !gles ) return result::failed;
        egl = load_module( dir / L"libEGL.dll" );
        if( !egl ) return result::failed;

        if( !resolve( get_error, "eglGetError" ) || !resolve( get_display, "eglGetDisplay" ) ||
            !resolve( initialize, "eglInitialize" ) || !resolve( terminate, "eglTerminate" ) ||
            !resolve( bind_api, "eglBindAPI" ) || !resolve( choose_config, "eglChooseConfig" ) ||
            !resolve( create_surface, "eglCreateWindowSurface" ) ||
            !resolve( destroy_surface, "eglDestroySurface" ) ||
            !resolve( create_context, "eglCreateContext" ) ||
            !resolve( destroy_context, "eglDestroyContext" ) ||
            !resolve( make_current, "eglMakeCurrent" ) ||
            !resolve( swap_interval, "eglSwapInterval" ) ||
            !resolve( swap_buffers, "eglSwapBuffers" ) )
        {
            return result::invalid_extension;
        }

        EGLDisplay const dpy = get_display( EGL_DEFAULT_DISPLAY );
        if( dpy == EGL_NO_DISPLAY ) return failure( "eglGetDisplay" );
        if( !initialize( dpy, nullptr, nullptr ) ) return failure( "eglInitialize" );
        display = dpy;
        if( !bind_api( EGL_OPENGL_ES_API ) ) return failure( "eglBindAPI" );

        EGLint const attributes[] = { EGL_SURFACE_TYPE, EGL_WINDOW_BIT, EGL_RENDERABLE_TYPE,
            EGL_OPENGL_ES3_BIT, EGL_RED_SIZE, 8, EGL_GREEN_SIZE, 8, EGL_BLUE_SIZE, 8,
            EGL_ALPHA_SIZE, 8, EGL_DEPTH_SIZE, 24, EGL_STENCIL_SIZE, 8, EGL_NONE };
        EGLint count = 0;
        if( !choose_config( display, attributes, &config, 1, &count ) )
        {
            return failure( "eglChooseConfig" );
        }
        if( count == 0 )
        {
            motor::log::global_t::error(
                "[EGL] No ES 3 window configuration with RGBA8 and D24S8." );
            return result::failed_gfx_context_creation;
        }

        return result::ok;
    }
};
} // namespace

struct egl_context::pimpl
{
    angle_display * runtime = nullptr;
    EGLSurface surface = EGL_NO_SURFACE;
    EGLContext context = EGL_NO_CONTEXT;
    std::optional< motor::platform::gen4::es3_backend_t > backend;
};

egl_context::~egl_context( void_t ) noexcept
{
    if( !_impl ) return;

    auto & api = *_impl->runtime;
    if( _impl->backend )
    {
        if( no_success( this_t::activate() ) )
        {
            _impl->backend->on_context_destruction();
        }
        _impl->backend.reset();
        api.make_current( api.display, EGL_NO_SURFACE, EGL_NO_SURFACE, EGL_NO_CONTEXT );
    }

    if( _impl->context != EGL_NO_CONTEXT ) api.destroy_context( api.display, _impl->context );
    if( _impl->surface != EGL_NO_SURFACE ) api.destroy_surface( api.display, _impl->surface );

    motor::memory::release_ptr( _impl->runtime );
    motor::memory::global_t::dealloc( _impl );
}

result egl_context::create_context( HWND const hwnd, this_t const * const sibling ) noexcept
{
    if( _impl || !hwnd ||
        ( sibling &&
            ( !sibling->_impl || !sibling->_impl->backend || !sibling->_impl->backend->valid() ) ) )
        return result::invalid_argument;

    _impl = motor::memory::global_t::alloc< pimpl >( "[EGL] window" );
    if( sibling )
    {
        _impl->runtime = motor::memory::copy_ptr( sibling->_impl->runtime );
    }
    else
    {
        _impl->runtime = motor::memory::global_t::create< angle_display >( "[EGL] ANGLE display" );
        auto const res = _impl->runtime->open();
        if( no_success( res ) ) return res;
    }

    auto & api = *_impl->runtime;
    _impl->surface = api.create_surface( api.display, api.config, hwnd, nullptr );
    if( _impl->surface == EGL_NO_SURFACE ) return api.failure( "eglCreateWindowSurface" );

    EGLint const attributes[] = { EGL_CONTEXT_CLIENT_VERSION, 3, EGL_NONE };
    _impl->context = api.create_context( api.display, api.config, EGL_NO_CONTEXT, attributes );
    if( _impl->context == EGL_NO_CONTEXT ) return api.failure( "eglCreateContext (ES 3)" );
    if( no_success( this_t::activate() ) ) return result::failed_gfx_context_creation;

    _impl->backend.emplace( static_cast< void_ptr_t >( api.gles ) );
    if( !_impl->backend->valid() )
    {
        motor::log::global_t::error( "[EGL] Could not initialize the Gen4 ES 3 backend." );
        return result::failed_gfx_context_creation;
    }
    return result::ok;
}

result egl_context::activate( void_t ) noexcept
{
    if( !_impl || _impl->context == EGL_NO_CONTEXT ) return result::context_not_active;
    auto & api = *_impl->runtime;
    if( !api.make_current( api.display, _impl->surface, _impl->surface, _impl->context ) )
    {
        return api.failure( "eglMakeCurrent" );
    }
    return result::ok;
}

result egl_context::vsync( bool_t const enabled ) noexcept
{
    if( !_impl || !_impl->backend ) return result::context_not_active;
    auto & api = *_impl->runtime;
    if( !api.swap_interval( api.display, enabled ? 1 : 0 ) )
        return api.failure( "eglSwapInterval" );
    return result::ok;
}

result egl_context::swap( void_t ) noexcept
{
    if( !_impl || !_impl->backend ) return result::context_not_active;
    auto & api = *_impl->runtime;
    if( !api.swap_buffers( api.display, _impl->surface ) ) return api.failure( "eglSwapBuffers" );
    return result::ok;
}

motor::graphics::gen4::backend_ptr_t egl_context::borrow_backend( void_t ) noexcept
{
    return _impl && _impl->backend ? &*_impl->backend : nullptr;
}
