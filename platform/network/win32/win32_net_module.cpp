// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "win32_net_module.h"

#include "../tcp_workers.hpp"

using namespace motor::platform;
using namespace motor::platform::win32;

win32_net_module::win32_net_module( void_t ) noexcept
{
    WSADATA data{};
    if( WSAStartup( MAKEWORD( 2, 2 ), &data ) != 0 )
    {
        motor::log::global_t::error( "[win32_net_module] WSAStartup failed" );
        return;
    }

    _tcp = std::make_unique< detail::tcp_workers >();
}

win32_net_module::win32_net_module( this_rref_t ) noexcept = default;

win32_net_module::~win32_net_module( void_t ) noexcept
{
    if( _tcp )
    {
        // All sockets must be closed before the last Winsock reference is released.
        _tcp.reset();
        WSACleanup();
    }
}

motor::network::socket_id_t win32_net_module::create_tcp_server(
    motor::network::create_tcp_server_info_rref_t info ) noexcept
{
    if( !_tcp )
    {
        motor::release( info.handler );
        return motor::network::socket_id_t( -1 );
    }

    return _tcp->create_server( std::move( info ) );
}

motor::network::socket_id_t win32_net_module::create_tcp_client(
    motor::network::create_tcp_client_info_rref_t info ) noexcept
{
    if( !_tcp )
    {
        motor::release( info.handler );
        return motor::network::socket_id_t( -1 );
    }

    return _tcp->create_client( std::move( info ) );
}

void_t win32_net_module::update( void_t ) noexcept {}
