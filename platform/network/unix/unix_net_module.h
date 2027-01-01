// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../../api.h"
#include "../../typedefs.h"

#include <motor/network/imodule.h>

#include <memory>

namespace motor::platform::detail
{
class tcp_workers;
}

namespace motor::platform::unx
{
class MOTOR_PLATFORM_API unix_net_module : public motor::network::imodule
{
    motor_this_typedefs( unix_net_module );

    std::unique_ptr< detail::tcp_workers > _tcp;

  public:

    unix_net_module( void_t ) noexcept;
    unix_net_module( this_cref_t ) = delete;
    unix_net_module( this_rref_t ) noexcept;
    ~unix_net_module( void_t ) noexcept override;

    motor::network::socket_id_t create_tcp_client(
        motor::network::create_tcp_client_info_rref_t ) noexcept override;

    motor::network::socket_id_t create_tcp_server(
        motor::network::create_tcp_server_info_rref_t ) noexcept override;

    void_t update( void_t ) noexcept override;
};
motor_typedef( unix_net_module );
} // namespace motor::platform::unx
