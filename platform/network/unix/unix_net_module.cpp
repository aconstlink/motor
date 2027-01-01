// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "unix_net_module.h"

#include "../tcp_workers.hpp"

using namespace motor::platform;
using namespace motor::platform::unx;

unix_net_module::unix_net_module( void_t ) noexcept
    : _tcp( std::make_unique< detail::tcp_workers >() )
{
}

unix_net_module::unix_net_module( this_rref_t ) noexcept = default;

unix_net_module::~unix_net_module( void_t ) noexcept = default;

motor::network::socket_id_t unix_net_module::create_tcp_server(
    motor::network::create_tcp_server_info_rref_t info ) noexcept
{
    return _tcp->create_server( std::move( info ) );
}

motor::network::socket_id_t unix_net_module::create_tcp_client(
    motor::network::create_tcp_client_info_rref_t info ) noexcept
{
    return _tcp->create_client( std::move( info ) );
}

void_t unix_net_module::update( void_t ) noexcept {}
