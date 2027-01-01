// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "tcp_socket.hpp"

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <thread>

namespace motor::platform::detail
{
// A handler's buffer can change on its next callback. Keep only the unsent tail.
struct tcp_connection
{
    tcp_socket socket;
    motor::vector< byte_t > pending;
    size_t offset = 0;

    template < typename Send >
    std::optional< net::transmit_result > transmit( Send const & on_send ) noexcept
    {
        byte_cptr_t data = nullptr;
        size_t size = 0;

        if( pending.empty() )
        {
            auto const result = on_send( data, size );
            if( result != net::transmit_result::ok ) return result;
            if( size == 0 ) return {};
        }
        else
        {
            data = pending.data() + offset;
            size = pending.size() - offset;
        }

        size_t sent = 0;
        auto const result = socket.send( data, size, sent );
        if( result != net::transmit_result::ok ) return result;

        if( sent == size )
        {
            pending.clear();
            offset = 0;
            return result;
        }

        if( pending.empty() )
        {
            pending.assign( data + sent, data + size );
        }
        else
        {
            offset += sent;
        }

        return {};
    }
};

class tcp_workers
{
    struct worker
    {
        std::atomic< bool_t > done{ false };
        std::jthread thread;
    };

    std::mutex _mutex;
    motor::vector< std::unique_ptr< worker > > _workers;

    template < typename Function >
    net::socket_id_t start( Function && run ) noexcept
    {
        std::lock_guard< std::mutex > lock( _mutex );

        size_t id = 0;
        while( id < _workers.size() && !_workers[ id ]->done.load() ) ++id;

        if( id == _workers.size() )
        {
            _workers.emplace_back( std::make_unique< worker >() );
        }

        auto & slot = *_workers[ id ];
        if( slot.thread.joinable() ) slot.thread.join();

        slot.done.store( false );
        slot.thread = std::jthread(
            [ &slot, run = std::move( run ) ]( std::stop_token const & stop ) mutable noexcept
        {
            run( stop );
            slot.done.store( true );
        } );

        return id;
    }

    using clients_t = motor::vector< tcp_connection >;

    static void_t accept_client( tcp_socket const & listener, clients_t & clients,
        net::iserver_handler_ref_t handler ) noexcept
    {
        auto [ socket, address ] = listener.accept();
        if( !socket.valid() ) return;

        // A disconnected peer leaves a gap. Other client IDs stay valid.
        net::client_id_t id = 0;
        while( id < clients.size() && clients[ id ].socket.valid() ) ++id;

        if( handler.on_accept( id, address ) != net::accept_result::ok ) return;
        if( id == clients.size() ) clients.emplace_back();

        clients[ id ].socket = std::move( socket );
    }

    static void_t close_client( tcp_connection & client, net::client_id_t const id,
        net::iserver_handler_ref_t handler ) noexcept
    {
        client = tcp_connection{};
        handler.on_close( id );
    }

    static net::server_decision update_client( tcp_connection & client, net::client_id_t const id,
        net::iserver_handler_ref_t handler ) noexcept
    {
        auto const result = client.transmit( [ & ]( byte_cptr_t & data, size_t & size )
        { return handler.on_send( id, data, size ); } );

        if( result && *result != net::transmit_result::ok )
        {
            return net::server_decision::shutdown_client;
        }

        byte_t buffer[ net::send_buffer_sib ];
        auto const count = client.socket.receive( buffer, sizeof( buffer ) );
        if( count < 0 ) return net::server_decision::shutdown_client;

        if( count > 0 &&
            handler.on_receive( id, buffer, size_t( count ) ) == net::receive_result::close )
        {
            return net::server_decision::shutdown_client;
        }

        return handler.on_update( id );
    }

    static void_t run_server( std::stop_token const & stop, tcp_socket listener,
        net::iserver_handler_ref_t handler ) noexcept
    {
        clients_t clients;

        while( !stop.stop_requested() )
        {
            accept_client( listener, clients, handler );

            for( size_t id = 0; id < clients.size(); ++id )
            {
                auto & client = clients[ id ];
                if( !client.socket.valid() ) continue;

                auto const decision = update_client( client, id, handler );
                if( decision == net::server_decision::shutdown ) listener.close();
                if( !listener.valid() ) break;

                if( decision == net::server_decision::shutdown_client )
                {
                    close_client( client, id, handler );
                }
            }

            if( !listener.valid() ) break;
            std::this_thread::sleep_for( std::chrono::milliseconds( 2 ) );
        }

        listener.close();
        for( size_t id = 0; id < clients.size(); ++id )
        {
            if( clients[ id ].socket.valid() ) close_client( clients[ id ], id, handler );
        }
    }

    static bool_t exchange( tcp_connection & client, net::iclient_handler_ref_t handler ) noexcept
    {
        auto const result = client.transmit( [ & ]( byte_cptr_t & data, size_t & size )
        {
            handler.on_send( data, size );
            return net::transmit_result::ok;
        } );

        if( result )
        {
            handler.on_sent( *result );
            if( *result != net::transmit_result::ok ) return false;
        }

        byte_t buffer[ net::send_buffer_sib ];
        bool_t received = false;
        int_t count = 0;

        // Bound each batch so a busy peer cannot starve the shutdown check.
        for( size_t i = 0; i < 16; ++i )
        {
            count = client.socket.receive( buffer, sizeof( buffer ) );
            if( count <= 0 ) break;

            handler.on_receive( buffer, size_t( count ) );
            received = true;
        }

        if( received ) handler.on_received();
        return count >= 0;
    }

    static void_t run_client( std::stop_token const & stop, net::ipv4::binding_point_host_in_t bp,
        net::iclient_handler_ref_t handler ) noexcept
    {
        size_t attempts = 0;
        tcp_connection client;

        while( !stop.stop_requested() )
        {
            if( !client.socket.valid() )
            {
                net::connect_result result;
                client.socket = tcp_socket::connect( bp, stop, result );
                if( stop.stop_requested() ) return;

                if( handler.on_connect( result, ++attempts ) == net::user_decision::shutdown )
                    break;
                if( client.socket.valid() ) attempts = 0;
            }

            if( handler.on_update() == net::user_decision::shutdown ) break;

            if( client.socket.valid() && !exchange( client, handler ) )
            {
                client = tcp_connection{};
                if( handler.on_connect( net::connect_result::closed, 0 ) ==
                    net::user_decision::shutdown )
                    break;

                // Give the handler a chance to finish before attempting a reconnect.
                if( handler.on_update() == net::user_decision::shutdown ) break;
            }

            if( handler.on_sync() == net::user_decision::shutdown ) break;

            auto const delay = client.socket.valid() ? 2 : 50;
            std::this_thread::sleep_for( std::chrono::milliseconds( delay ) );
        }

        if( client.socket.valid() )
        {
            client.socket.close();
            handler.on_connect( net::connect_result::closed, 0 );
        }
    }

  public:

    ~tcp_workers( void_t ) noexcept
    {
        for( auto & slot : _workers ) slot->thread.request_stop();
        for( auto & slot : _workers )
        {
            if( slot->thread.joinable() ) slot->thread.join();
        }
    }

    net::socket_id_t create_server( net::create_tcp_server_info_rref_t info ) noexcept
    {
        motor::mtr_release_guard< net::iserver_handler_t > handler( std::move( info.handler ) );
        if( !handler.is_valid() ) return net::socket_id_t( -1 );

        auto listener = tcp_socket::listen( info.bp );
        if( !listener.valid() )
        {
            motor::log::global_t::error( "[tcp] Cannot listen on " + info.bp.to_string() );
            return net::socket_id_t( -1 );
        }

        return start( [ listener = std::move( listener ),
                          owner = net::iserver_handler_mtr_safe_t( handler.move() ) ](
                          std::stop_token const & stop ) mutable noexcept
        {
            motor::mtr_release_guard< net::iserver_handler_t > scope( std::move( owner ) );
            run_server( stop, std::move( listener ), *scope );
        } );
    }

    net::socket_id_t create_client( net::create_tcp_client_info_rref_t info ) noexcept
    {
        if( info.handler == nullptr ) return net::socket_id_t( -1 );

        return start( [ bp = std::move( info.bp ), owner = std::move( info.handler ) ](
                          std::stop_token const & stop ) mutable noexcept
        {
            motor::mtr_release_guard< net::iclient_handler_t > scope( std::move( owner ) );
            run_client( stop, bp, *scope );
        } );
    }
};
} // namespace motor::platform::detail
