// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "win32_carrier.h"
#include "../../cpu_id.h"

#include <motor/graphics/render_engine.hpp>
#include <motor/graphics/frontend/gen4/frontend.hpp>

#include <motor/log/global.h>

#if MOTOR_GRAPHICS_WGL
#include "../wgl/wgl_context.h"
#endif

#if MOTOR_GRAPHICS_ANGLE
#include "../egl/egl_context.h"
#include <optional>
#endif

#if MOTOR_GRAPHICS_DIRECT3D
#include "../d3d/dx11_context.h"
#endif

#include "../../audio/oal/oal.h"
#include "../../network/network_module_creator.hpp"

#include <motor/concurrent/global.h>

#include <windows.h>
// #include <windowsx.h>

#include <cstdio>

using namespace motor::platform;
using namespace motor::platform::win32;

namespace
{
using namespace motor::core::types;

// Resolve these functions at runtime so older Windows versions retain the legacy path.
uint_t window_dpi( HWND const hwnd ) noexcept
{
    using get_dpi_t = UINT( WINAPI * )( HWND );
    static auto const get_dpi = reinterpret_cast< get_dpi_t >(
        GetProcAddress( GetModuleHandleW( L"user32.dll" ), "GetDpiForWindow" ) );
    uint_t const dpi = get_dpi ? get_dpi( hwnd ) : 0;
    return dpi == 0 ? 96u : dpi;
}

// Win32 virtualizes client coordinates according to the calling thread.
// Scope the change to one Motor window and leave the host process alone.
class window_dpi_scope
{
    using context_t = DPI_AWARENESS_CONTEXT;
    using set_context_t = context_t( WINAPI * )( context_t );
    using get_context_t = context_t( WINAPI * )( HWND );

    static inline auto const set_context = reinterpret_cast< set_context_t >(
        GetProcAddress( GetModuleHandleW( L"user32.dll" ), "SetThreadDpiAwarenessContext" ) );

    context_t _previous = nullptr;

  public:

    explicit window_dpi_scope( bool_t const enabled ) noexcept
    {
        if( !enabled || !set_context ) return;
        _previous = set_context( DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2 );
        if( !_previous ) _previous = set_context( DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE );
    }

    explicit window_dpi_scope( HWND const hwnd ) noexcept
    {
        static auto const get_context = reinterpret_cast< get_context_t >(
            GetProcAddress( GetModuleHandleW( L"user32.dll" ), "GetWindowDpiAwarenessContext" ) );
        if( !get_context || !set_context ) return;
        if( auto const context = get_context( hwnd ) ) _previous = set_context( context );
    }

    window_dpi_scope( window_dpi_scope const & ) = delete;
    window_dpi_scope & operator=( window_dpi_scope const & ) = delete;

    ~window_dpi_scope() noexcept
    {
        if( _previous ) set_context( _previous );
    }
};

bool_t adjust_for_frame( HWND const hwnd, RECT & rect, uint_t const dpi ) noexcept
{
    DWORD const style = DWORD( GetWindowLongPtr( hwnd, GWL_STYLE ) );
    DWORD const ex_style = DWORD( GetWindowLongPtr( hwnd, GWL_EXSTYLE ) );
    BOOL const menu = GetMenu( hwnd ) != nullptr;
    using adjust_rect_t = BOOL( WINAPI * )( LPRECT, DWORD, BOOL, DWORD, UINT );
    static auto const adjust_rect = reinterpret_cast< adjust_rect_t >(
        GetProcAddress( GetModuleHandleW( L"user32.dll" ), "AdjustWindowRectExForDpi" ) );
    BOOL const adjusted = adjust_rect ? adjust_rect( &rect, style, menu, ex_style, dpi )
                                      : AdjustWindowRectEx( &rect, style, menu, ex_style );
    return !motor::log::global_t::error(
        !adjusted, "[win32_carrier] : Could not calculate window size from client size" );
}

bool_t set_client_size( HWND const hwnd, int_t const x, int_t const y, int_t const width,
    int_t const height, UINT const flags ) noexcept
{
    RECT rect = { 0, 0, width, height };
    if( ( flags & SWP_NOSIZE ) == 0 && !adjust_for_frame( hwnd, rect, window_dpi( hwnd ) ) )
        return false;

    // An explicit client size may exceed the desktop's default tracking limits.
    UINT const size_flags = ( flags & SWP_NOSIZE ) == 0 ? SWP_NOSENDCHANGING : 0;
    return !motor::log::global_t::error( !SetWindowPos( hwnd, nullptr, x, y, rect.right - rect.left,
                                             rect.bottom - rect.top, flags | size_flags ),
        "[win32_carrier] : Could not set client size" );
}
} // namespace

#if MOTOR_GRAPHICS_WGL
struct win32_carrier::wgl_pimpl
{
    motor::platform::wgl::wgl_context_t ctx;
    motor::graphics::render_engine_t re;
    motor::graphics::ifrontend_ptr_t fe;
};
#endif

#if MOTOR_GRAPHICS_ANGLE
struct win32_carrier::egl_pimpl
{
    motor::platform::egl::egl_context_t ctx;
    motor::graphics::render_engine_t re;
    std::optional< motor::graphics::gen4::frontend_t > fe;
};
#endif

#if MOTOR_GRAPHICS_DIRECT3D
struct win32_carrier::d3d11_pimpl
{
    motor::platform::directx::dx11_context_t ctx;
    motor::graphics::render_engine_t re;
    motor::graphics::ifrontend_ptr_t fe;
};
#endif
//***********************************************************************
win32_carrier::win32_carrier( void_t ) noexcept
{
    this_t::create_and_register_device_modules();
    this_t::create_and_register_audio_backend();
    this_t::create_and_register_network_modules();

    motor::log::global_t::status(
        "[win32::cpuv] : : " + motor::platform::cpu_id_t::vendor_string() );
    motor::log::global_t::status( "[win32::cpub]: " + motor::platform::cpu_id_t::brand_string() );
    motor::log::global_t::status(
        "[win32::is]: " + motor::platform::cpu_id_t::instruction_sets_string() );
}

//***********************************************************************
win32_carrier::win32_carrier( this_rref_t rhv ) noexcept : base_t( std::move( rhv ) )
{
    _rawinput = motor::move( rhv._rawinput );
    _xinput = motor::move( rhv._xinput );
    _midi = motor::move( rhv._midi );

    _win32_windows = std::move( rhv._win32_windows );
    _queue = std::move( rhv._queue );

    _wgl_windows = std::move( rhv._wgl_windows );
    _d3d11_windows = std::move( rhv._d3d11_windows );
}

//***********************************************************************
win32_carrier::win32_carrier( motor::application::app_mtr_safe_t app ) noexcept
    : base_t( std::move( app ) )
{
    this_t::create_and_register_device_modules();
    this_t::create_and_register_audio_backend();
    this_t::create_and_register_network_modules();

    motor::log::global_t::status(
        "[win32::cpuv] : : " + motor::platform::cpu_id_t::vendor_string() );
    motor::log::global_t::status( "[win32::cpub]: " + motor::platform::cpu_id_t::brand_string() );
    motor::log::global_t::status(
        "[win32::is]: " + motor::platform::cpu_id_t::instruction_sets_string() );
}

//***********************************************************************
win32_carrier::~win32_carrier( void_t ) noexcept
{
    motor::memory::release_ptr( _rawinput );
    motor::memory::release_ptr( _xinput );
    motor::memory::release_ptr( _midi );
}

//***********************************************************************
motor::application::result win32_carrier::on_exec( void_t ) noexcept
{
    _clock_t::time_point tp_begin = _clock_t::now();

    _work_event = CreateEventW( nullptr, FALSE, FALSE, nullptr );
    size_t const concurrnt_id = motor::concurrent::global_t::register_work_event_notify(
        [ event = _work_event ]( void_t ) { SetEvent( event ); } );

    while( !_done )
    {
        // should be called in the main carrier!
        // but that requires a different handling of the while loop.
        motor::concurrent::global_t::update();

        {
            _clock_t::duration const dur = _clock_t::now() - tp_begin;
            tp_begin = _clock_t::now();

            size_t const micro =
                std::chrono::duration_cast< std::chrono::microseconds >( dur ).count();

            // required for now, otherwise the application stalls.
            if( micro == 0 )
            {
                auto const sleep_micro = motor::application::carrier::get_cpu_sleep();
                std::this_thread::sleep_for(
                    std::max( sleep_micro, std::chrono::microseconds( 1 ) ) );
            }
        }

        // motor::log::global_t::status( "main loop: " + motor::to_string(micro) ) ;

        // this also determines the maximum frame
        // rate of rendering windows
        // std::this_thread::sleep_for( std::chrono::milliseconds(2) )  ;

        {
            // The main message loop
            {
                MSG msg;
                for( auto & d : _win32_windows )
                {
                    window_dpi_scope const dpi_scope( d.hwnd );
                    while( PeekMessage( &msg, d.hwnd, 0, 0, PM_REMOVE ) )
                    {
                        TranslateMessage( &msg );
                        DispatchMessage( &msg );

                        _rawinput->handle_input_event(
                            msg.hwnd, msg.message, msg.wParam, msg.lParam );
                    }

                    // handle all incoming messages directed to the window
                    {
                        motor::application::window_message_listener_t::state_vector states;
                        if( d.lsn->swap_and_reset( states ) )
                        {
                            this_t::handle_messages( d, states );
                        }
                    }
                }
            }

            // test window destruction
            {
                this_t::handle_destroyed();
            }

#if MOTOR_GRAPHICS_WGL

            // update wgl window context
            // must be done here. If the window is closed,
            // the window handle is not valid anymore and must be
            // destructed in this class first.
            {
                for( auto & d : _wgl_windows )
                {
                    window_dpi_scope const dpi_scope( d.hwnd );
                    bool_t need_vsync_change = false;
                    bool_t do_vsync = false;

                    this_t::find_window_info( d.hwnd, [ & ]( this_t::win32_window_data_ref_t wd )
                    {
                        // set frame time
                        {
                            char tmp_text[ 2048 ];

                            size_t const milli = d.micro_rnd / 1000;
                            size_t const fps =
                                size_t( 1.0 / ( double_t( d.micro_rnd ) / 1000000.0 ) );

                            sprintf_s( tmp_text, "%s [ %zd ms; %zd fps; %zd mrs ]",
                                wd.window_text.c_str(), milli, fps,
                                size_t( motor::application::carrier::get_cpu_sleep().count() ) );

#if 1
                            SetWindowText( wd.hwnd, tmp_text );
#else
                            SetWindowText(
                                wd.hwnd, ( wd.window_text + " [" + motor::to_string( milli ) +
                                             " ms; " + motor::to_string( fps ) + " fps]" )
                                             .c_str() );
#endif
                        }

                        // set vsync
                        {
                            if( wd.sv.vsync_msg_changed )
                            {
                                need_vsync_change = true;
                                do_vsync = wd.sv.vsync_msg.on_off;
                                wd.sv.vsync_msg_changed = false;
                            }
                        }
                    } );

                    // could be threaded
                    {
                        // may fail if window is already closed! So need to ask.
                        if( d.ptr->ctx.activate() == motor::platform::result::ok )
                        {
                            if( need_vsync_change )
                            {
                                d.ptr->ctx.vsync( do_vsync );
                            }

                            if( d.ptr->re.can_execute() )
                            {
                                {
                                    RECT rect;
                                    GetClientRect( d.hwnd, &rect );

                                    d.ptr->ctx.borrow_backend()->set_window_info(
                                        { size_t( rect.right - rect.left ),
                                            size_t( rect.bottom - rect.top ) } );
                                }

                                d.ptr->ctx.borrow_backend()->render_begin();
                                d.ptr->re.execute_prepare();
                                // wakeup app, so rendering can start while swapping
                                {
                                    motor::application::app_t::carrier_accessor ca(
                                        this_t::borrow_app() );
                                    ca.notify_update();
                                }
                                d.ptr->re.execute();
                                d.ptr->ctx.borrow_backend()->render_end();

                                d.ptr->ctx.swap();

                                d.micro_rnd =
                                    std::chrono::duration_cast< std::chrono::microseconds >(
                                        _clock_t::now() - d.rnd_beg )
                                        .count();
                                d.rnd_beg = _clock_t::now();
                            }
                            else
                            {
                                // d.ptr->ctx.swap() ;
                            }

// performance tests showed that deavtivating
// a context costs time. so we just switch
// to another context if mutliple windows are used.
#if 1
                            d.ptr->ctx.context_switched_externally();
#else
                            d.ptr->ctx.deactivate();
#endif
                        }
                        else if( d.ptr->re.can_execute() )
                        {
                            d.ptr->re.force_clear();
                        }
                    }
                }
            }

#endif

#if MOTOR_GRAPHICS_ANGLE
            for( auto & d : _win32_windows )
            {
                auto * const p = d.egl;
                if( !p || ( !d.sv.vsync_msg_changed && !p->re.can_execute() ) ) continue;
                window_dpi_scope const dpi_scope( d.hwnd );

                if( no_success( p->ctx.activate() ) )
                {
                    if( p->re.can_execute() ) p->re.force_clear();
                    if( IsWindow( d.hwnd ) ) DestroyWindow( d.hwnd );
                    SetEvent( _work_event );
                    continue;
                }

                if( d.sv.vsync_msg_changed )
                {
                    p->ctx.vsync( d.sv.vsync_msg.on_off );
                    d.sv.vsync_msg_changed = false;
                }

                if( !p->re.can_execute() ) continue;

                // Finish pending release commands even after WM_DESTROY.
                RECT rect{};
                bool_t const present = GetClientRect( d.hwnd, &rect ) && rect.right > rect.left &&
                                       rect.bottom > rect.top;
                auto * const backend = p->ctx.borrow_backend();
                if( present )
                {
                    backend->set_window_info(
                        { size_t( rect.right - rect.left ), size_t( rect.bottom - rect.top ) } );
                }

                backend->render_begin();
                p->re.execute_prepare();
                motor::application::app_t::carrier_accessor ca( this_t::borrow_app() );
                ca.notify_update();
                p->re.execute();
                backend->render_end();

                if( present && no_success( p->ctx.swap() ) )
                {
                    DestroyWindow( d.hwnd );
                    SetEvent( _work_event );
                }
            }
#endif

#if MOTOR_GRAPHICS_DIRECT3D

            // update d3d11 window context
            // must be done here. If the window is closed,
            // the window handle is not valid anymore and must be
            // destructed in this class first.
            {
                for( auto & d : _d3d11_windows )
                {
                    window_dpi_scope const dpi_scope( d.hwnd );
#if 0
                    // we can try to access the renderer a few times and
                    // wait for unlocking.
                    {
                        size_t trys = 5 ;
                        while( --trys > 0 && !d.ptr->re.can_execute() )
                        {
                            std::this_thread::sleep_for( std::chrono::microseconds(10) ) ;
                        }
                    }
#endif

                    // could be threaded
                    {
                        if( d.ptr->re.can_execute() )
                        {
                            d.ptr->ctx.activate();

                            {
                                RECT rect;
                                GetClientRect( d.hwnd, &rect );

                                d.ptr->ctx.borrow_backend()->set_window_info(
                                    { size_t( rect.right - rect.left ),
                                        size_t( rect.bottom - rect.top ) } );
                            }

                            d.ptr->ctx.borrow_backend()->render_begin();
                            d.ptr->re.execute_prepare();

                            // wakeup app, so rendering can start while swapping
                            {
                                motor::application::app_t::carrier_accessor ca(
                                    this_t::borrow_app() );
                                ca.notify_update();
                            }

                            d.ptr->re.execute();
                            d.ptr->ctx.borrow_backend()->render_end();

                            d.ptr->ctx.swap();

                            d.micro_rnd = std::chrono::duration_cast< std::chrono::microseconds >(
                                _clock_t::now() - d.rnd_beg )
                                              .count();
                            d.rnd_beg = _clock_t::now();

                            d.ptr->ctx.deactivate();

                            d.frame_miss = 0;
                        }
                    }

                    this_t::find_window_info( d.hwnd, [ & ]( this_t::win32_window_data_ref_t wd )
                    {
                        // set frame time
                        {
                            uint_t const milli = uint_t( d.micro_rnd / 1000 );
                            uint_t const fps =
                                d.micro_rnd == 0
                                    ? 0
                                    : uint_t( 1.0 / ( double_t( d.micro_rnd ) / 1000000.0 ) );

                            char buffer[ 100 ];

                            std::snprintf( buffer, 100, "%s [%3d ms; %3d fps ; %3d miss; %3zu mcs]",
                                wd.window_text.c_str(), milli, fps, d.frame_miss,
                                size_t( motor::application::carrier::get_cpu_sleep().count() ) );
                            SetWindowText( wd.hwnd, buffer );
                        }

                        // set vsync
                        {
                            if( wd.sv.vsync_msg_changed )
                            {
                                d.ptr->ctx.vsync( wd.sv.vsync_msg.on_off );
                                wd.sv.vsync_msg_changed = false;
                            }
                        }
                    } );
                }
            }

#endif

            // test window queue for creation
            {
                std::lock_guard< std::mutex > lk( _mtx_queue );
                for( auto & d : _queue )
                {
                    window_dpi_scope const dpi_scope( d.wi.dpi_aware );
                    size_t const wnd_idx = _win32_windows.size();
                    HWND hwnd = this_t::create_win32_window( d.wi );

                    {
                        win32_window_data wd;
                        wd.hwnd = hwnd;
                        wd.dpi_aware = d.wi.dpi_aware;
                        wd.sv.dpi_msg = { 0, 0 };
                        wd.wnd = d.wnd;
                        wd.lsn = d.lsn;
                        wd.window_text = d.wi.window_name;
                        wd.sv.fulls_msg = { d.wi.fullscreen ? motor::application::three_state::on
                                                            : motor::application::three_state::off,
                            d.wi.borderless ? motor::application::three_state::on
                                            : motor::application::three_state::off };
                        wd.sv.resize_msg = {
                            true, d.wi.x, d.wi.y, true, size_t( d.wi.w ), size_t( d.wi.h ) };

                        _win32_windows.emplace_back( wd );
                    }

                    // deduce auto graphics api type
                    if( d.wi.gen == motor::application::graphics_generation::gen4_auto )
                    {
#if MOTOR_GRAPHICS_DIRECT3D
                        d.wi.gen = motor::application::graphics_generation::gen4_d3d11;
#elif MOTOR_GRAPHICS_WGL
                        d.wi.gen = motor::application::graphics_generation::gen4_gl4;
#else
                        d.wi.gen = motor::application::graphics_generation::none;
#endif
                    }

#if MOTOR_GRAPHICS_WGL
                    if( d.wi.gen == motor::application::graphics_generation::gen4_gl4 )
                    {
                        _win32_windows.back().window_text =
                            " [gl4 #" + motor::to_string( wnd_idx ) + "]";

                        motor::platform::wgl::wgl_context_t ctx;

                        auto const res = ctx.create_context( hwnd );
                        if( motor::platform::success( res ) )
                        {
                            ctx.activate();
                            ctx.clear_now( motor::math::vec4f_t( 0.0f, 0.5f, 0.3f, 1.0f ) );
                            ctx.swap();
                            ctx.clear_now( motor::math::vec4f_t( 0.0f, 0.5f, 0.3f, 1.0f ) );
                            ctx.swap();
                            ctx.deactivate();

                            this_t::wgl_pimpl * pimpl = motor::memory::global_t::alloc(
                                this_t::wgl_pimpl( { std::move( ctx ) } ),
                                "[win32_carrier] : wgl context" );

                            pimpl->fe = motor::memory::global_t::alloc(
                                motor::graphics::gen4::frontend_t(
                                    &pimpl->re, pimpl->ctx.borrow_backend() ),
                                "[carrier32] : gen4 frontend" );

                            _win32_windows.back().wnd->set_renderable( &pimpl->re, pimpl->fe );

                            _wgl_windows.emplace_back(
                                wgl_window_data( { hwnd, pimpl, _clock_t::now() } ) );

                            pimpl->re.set_work_notify(
                                [ event = _work_event ]( void_t ) { SetEvent( event ); } );
                        }
                        else
                        {
                            motor::log::global_t::critical(
                                "Wanted to create a WGL window but could not." );
                        }
                    }
#endif

                    if( d.wi.gen == motor::application::graphics_generation::gen4_es3 )
                    {
                        auto & wd = _win32_windows.back();
#if MOTOR_GRAPHICS_ANGLE
                        auto const sibling = std::find_if( _win32_windows.begin(),
                            _win32_windows.end(), []( win32_window_data_cref_t window )
                        { return window.egl != nullptr; } );
                        auto * const shared =
                            sibling != _win32_windows.end() ? &sibling->egl->ctx : nullptr;
                        auto * const p = motor::memory::global_t::alloc< this_t::egl_pimpl >(
                            "[win32_carrier] EGL window" );

                        if( success( p->ctx.create_context( hwnd, shared ) ) )
                        {
                            wd.egl = p;
                            wd.window_text = " [gles3 #" + motor::to_string( wnd_idx ) + "]";
                            SetWindowTextA( hwnd, wd.window_text.c_str() );

                            p->fe.emplace( &p->re, p->ctx.borrow_backend() );
                            p->re.set_work_notify(
                                [ event = _work_event ]( void_t ) { SetEvent( event ); } );
                            wd.wnd->set_renderable( &p->re, &*p->fe );
                        }
                        else
                        {
                            motor::memory::global_t::dealloc( p );
                        }
#else
                        motor::log::global_t::error(
                            "[win32_carrier] ES 3 requires MOTOR_GRAPHICS_ANGLE." );
#endif
                        if( !wd.egl )
                        {
                            // WM_DESTROY queues the handle synchronously. Retire it before
                            // the next message pass can apply startup resize/show requests.
                            DestroyWindow( hwnd );
                            this_t::handle_destroyed();
                            continue;
                        }
                    }

#if MOTOR_GRAPHICS_DIRECT3D
                    if( d.wi.gen == motor::application::graphics_generation::gen4_d3d11 )
                    {
                        _win32_windows.back().window_text =
                            " [d3d11 #" + motor::to_string( wnd_idx ) + "]";

                        motor::platform::directx::dx11_context_t ctx;

                        auto const res = ctx.create_context( hwnd );
                        if( motor::platform::success( res ) )
                        {
                            ctx.activate();
                            ctx.clear_now( motor::math::vec4f_t( 0.0f, 0.5f, 0.3f, 1.0f ) );
                            ctx.swap();
                            ctx.clear_now( motor::math::vec4f_t( 0.0f, 0.5f, 0.3f, 1.0f ) );
                            ctx.swap();
                            ctx.deactivate();

                            this_t::d3d11_pimpl * pimpl = motor::memory::global_t::alloc(
                                this_t::d3d11_pimpl( { std::move( ctx ) } ),
                                "[win32_carrier] : d3d11 context" );

                            pimpl->fe = motor::memory::global_t::alloc(
                                motor::graphics::gen4::frontend_t(
                                    &pimpl->re, pimpl->ctx.borrow_backend() ),
                                "[carrier32] : gen4 frontend" );

                            _win32_windows.back().wnd->set_renderable( &pimpl->re, pimpl->fe );

                            _d3d11_windows.emplace_back( d3d11_window_data(
                                { hwnd, pimpl, this_t::_clock_t::now(), 0, 0 } ) );

                            pimpl->re.set_work_notify(
                                [ event = _work_event ]( void_t ) { SetEvent( event ); } );
                        }
                        else
                        {
                            motor::log::global_t::critical(
                                "Wanted to create a D3D11 window but could not." );
                        }
                    }
#endif

                    if( d.wi.gen == motor::application::graphics_generation::none )
                    {
                        motor::log::global_t::error(
                            "Wanted to create a graphics window but no api chosen or available." );
                    }

                    // For a DPI-aware window publish both metrics before enabling the first frame.
                    auto & window = _win32_windows.back();
                    if( window.dpi_aware ) this_t::send_resize( window );
                    this_t::send_create( window );
                    if( !window.dpi_aware ) this_t::send_resize( window );
                }
                _queue.clear();
            }
        }

        if( _done ) break;

        // any work ready
        {
            std::lock_guard< std::mutex > lk( _mtx_queue );
            if( _queue.size() > 0 ) continue;
        }

        DWORD const result = MsgWaitForMultipleObjectsEx(
            1, &_work_event, INFINITE, QS_ALLINPUT, MWMO_INPUTAVAILABLE );

        if( result == WAIT_FAILED )
        {
            motor::log::global_t::error(
                "[MsgWaitForMultipleObjectsEx] : Waiting for messages failed" );
            break;
        }
    }

    // in case while broke earlier.
    this_t::handle_destroyed();

    for( auto const & d : _win32_windows )
    {
        CloseWindow( d.hwnd );
        while( !this_t::handle_destroyed_hwnd( d.hwnd ) );
    }

    motor::concurrent::global_t::unregister_work_event_notify( concurrnt_id );

    CloseHandle( _work_event );

    return motor::application::result::ok;
}

//***********************************************************************
motor::application::result win32_carrier::close( void_t ) noexcept
{
    _done = true;
    SetEvent( _work_event );
    return motor::application::result::ok;
}

//***********************************************************************
void_t win32_carrier::create_and_register_device_modules( void_t ) noexcept
{
    _rawinput = motor::memory::create_ptr< motor::platform::win32::rawinput_module_t >(
        "[win32] : raw input module" );

    _xinput = motor::memory::create_ptr< motor::platform::win32::xinput_module_t >(
        "[win32] : xinput module" );

    _midi = motor::memory::create_ptr< motor::platform::win32::midi_module_t >(
        "[win32] : midi module" );

    this_t::get_dev_system()->add_module( motor::share( _rawinput ) );
    this_t::get_dev_system()->add_module( motor::share( _xinput ) );
    this_t::get_dev_system()->add_module( motor::share( _midi ) );
}

//***********************************************************************
void_t win32_carrier::create_and_register_audio_backend( void_t ) noexcept
{
    motor::platform::oal_backend_mtr_t bend =
        motor::memory::global_t::create( motor::platform::oal_backend_t(),
            "[win32_carrier] : created oal backend and passed to carrier audio system." );

    motor::audio::system::controller( this->get_audio_system() ).start( motor::move( bend ) );
}

//***********************************************************************
void_t win32_carrier::create_and_register_network_modules( void_t ) noexcept
{
    this_t::network_system()->add_module( motor::platform::network_module_creator::create() );
}

//***********************************************************************
motor::application::iwindow_mtr_safe_t win32_carrier::create_window(
    motor::application::window_info_cref_t info ) noexcept
{
    motor::application::window_mtr_t wnd =
        motor::memory::create_ptr< motor::application::window_t >(
            "[win32_carrier] : window handle" );

    motor::application::window_message_listener_mtr_t lsn =
        motor::memory::create_ptr< motor::application::window_message_listener_t >(
            "[win32_carrier] : window message listener" );

    wnd->register_in( motor::share( lsn ) );

    {
        std::lock_guard< std::mutex > lk( _mtx_queue );
        _queue.emplace_back( this_t::window_queue_msg_t{ info, wnd, lsn } );
    }

    SetEvent( _work_event );

    return motor::unique( motor::memory::copy_ptr( wnd ) );
}

//***********************************************************************
HWND win32_carrier::create_win32_window( motor::application::window_info_cref_t wi ) noexcept
{
    HINSTANCE hinst = GetModuleHandle( 0 );

    static size_t window_number = 0;
    motor::string_t class_name = wi.window_name + " " + motor::to_string( window_number++ );

    HWND hwnd;
    WNDCLASSA wndclass;

    wndclass.style = CS_HREDRAW | CS_VREDRAW | CS_OWNDC;
    wndclass.lpfnWndProc = this_t::WndProc;
    wndclass.cbClsExtra = 0;
    wndclass.cbWndExtra = 0;
    wndclass.hInstance = hinst;
    wndclass.hIcon = LoadIcon( 0, IDI_APPLICATION );
    wndclass.hCursor = LoadCursor( 0, IDC_ARROW );
    wndclass.hbrBackground = (HBRUSH)GetStockObject( WHITE_BRUSH );
    wndclass.lpszMenuName = 0;
    wndclass.lpszClassName = class_name.c_str();

    //_name = wi.window_name ;

    if( motor::log::global::error(
            !RegisterClassA( &wndclass ), "[window::create_window] : RegisterClassA" ) )
        exit( 0 );

    DWORD ws_style;
    DWORD ws_ex_style;

    int start_x = wi.x; // GetSystemMetrics(SM_CXSCREEN) >> 2 ;
    int start_y = wi.y; // GetSystemMetrics(SM_CYSCREEN) >> 2 ;
    int width = wi.w;   // GetSystemMetrics(SM_CXSCREEN) >> 1 ;
    int height = wi.h;  // GetSystemMetrics(SM_CYSCREEN) >> 1 ;

    {
        ShowCursor( wi.show_cursor );
        //_is_cursor = wil.show_cursor ;
    }

    if( wi.fullscreen )
    {
        ws_ex_style = WS_EX_APPWINDOW /*& ~(WS_EX_DLGMODALFRAME |
                      WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE )*/
            ;
        ws_style = WS_POPUP;
        start_x = start_y = 0;
        width = GetSystemMetrics( SM_CXSCREEN );
        height = GetSystemMetrics( SM_CYSCREEN );
        //_is_fullscreen = true ;
    }
    else
    {
        ws_ex_style = WS_EX_APPWINDOW; // | WS_EX_WINDOWEDGE ;

        if( wi.borderless )
        {
            ws_style = WS_POPUP;
        }
        else
        {
            ws_style = WS_OVERLAPPEDWINDOW;
        }
    }

    hwnd = CreateWindowEx( ws_ex_style, class_name.c_str(), wi.window_name.c_str(),
        ws_style, // | WS_CLIPSIBLINGS | WS_CLIPCHILDREN,
        start_x, start_y, width, height, 0, 0, hinst, 0 );

    if( motor::log::global::error(
            hwnd == NULL, "[window::create_window] : CreateWindowA failed" ) )
        exit( 0 );

    // Important action here. The user data is used pass the object
    // that will perform the callback in the static wndproc
    SetWindowLongPtr( hwnd, GWLP_USERDATA, (LONG_PTR)this );

    // Scale windowed client dimensions once. Fullscreen already uses physical pixels.
    if( wi.dpi_aware && !wi.fullscreen )
    {
        int_t const dpi = int_t( window_dpi( hwnd ) );
        width = MulDiv( width, dpi, 96 );
        height = MulDiv( height, dpi, 96 );
    }
    set_client_size( hwnd, 0, 0, width, height, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE );

    return hwnd;
}

//*******************************************************************************************
LRESULT CALLBACK win32_carrier::WndProc( HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam )
{
    if( GetWindowLongPtr( hwnd, GWLP_USERDATA ) == 0 )
        return DefWindowProc( hwnd, msg, wParam, lParam );

    switch( msg )
    {
    case WM_DWMNCRENDERINGCHANGED:
        break;
    case WM_SYSCOMMAND:
        break;

    case WM_STYLECHANGED:
        break;

    case WM_SHOWWINDOW:
        // this_t::send_show( wParam ) ;
        //  pass-through
        break;

        // requires TrackMouseEvent
    case WM_MOUSELEAVE: {
        this_ptr_t p = (this_ptr_t)GetWindowLongPtr( hwnd, GWLP_USERDATA );
        p->find_window_info( hwnd, [ & ]( this_t::win32_window_data_ref_t wi )
        { p->send_mouse( wi, motor::application::mouse_message::state_type::leave ); } );
    }
    break;

    case WM_MOUSEMOVE: {
        // GET_X_LPARAM requires #include< windowsx.h >
        // int_t x = GET_X_LPARAM( lParam ) ;
        // int_t y = GET_Y_LPARAM( lParam ) ;

        this_ptr_t p = (this_ptr_t)GetWindowLongPtr( hwnd, GWLP_USERDATA );
        p->find_window_info( hwnd, [ & ]( this_t::win32_window_data_ref_t wi )
        { p->send_mouse( wi, motor::application::mouse_message::state_type::move ); } );
    }
    break;

    case WM_MOVE:
    case WM_SIZE:
    case WM_EXITSIZEMOVE: {
        if( msg == WM_SIZE && wParam == SIZE_MINIMIZED ) break;
        auto * const carrier =
            reinterpret_cast< this_ptr_t >( GetWindowLongPtr( hwnd, GWLP_USERDATA ) );
        carrier->find_window_info( hwnd, [ carrier, msg ]( this_t::win32_window_data_ref_t data )
        {
            if( msg != WM_SIZE || data.dpi_aware ) carrier->send_resize( data );
        } );
    }
    break;

    case WM_GETDPISCALEDSIZE: {
        // Windows normally scales the outer bounds. Frame metrics do not scale
        // linearly, so size the client area first and add the target frame.
        if( IsZoomed( hwnd ) || IsIconic( hwnd ) ) break;
        auto * const carrier =
            reinterpret_cast< this_ptr_t >( GetWindowLongPtr( hwnd, GWLP_USERDATA ) );
        bool_t handled = false;
        carrier->find_window_info( hwnd, [ & ]( this_t::win32_window_data_ref_t data )
        {
            if( !data.dpi_aware ||
                data.sv.fulls_msg.fullscreen == motor::application::three_state::on )
                return;
            RECT client{};
            if( !GetClientRect( hwnd, &client ) ) return;
            int_t const old_dpi = int_t( window_dpi( hwnd ) );
            int_t const new_dpi = int_t( wParam );
            client.right = MulDiv( client.right, new_dpi, old_dpi );
            client.bottom = MulDiv( client.bottom, new_dpi, old_dpi );
            if( !adjust_for_frame( hwnd, client, uint_t( new_dpi ) ) ) return;

            auto & size = *reinterpret_cast< SIZE * >( lParam );
            size = { client.right - client.left, client.bottom - client.top };
            handled = true;
        } );
        if( handled ) return TRUE;
    }
    break;

    case WM_DPICHANGED: {
        auto * const carrier =
            reinterpret_cast< this_ptr_t >( GetWindowLongPtr( hwnd, GWLP_USERDATA ) );
        auto const & suggested = *reinterpret_cast< RECT const * >( lParam );
        bool_t handled = false;
        carrier->find_window_info( hwnd, [ & ]( this_t::win32_window_data_ref_t data )
        {
            if( !data.dpi_aware ) return;

            // The suggested rectangle already includes the new non-client area.
            if( data.sv.fulls_msg.fullscreen != motor::application::three_state::on )
            {
                SetWindowPos( hwnd, nullptr, suggested.left, suggested.top,
                    suggested.right - suggested.left, suggested.bottom - suggested.top,
                    SWP_NOACTIVATE | SWP_NOZORDER );
            }
            carrier->send_resize( data );
            handled = true;
        } );
        if( handled ) return 0;
    }
    break;

    case WM_DISPLAYCHANGE:
        // this_t::send_screen_size( hwnd, uint_t(LOWORD(lParam)), uint_t(HIWORD(lParam)) ) ;
        break;

    case WM_ACTIVATE: {
        int bp = 0;
        (void)bp;
    }
    break;
    case WM_SETFOCUS: {
        int bp = 0;
        (void)bp;
    }
    break;

    case WM_SETCURSOR: {
        bool_t handle_it = false;

        this_ptr_t p = (this_ptr_t)GetWindowLongPtr( hwnd, GWLP_USERDATA );
        p->find_window_info( hwnd, [ & ]( this_t::win32_window_data_ref_t wi )
        {
            if( wi.sv.cursor_msg_changed && !wi.sv.cursor_msg.on_off )
            {
                handle_it = true;
            }
        } );

        if( handle_it && ( LOWORD( lParam ) == HTCLIENT ) )
        {
            SetCursor( NULL );
            return TRUE;
        }
    }

    case WM_KILLFOCUS: {
        int bp = 0;
        (void)bp;
    }
    break;

    case WM_PAINT:
        break;
    case WM_USER:
#if 0
        // use wParam==1 for user-controlled window messaging
        if( wParam == WPARAM(1) )
        {
            // check window listener 
            {
                motor::application::window_message_listener_t::state_vector_t states ;
                if( _lsn_in->swap_and_reset(states) )
                {
                    if( states.fulls_msg_changed)
                    {
                        motor::application::toggle_window_t tw ;
                        tw.toggle_fullscreen = states.fulls_msg.on_off ;
                        this_t::send_toggle( tw ) ;
                    }
                    if( states.resize_changed )
                    {
                        motor::application::resize_message_t & msg_ = states.resize_msg ;
                        this_t::send_resize( msg_ ) ;
                    }
                }
            }
        }
#endif

    case WM_QUIT:
        break;

    case WM_CLOSE:
        break;

    case WM_DESTROY: {
        this_ptr_t p = (this_ptr_t)GetWindowLongPtr( hwnd, GWLP_USERDATA );
        p->_destroy_queue.emplace_back( hwnd );
        break;
    }
    }

    return DefWindowProc( hwnd, msg, wParam, lParam );
}

//*******************************************************************************************
void_t win32_carrier::send_destroy( win32_window_data_in_t d ) noexcept
{
    d.wnd->foreach_out( [ & ]( motor::application::iwindow_message_listener_mtr_t l )
    { l->on_message( motor::application::close_message_t{ true } ); } );
}

//*******************************************************************************************
void_t win32_carrier::send_create( win32_window_data_in_t d ) noexcept
{
    d.wnd->foreach_out( [ & ]( motor::application::iwindow_message_listener_mtr_t l )
    { l->on_message( motor::application::create_message_t() ); } );
}

//*******************************************************************************************
void_t win32_carrier::send_resize( win32_window_data_inout_t d ) noexcept
{
    RECT client_rect;
    GetClientRect( d.hwnd, &client_rect );

    RECT window_rect;
    GetWindowRect( d.hwnd, &window_rect );

    int_t const x = int_t( window_rect.left );
    int_t const y = int_t( window_rect.top );

    int_t const w = int_t( client_rect.right - client_rect.left );
    int_t const h = int_t( client_rect.bottom - client_rect.top );

    if( d.dpi_aware )
    {
        uint_t const dpi = window_dpi( d.hwnd );
        if( d.sv.dpi_msg.dpi_x != dpi )
        {
            d.sv.dpi_msg = { dpi, dpi };
            d.wnd->foreach_out(
                [ & ]( motor::application::iwindow_message_listener_mtr_t const listener )
            { listener->on_message( d.sv.dpi_msg ); } );
        }
    }

    motor::application::resize_message const rm{ true, x, y, true, size_t( w ), size_t( h ) };

    d.wnd->foreach_out(
        [ & ]( motor::application::iwindow_message_listener_mtr_t l ) { l->on_message( rm ); } );

    if( d.sv.fulls_msg.fullscreen == motor::application::three_state::off )
    {
        d.sv.resize_msg.x = x;
        d.sv.resize_msg.y = y;
        d.sv.resize_msg.w = w;
        d.sv.resize_msg.h = h;
    }
}

//*******************************************************************************************
void_t win32_carrier::send_mouse(
    win32_window_data_inout_t d, motor::application::mouse_message_t::state_type const st ) noexcept
{
    auto new_state = st;
    auto const old_state = d.sv.mouse_msg.state;

    bool_t const enter_state =
        ( new_state == motor::application::mouse_message_t::state_type::move &&
            old_state == motor::application::mouse_message_t::state_type::leave ) ||
        ( new_state == motor::application::mouse_message_t::state_type::move &&
            old_state == motor::application::mouse_message_t::state_type::none );

    bool_t const leave_state = new_state == motor::application::mouse_message_t::state_type::leave;

    bool_t const move_state = new_state == motor::application::mouse_message_t::state_type::move;

    // enter state
    if( enter_state )
    {
        // reactivate mouse tracking for leave event
        {
            TRACKMOUSEEVENT tme;
            tme.cbSize = sizeof( tme );
            tme.hwndTrack = d.hwnd;
            tme.dwFlags = TME_LEAVE;

            if( !TrackMouseEvent( &tme ) )
            {
                motor::log::global_t::status( "[win32] : TrackMouseEvent failed" );
            }
        }

        new_state = motor::application::mouse_message_t::state_type::enter;
    }
    // leave state
    else if( leave_state )
    {
        new_state = motor::application::mouse_message_t::state_type::leave;
    }
    // move state
    else if( move_state )
    {
        new_state = motor::application::mouse_message_t::state_type::move;
    }

    // send new state to the user
    // do not need move events. those come from the raw input module.
    if( new_state != motor::application::mouse_message_t::state_type::move )
    {
        motor::application::mouse_message_t mm;
        mm.state = new_state;
        d.wnd->foreach_out( [ & ]( motor::application::iwindow_message_listener_mtr_t l )
        { l->on_message( mm ); } );
    }

    d.sv.mouse_msg.state = new_state;
}

//*******************************************************************************************
void_t win32_carrier::handle_messages( win32_window_data_inout_t d,
    motor::application::window_message_listener_t::state_vector_in_t states ) noexcept
{
    if( states.show_changed )
    {
        RECT client;
        GetClientRect( d.hwnd, &client );
        DWORD const visibility = states.show_msg.show ? WS_VISIBLE : 0;

        if( states.show_msg.borderless == motor::application::three_state::on )
        {
            DWORD const style = WS_POPUP | visibility;
            SetWindowLongPtrA( d.hwnd, GWL_STYLE, style );
        }
        else if( states.show_msg.borderless == motor::application::three_state::off )
        {
            DWORD const style = WS_OVERLAPPEDWINDOW | visibility;
            SetWindowLongPtrA( d.hwnd, GWL_STYLE, style );
        }
        else if( states.show_msg.borderless == motor::application::three_state::toggle )
        {
            DWORD style = (DWORD)GetWindowLongPtr( d.hwnd, GWL_STYLE );
            if( style & WS_POPUP ) // its borderless
            {
                style = WS_OVERLAPPEDWINDOW | visibility;
                SetWindowLongPtrA( d.hwnd, GWL_STYLE, style );
            }
            else
            {
                style = visibility | WS_POPUP;
                SetWindowLongPtrA( d.hwnd, GWL_STYLE, style );
            }
        }
        else
        { /*invalid state*/
        }

        set_client_size( d.hwnd, 0, 0, client.right - client.left, client.bottom - client.top,
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED );
        ShowWindow( d.hwnd, states.show_msg.show ? SW_SHOW : SW_HIDE );
        this_t::send_resize( d );
    }

    if( states.fulls_msg_changed )
    {
        motor::application::fullscreen_message_t msg = states.fulls_msg;

        {
            DWORD ws_ex_style = WS_EX_APPWINDOW /*& ~(WS_EX_DLGMODALFRAME |
                            WS_EX_WINDOWEDGE | WS_EX_CLIENTEDGE | WS_EX_STATICEDGE )*/
                ;
            SetWindowLongPtrA( d.hwnd, GWL_EXSTYLE, ws_ex_style );
        }

        {
            if( msg.fullscreen == motor::application::three_state::toggle )
            {
                if( d.sv.fulls_msg.fullscreen == motor::application::three_state::on )
                {
                    msg.fullscreen = motor::application::three_state::off;
                }
                else if( d.sv.fulls_msg.fullscreen == motor::application::three_state::off )
                {
                    msg.fullscreen = motor::application::three_state::on;
                }
            }

            DWORD ws_style = 0;

            if( msg.fullscreen == motor::application::three_state::on )
            {
                ws_style = WS_POPUP;
                d.sv.fulls_msg.fullscreen = motor::application::three_state::on;
            }
            else if( msg.fullscreen == motor::application::three_state::off )
            {
                ws_style = WS_OVERLAPPEDWINDOW;
                d.sv.fulls_msg.fullscreen = motor::application::three_state::off;
            }

            else
            { /*invalid state*/
            }

            SetWindowLongPtrA( d.hwnd, GWL_STYLE, ws_style );
        }

        {
            int_t start_x = 0, start_y = 0;
            int_t width = GetSystemMetrics( SM_CXSCREEN );
            int_t height = GetSystemMetrics( SM_CYSCREEN );

            if( msg.fullscreen == motor::application::three_state::off )
            {
                start_x = d.sv.resize_msg.x;
                start_y = d.sv.resize_msg.y;
                width = int_t( d.sv.resize_msg.w );
                height = int_t( d.sv.resize_msg.h );
            }

            set_client_size(
                d.hwnd, start_x, start_y, width, height, SWP_SHOWWINDOW | SWP_FRAMECHANGED );
            this_t::send_resize( d );
        }
    }

    if( states.resize_changed )
    {
        UINT flags = 0;

        motor::application::resize_message_cref_t msg = states.resize_msg;

        if( !msg.position ) flags |= SWP_NOMOVE;
        if( !msg.resize ) flags |= SWP_NOSIZE;

        if( set_client_size( d.hwnd, msg.x, msg.y, int_t( msg.w ), int_t( msg.h ),
                SWP_NOACTIVATE | SWP_NOZORDER | flags ) )
            this_t::send_resize( d );
    }

    if( states.cursor_msg_changed )
    {
        auto const & msg = states.cursor_msg;
        if( !msg.on_off )
        {
            ShowCursor( FALSE );
            SetCursor( NULL );
        }
        else
        {
            ShowCursor( TRUE );
            SetCursor( LoadCursor( 0, IDC_ARROW ) );
        }

        d.sv.cursor_msg_changed = true;
        d.sv.cursor_msg = msg;
    }

    if( states.vsync_msg_changed )
    {
        d.sv.vsync_msg_changed = true;
        d.sv.vsync_msg = states.vsync_msg;
    }

    if( states.close_changed )
    {
        SetEvent( _work_event );
        CloseWindow( d.hwnd );
        DestroyWindow( d.hwnd );
    }
}

//*******************************************************************************************
void_t win32_carrier::handle_destroyed( void_t ) noexcept
{
    for( auto iter = _destroy_queue.begin(); iter != _destroy_queue.end(); )
    {
        // have to wait until all users of the window are ready.
        if( this_t::handle_destroyed_hwnd( *iter ) )
        {
            iter = _destroy_queue.erase( iter );
            continue;
        }
        ++iter;
    }
}

//*******************************************************************************************
bool_t win32_carrier::handle_destroyed_hwnd( HWND hwnd ) noexcept
{
    auto iter = std::find_if( _win32_windows.begin(), _win32_windows.end(),
        [ & ]( win32_window_data_cref_t d ) { return d.hwnd == hwnd; } );

    assert( iter != _win32_windows.end() );

    this_t::send_destroy( *iter );

    size_t const borrowed = iter->wnd->set_renderable( nullptr, nullptr );
    if( borrowed != 0 ) return false;

#if MOTOR_GRAPHICS_WGL
    // look for wgl windows/context connection
    // and remove those along with the window
    {
        auto iter2 = std::find_if( _wgl_windows.begin(), _wgl_windows.end(),
            [ & ]( wgl_window_data_cref_t d ) { return d.hwnd == hwnd; } );

        if( iter2 != _wgl_windows.end() )
        {
            motor::memory::global_t::dealloc( iter2->ptr->fe );
            motor::memory::global_t::dealloc( iter2->ptr );
            _wgl_windows.erase( iter2 );
        }
    }
#endif

#if MOTOR_GRAPHICS_ANGLE
    if( iter->egl ) motor::memory::global_t::dealloc( iter->egl );
#endif

#if MOTOR_GRAPHICS_DIRECT3D
    // look for d3d11 windows/context connection
    // and remove those along with the window
    {
        auto iter2 = std::find_if( _d3d11_windows.begin(), _d3d11_windows.end(),
            [ & ]( d3d11_window_data_cref_t d ) { return d.hwnd == hwnd; } );

        if( iter2 != _d3d11_windows.end() )
        {
            motor::memory::global_t::dealloc( iter2->ptr->fe );
            motor::memory::global_t::dealloc( iter2->ptr );
            _d3d11_windows.erase( iter2 );
        }
    }
#endif

    motor::memory::release_ptr( iter->wnd );
    motor::memory::release_ptr( iter->lsn );
    _win32_windows.erase( iter );

    return true;
}

//*******************************************************************************************
bool_t win32_carrier::find_window_info(
    HWND hwnd, win32_carrier::find_window_info_funk_t funk ) noexcept
{
    auto iter = std::find_if( _win32_windows.begin(), _win32_windows.end(),
        [ & ]( this_t::win32_window_data_cref_t d ) { return d.hwnd == hwnd; } );

    if( iter == _win32_windows.end() ) return false;

    funk( *iter );

    return true;
}
