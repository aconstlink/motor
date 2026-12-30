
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

  private:

    struct link
    {
        size_t from;
        size_t to;
    };

    // Viewer IDs awaiting the first frame with an active canvas font.
    motor::vector< motor::vector< size_t > > _columns;
    motor::vector< link > _links;

    void_t place_columns( graph_viewer_ref_t gv, bool_t const measure ) noexcept;

  public:

    graph_view_wire( void_t ) noexcept;
    graph_view_wire( this_cref_t ) = delete;
    graph_view_wire( this_rref_t ) noexcept;
    ~graph_view_wire( void_t ) noexcept;

    void_t build( motor::tool::imgui::graph_viewer_ref_t gv, motor::wire::inode_mtr_t start,
        motor::math::vec2f_t const offset = motor::math::vec2f_t() ) noexcept;
    void_t visualize( motor::tool::imgui::graph_viewer_ref_t gv ) noexcept;

    void_t clear( motor::tool::imgui::graph_viewer_ref_t gv ) noexcept;
};
motor_typedef( graph_view_wire );
} // namespace motor::tool::imgui
