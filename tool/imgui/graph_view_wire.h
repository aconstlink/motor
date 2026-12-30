
// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../api.h"
#include "../typedefs.h"

#include "graph_viewer.h"

#include <motor/wire/node/node.h>
#include <motor/math/vector/vector2.hpp>

namespace motor::tool::imgui
{
class MOTOR_TOOL_API graph_view_wire
{
    motor_this_typedefs( graph_view_wire );

  public:

    enum class view_mode
    {
        execution,
        data,
        both
    };

  private:

    struct link
    {
        size_t from;
        size_t to;
    };

    struct endpoint
    {
        size_t node;
        size_t slot;
    };

    // One output can feed several inputs, including inputs outside the view.
    struct connection
    {
        endpoint source;
        motor::vector< endpoint > targets;
        size_t num_inputs = 0;
    };

    view_mode _mode = view_mode::both;
    motor::vector< connection > _connections;

    // Keep column membership for routing across intervening nodes.
    bool_t _measure_columns = false;
    motor::vector< motor::vector< size_t > > _columns;
    motor::vector< link > _links;

    void_t place_columns( graph_viewer_ref_t gv, bool_t const measure ) noexcept;
    void_t collect_slots( graph_viewer_ref_t gv,
        motor::wire::inode::tier_builder_t::build_result_in_t graph,
        motor::hash_map< motor::wire::inode_mtr_t, size_t > const & viewer_ids ) noexcept;
    void_t connect_slots( graph_viewer_ref_t gv, size_t const first ) noexcept;
    void_t draw_connections( graph_viewer_ref_t gv ) const noexcept;

  public:

    graph_view_wire( void_t ) noexcept;
    graph_view_wire( this_cref_t ) = delete;
    graph_view_wire( this_rref_t ) noexcept;
    ~graph_view_wire( void_t ) noexcept;

    void_t set_view_mode( view_mode const mode ) noexcept
    {
        _mode = mode;
    }

    // Place beside the caller's rebuild button, before opening the canvas.
    void_t draw_view_modes( void_t ) noexcept;

    void_t build( motor::tool::imgui::graph_viewer_ref_t gv, motor::wire::inode_mtr_t start,
        motor::math::vec2f_t const offset = motor::math::vec2f_t() ) noexcept;
    void_t visualize( motor::tool::imgui::graph_viewer_ref_t gv ) noexcept;

    void_t clear( motor::tool::imgui::graph_viewer_ref_t gv ) noexcept;
};
motor_typedef( graph_view_wire );
} // namespace motor::tool::imgui
