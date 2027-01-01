// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../typedefs.h"

#include <motor/network/imodule.h>

#include <algorithm>
#include <climits>
#include <memory>
#include <stop_token>
#include <utility>

#if defined( MOTOR_TARGET_OS_WIN )
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace motor::platform::detail
{
namespace net = motor::network;

// A socket belongs to one worker. All operations after name resolution are nonblocking.
class tcp_socket
{
#if defined( MOTOR_TARGET_OS_WIN )
    using handle_t = SOCKET;
    using length_t = int_t;
    static constexpr handle_t invalid = INVALID_SOCKET;
    static constexpr int_t refused = WSAECONNREFUSED;
    static constexpr int_t send_flags = 0;

    static int_t last_error( void_t ) noexcept
    {
        return WSAGetLastError();
    }

    static bool_t retry( int_t const error ) noexcept
    {
        return error == WSAEWOULDBLOCK || error == WSAEINTR;
    }

    bool_t nonblocking( void_t ) const noexcept
    {
        u_long enabled = 1;
        return ::ioctlsocket( _handle, FIONBIO, &enabled ) == 0;
    }
#else
    using handle_t = int_t;
    using length_t = socklen_t;
    static constexpr handle_t invalid = -1;
    static constexpr int_t refused = ECONNREFUSED;
    static constexpr int_t send_flags = MSG_NOSIGNAL;

    static int_t last_error( void_t ) noexcept
    {
        return errno;
    }

    static bool_t retry( int_t const error ) noexcept
    {
        return error == EAGAIN || error == EWOULDBLOCK || error == EINTR || error == EINPROGRESS;
    }

    bool_t nonblocking( void_t ) const noexcept
    {
        auto const flags = ::fcntl( _handle, F_GETFL );
        return flags != -1 && ::fcntl( _handle, F_SETFL, flags | O_NONBLOCK ) == 0;
    }
#endif

    handle_t _handle = invalid;

    explicit tcp_socket( handle_t const handle ) noexcept : _handle( handle )
    {
        if( valid() && !nonblocking() ) close();
    }

    int_t connect_error( std::stop_token const & stop ) const noexcept
    {
        // Check for cancellation even when the peer never answers the SYN.
        while( !stop.stop_requested() )
        {
#if defined( MOTOR_TARGET_OS_WIN )
            fd_set writable, failed;
            FD_ZERO( &writable );
            FD_SET( _handle, &writable );
            failed = writable;
            timeval timeout{ 0, 50000 };
            auto const ready = ::select( 0, nullptr, &writable, &failed, &timeout );
#else
            pollfd fd{ _handle, POLLOUT, 0 };
            auto const ready = ::poll( &fd, 1, 50 );
#endif
            if( ready == 0 ) continue;
            if( ready < 0 && retry( last_error() ) ) continue;
            if( ready < 0 ) return -1;

            int_t error = 0;
            length_t length = sizeof( error );
            if( ::getsockopt( _handle, SOL_SOCKET, SO_ERROR,
                    reinterpret_cast< char_ptr_t >( &error ), &length ) != 0 )
            {
                return -1;
            }

            return error;
        }

        return -1;
    }

  public:

    tcp_socket( void_t ) noexcept = default;
    tcp_socket( tcp_socket const & ) = delete;

    tcp_socket( tcp_socket && other ) noexcept : _handle( std::exchange( other._handle, invalid ) )
    {
    }

    tcp_socket & operator=( tcp_socket && other ) noexcept
    {
        close();
        _handle = std::exchange( other._handle, invalid );
        return *this;
    }

    ~tcp_socket( void_t ) noexcept
    {
        close();
    }

    bool_t valid( void_t ) const noexcept
    {
        return _handle != invalid;
    }

    void_t close( void_t ) noexcept
    {
        if( !valid() ) return;
#if defined( MOTOR_TARGET_OS_WIN )
        ::closesocket( _handle );
#else
        ::close( _handle );
#endif
        _handle = invalid;
    }

    static tcp_socket listen( net::ipv4::binding_point_in_t bp ) noexcept
    {
        sockaddr_in local{};
        local.sin_family = AF_INET;
        if( bp.port > 65535 ||
            ::inet_pton( AF_INET, bp.address.to_string().c_str(), &local.sin_addr ) != 1 )
        {
            return {};
        }

        local.sin_port = htons( uint16_t( bp.port ) );
        tcp_socket listener( ::socket( AF_INET, SOCK_STREAM, IPPROTO_TCP ) );
        if( !listener.valid() ) return {};

#if defined( MOTOR_TARGET_OS_LIN )
        // Permit a new listener when a previous connection is still in TIME_WAIT.
        int_t const enabled = 1;
        if( ::setsockopt(
                listener._handle, SOL_SOCKET, SO_REUSEADDR, &enabled, sizeof( enabled ) ) != 0 )
        {
            return {};
        }
#endif

        if( ::bind( listener._handle, reinterpret_cast< sockaddr const * >( &local ),
                sizeof( local ) ) != 0 ||
            ::listen( listener._handle, SOMAXCONN ) != 0 )
        {
            return {};
        }

        return listener;
    }

    std::pair< tcp_socket, net::ipv4::address_t > accept( void_t ) const noexcept
    {
        sockaddr_in remote{};
        length_t length = sizeof( remote );
        tcp_socket socket(
            ::accept( _handle, reinterpret_cast< sockaddr * >( &remote ), &length ) );

        uint32_t const ip = ntohl( remote.sin_addr.s_addr );
        return { std::move( socket ),
            net::ipv4::address_t( ip >> 24, ( ip >> 16 ) & 255, ( ip >> 8 ) & 255, ip & 255 ) };
    }

    static tcp_socket connect( net::ipv4::binding_point_host_in_t bp, std::stop_token const & stop,
        net::connect_result & result ) noexcept
    {
        result = net::connect_result::failed;

        addrinfo hints{};
        hints.ai_family = AF_UNSPEC;
        hints.ai_socktype = SOCK_STREAM;
        hints.ai_protocol = IPPROTO_TCP;

        addrinfo * addresses = nullptr;
        if( ::getaddrinfo( bp.host.c_str(), bp.service.c_str(), &hints, &addresses ) != 0 )
        {
            return {};
        }

        std::unique_ptr< addrinfo, decltype( &::freeaddrinfo ) > cleanup(
            addresses, &::freeaddrinfo );
        for( auto ptr = addresses; ptr && !stop.stop_requested(); ptr = ptr->ai_next )
        {
            tcp_socket socket( ::socket( ptr->ai_family, ptr->ai_socktype, ptr->ai_protocol ) );
            if( !socket.valid() ) continue;

            int_t error = 0;
            if( ::connect( socket._handle, ptr->ai_addr, length_t( ptr->ai_addrlen ) ) != 0 )
            {
                error = last_error();
                if( retry( error ) ) error = socket.connect_error( stop );
            }

            if( error == 0 )
            {
                result = net::connect_result::established;
                return socket;
            }

            if( error == refused ) result = net::connect_result::refused;
        }

        return {};
    }

    // Zero means no data available yet. EOF and permanent errors end the connection.
    int_t receive( byte_ptr_t const buffer, int_t const size ) const noexcept
    {
        auto const received = ::recv( _handle, reinterpret_cast< char_ptr_t >( buffer ), size, 0 );
        if( received > 0 ) return int_t( received );
        if( received < 0 && retry( last_error() ) ) return 0;

        return -1;
    }

    net::transmit_result send(
        byte_cptr_t const data, size_t const size, size_t & sent ) const noexcept
    {
        sent = 0;
        if( data == nullptr ) return net::transmit_result::failed;

        auto const length = int_t( (std::min)( size, size_t( INT_MAX ) ) );
        auto const count =
            ::send( _handle, reinterpret_cast< char_cptr_t >( data ), length, send_flags );
        if( count > 0 )
        {
            sent = size_t( count );
            return net::transmit_result::ok;
        }

        if( count == 0 ) return net::transmit_result::failed;

        auto const error = last_error();
        if( retry( error ) ) return net::transmit_result::ok;

#if defined( MOTOR_TARGET_OS_WIN )
        if( error == WSAECONNRESET ) return net::transmit_result::connection_reset;
#else
        if( error == ECONNRESET || error == EPIPE ) return net::transmit_result::connection_reset;
#endif
        return net::transmit_result::failed;
    }
};
} // namespace motor::platform::detail
