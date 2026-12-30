// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "graph_view_wire.h"

#include <motor/log/global.h>
#include <algorithm>

using namespace motor::tool::imgui;

namespace
{
constexpr float_t row_spacing = 80.0f;
constexpr float_t column_gap = 80.0f;
constexpr float_t min_width = 100.0f;
constexpr float_t node_height = 50.0f;

static const ImColor node_colors[] = {
    ImColor( 76, 145, 133 ),  // Jade
    ImColor( 94, 139, 196 ),  // Kornblumenblau
    ImColor( 218, 164, 104 ), // Aprikose
    ImColor( 169, 132, 194 ), // Lavendel
    ImColor( 204, 115, 125 )  // Koralle
};
static const size_t num_colors = sizeof( node_colors ) / sizeof( ImColor );

static ImColor get_color( size_t const idx ) noexcept
{
    return node_colors[ idx % num_colors ];
}

using indices = motor::vector< size_t >;

struct layout_node
{
    indices inputs;
    indices outputs;
    size_t column = 0;
    float_t row = 0.0f;
    size_t viewer_id = 0;
};

using layout_nodes = motor::vector< layout_node >;

// Fit each column to its preferred rows with one row of clearance. Subtracting
// the row index turns overlaps into decreasing runs. Pool adjacent runs until
// their centers are ordered, then restore the spacing.
void_t separate( layout_nodes & nodes, indices const & column )
{
    if( column.size() < 2 ) return;

    struct block
    {
        float_t center;
        size_t count;
    };
    motor::vector< block > blocks;
    blocks.reserve( column.size() );
    for( size_t i = 0; i < column.size(); ++i )
    {
        block next{ nodes[ column[ i ] ].row - float_t( i ), 1 };
        while( !blocks.empty() && blocks.back().center > next.center )
        {
            auto const prev = blocks.back();
            blocks.pop_back();
            next.center =
                ( prev.center * float_t( prev.count ) + next.center * float_t( next.count ) ) /
                float_t( prev.count + next.count );
            next.count += prev.count;
        }
        blocks.emplace_back( next );
    }

    size_t i = 0;
    for( auto const & b : blocks )
    {
        for( size_t j = 0; j < b.count; ++j, ++i )
            nodes[ column[ i ] ].row = b.center + float_t( i );
    }
}

void_t arrange_rows( layout_nodes & nodes, motor::vector< indices > & columns )
{
    auto const align = [ & ]( indices & column, bool_t const backward, bool_t const order )
    {
        for( size_t const id : column )
        {
            auto & n = nodes[ id ];
            auto const & adjacent = backward ? n.outputs : n.inputs;
            if( adjacent.empty() ) continue;

            // Prefer a branch's own row to a shared hub. A short branch
            // between a split and a join has no other anchor, so let it
            // follow both hubs and make room for its siblings below.
            auto const & first = nodes[ adjacent.front() ];
            if( !order && adjacent.size() == 1 &&
                ( backward ? first.inputs : first.outputs ).size() > 1 )
            {
                auto const & opposite = backward ? n.inputs : n.outputs;
                if( opposite.size() != 1 ) continue;
                auto const & other = nodes[ opposite.front() ];
                if( ( backward ? other.outputs : other.inputs ).size() == 1 ) continue;
            }

            float_t low = first.row;
            float_t high = first.row;
            for( size_t const other : adjacent )
            {
                low = std::min( low, nodes[ other ].row );
                high = std::max( high, nodes[ other ].row );
            }
            n.row = ( low + high ) * 0.5f;
        }

        if( order )
        {
            std::stable_sort( column.begin(), column.end(), [ & ]( size_t const a, size_t const b )
            { return nodes[ a ].row < nodes[ b ].row; } );
        }
        separate( nodes, column );
    };

    // Group siblings once. Relax in both directions so a deep split also
    // moves its ancestors and a merge stays centered on the incoming paths.
    for( auto i = columns.rbegin(); i != columns.rend(); ++i ) align( *i, true, true );
    for( size_t pass = 0; pass < 4; ++pass )
    {
        for( auto & column : columns ) align( column, false, false );
        for( auto i = columns.rbegin(); i != columns.rend(); ++i ) align( *i, true, false );
    }
}
} // namespace

graph_view_wire::graph_view_wire( void_t ) noexcept = default;
graph_view_wire::graph_view_wire( this_rref_t rhv ) noexcept = default;
graph_view_wire::~graph_view_wire( void_t ) noexcept = default;

void_t graph_view_wire::build( graph_viewer_ref_t gv, motor::wire::inode_mtr_t start_node,
    motor::math::vec2f_t const offset ) noexcept
{
    using builder = motor::wire::inode::tier_builder_t;
    builder::build_result_t result;
    builder::build( start_node, result );
    if( result.has_cylce ) motor::log::global_t::status( "graph has a cycle." );
    assert( !result.has_cylce );

    layout_nodes nodes( result.num_nodes );
    motor::hash_map< motor::wire::inode_mtr_t, size_t > ids;
    for( auto const & tier : result.tiers )
    {
        for( auto * n : tier.nodes ) ids.emplace( n, ids.size() );
    }

    // Tier traversal is topological, but two connected nodes can be accepted
    // in the same tier. Always leave a full visual column for each edge.
    builder::output_slot_walk( result,
        [ & ]( motor::wire::inode_mtr_t from, motor::wire::inode::nodes_in_t outputs )
    {
        size_t const i = ids.at( from );
        for( auto * to : outputs )
        {
            auto const found = ids.find( to );
            if( found == ids.end() ) continue;
            size_t const j = found->second;
            nodes[ i ].outputs.emplace_back( j );
            nodes[ j ].inputs.emplace_back( i );
            nodes[ j ].column = std::max( nodes[ j ].column, nodes[ i ].column + 1 );
        }
    } );

    _columns.clear();
    for( size_t i = 0; i < nodes.size(); ++i )
    {
        auto & n = nodes[ i ];
        if( n.column >= _columns.size() ) _columns.resize( n.column + 1 );
        auto & column = _columns[ n.column ];
        n.row = float_t( column.size() );
        column.emplace_back( i );
    }
    arrange_rows( nodes, _columns );

    // Keep the requested origin at the start node. Duplicate names are common
    // after import, so the layout and links use node identity throughout.
    for( auto const & tier : result.tiers )
    {
        for( auto * n : tier.nodes )
        {
            auto & entry = nodes[ ids.at( n ) ];
            float_t const y = ( entry.row - nodes.front().row ) * row_spacing;
            entry.viewer_id = gv.add_node( { .title = n->name(),
                .pos = offset + motor::math::vec2f_t( 0.0f, y ),
                .size = { min_width, node_height },
                .header_color = get_color( entry.column ) } );
        }
    }

    for( auto const & n : nodes )
    {
        for( size_t const to : n.outputs )
            _links.emplace_back( link{ n.viewer_id, nodes[ to ].viewer_id } );
    }
    for( auto & column : _columns )
    {
        for( auto & id : column ) id = nodes[ id ].viewer_id;
    }
    this_t::place_columns( gv, false );
}

void_t graph_view_wire::place_columns( graph_viewer_ref_t gv, bool_t const measure ) noexcept
{
    if( _columns.empty() || _columns.front().front() >= gv._nodes.size() ) return;
    float_t x = gv._nodes[ _columns.front().front() ].bottom_left.x();
    for( auto const & column : _columns )
    {
        float_t widest = 0.0f;
        for( size_t const id : column )
        {
            if( id >= gv._nodes.size() || !gv._nodes[ id ].used ) continue;
            auto & n = gv._nodes[ id ];
            // build() can run before ImGui has a context. Supply provisional
            // bounds for callers that fit the canvas before the first draw.
            float_t const width =
                measure ? n.measure_title( *gv._can )
                        : float_t( n.title.size() ) * 10.0f + 2.0f * graph_viewer::title_padding;
            n.bottom_left.x( x );
            n.top_right.x( x + std::max( min_width, width ) );
            widest = std::max( widest, n.size().x() );
        }
        x += widest + column_gap;
    }
}

void_t graph_view_wire::visualize( graph_viewer_ref_t gv ) noexcept
{
    // Resolve the actual font metrics before drawing links. Subsequent
    // frames use the user-edited positions, even after panning or zooming.
    if( !_columns.empty() )
    {
        this_t::place_columns( gv, true );
        _columns.clear();
    }
    for( auto const & l : _links )
    {
        gv.draw_link( { .node_id_from = l.from, .node_id_to = l.to } );
    }
    gv.draw_all_nodes();
}

void_t graph_view_wire::clear( graph_viewer_ref_t gv ) noexcept
{
    _columns.clear();
    _links.clear();
    gv.clear();
}
