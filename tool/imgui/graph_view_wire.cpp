// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "graph_view_wire.h"

#include <motor/log/global.h>
#include <algorithm>

using namespace motor::tool::imgui;

namespace
{
constexpr float_t row_gap = 30.0f;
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
    float_t height = node_height;
    size_t viewer_id = 0;
};

using layout_nodes = motor::vector< layout_node >;

// Rows are node centers. Subtract the minimum cumulative distance between
// centers, pool decreasing runs, then restore the actual box heights.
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
    float_t offset = 0.0f;
    for( size_t const id : column )
    {
        auto const & node = nodes[ id ];
        block next{ node.row - offset - node.height * 0.5f, 1 };
        offset += node.height + row_gap;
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
    offset = 0.0f;
    for( auto const & b : blocks )
    {
        for( size_t j = 0; j < b.count; ++j, ++i )
        {
            auto & node = nodes[ column[ i ] ];
            node.row = b.center + offset + node.height * 0.5f;
            offset += node.height + row_gap;
        }
    }
}

//********************************************************************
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

//********************************************************************
// Named sheets are hash maps. Keep their display order independent of the
// bucket order, while preserving the insertion order of indexed sheets.
template < typename T, typename F >
void_t visit( motor::wire::sheet< T, true > & sheet, F const & f )
{
    motor::vector< std::pair< motor::string_t, T * > > entries;
    sheet.for_each_slot(
        [ & ]( motor::string_in_t name, T * const slot ) { entries.emplace_back( name, slot ); } );
    std::sort( entries.begin(), entries.end(),
        []( auto const & a, auto const & b ) { return a.first < b.first; } );
    for( auto const & entry : entries ) f( entry.first, entry.second );
}

//********************************************************************
template < typename T, typename F >
void_t visit( motor::wire::sheet< T, false > & sheet, F const & f )
{
    for( size_t i = 0; i < sheet.size(); ++i )
    {
        f( "[" + motor::to_string( i ) + "]", sheet.borrow( i ) );
    }
}
} // namespace

graph_view_wire::graph_view_wire( void_t ) noexcept = default;
graph_view_wire::graph_view_wire( this_rref_t rhv ) noexcept = default;
graph_view_wire::~graph_view_wire( void_t ) noexcept = default;

//********************************************************************
void_t graph_view_wire::draw_view_modes( void_t ) noexcept
{
    ImGui::PushID( this );
    if( ImGui::RadioButton( "Execution", _mode == view_mode::execution ) )
        _mode = view_mode::execution;
    ImGui::SameLine();
    if( ImGui::RadioButton( "Data", _mode == view_mode::data ) ) _mode = view_mode::data;
    ImGui::SameLine();
    if( ImGui::RadioButton( "Both", _mode == view_mode::both ) ) _mode = view_mode::both;
    ImGui::PopID();
}

//********************************************************************
void_t graph_view_wire::collect_slots( graph_viewer_ref_t gv,
    motor::wire::inode::tier_builder_t::build_result_in_t graph,
    motor::hash_map< motor::wire::inode_mtr_t, size_t > const & viewer_ids ) noexcept
{
    using namespace motor::wire;
    constexpr size_t invalid = graph_viewer::invalid;
    motor::hash_map< ioutput_slot_cptr_t, size_t > ids;

    // Both ends refer to the same output. Join by identity even when a data
    // edge skips tiers, points backwards or comes from outside this graph.
    auto const identify = [ & ]( ioutput_slot_cptr_t const output )
    {
        auto const [ it, added ] = ids.emplace( output, _connections.size() );
        if( added ) _connections.push_back( { { invalid, invalid }, {}, output->num_inputs() } );
        return it->second;
    };

    for( auto const & tier : graph.tiers )
    {
        for( auto * n : tier.nodes )
        {
            size_t const id = viewer_ids.at( n );
            auto & entry = gv._nodes[ id ];
            auto const collect = [ & ]( auto & node )
            {
                visit( node.outputs(),
                    [ & ]( motor::string_in_t name, ioutput_slot_cptr_t const out )
                {
                    if( !out ) return;
                    size_t const index = identify( out );
                    _connections[ index ].source = { id, entry.outputs.size() };
                    entry.outputs.push_back( { name, index } );
                } );
                visit( node.inputs(), [ & ]( motor::string_in_t name, iinput_slot_cptr_t const in )
                {
                    if( !in ) return;
                    auto const * output = in->borrow_output();
                    size_t const index = output ? identify( output ) : invalid;
                    entry.inputs.push_back( { name, index } );
                } );
            };
            if( auto * named = dynamic_cast< named_slots_node_t * >( n ) )
            {
                entry.named_inputs = true;
                collect( *named );
            }
            else if( auto * plain = dynamic_cast< node< unnamed_slot_sheet_policy > * >( n ) )
                collect( *plain );
        }
    }
}

//********************************************************************
void_t graph_view_wire::connect_slots( graph_viewer_ref_t gv, size_t const first ) noexcept
{
    constexpr size_t invalid = graph_viewer::invalid;
    for( auto const & column : _columns )
    {
        for( size_t const id : column )
        {
            auto & node = gv._nodes[ id ];
            auto & inputs = node.inputs;
            // Align fully wired, named inputs with the branches feeding
            // them. Indexed inputs must retain their original order.
            auto const internal = [ & ]( auto const & s )
            {
                return s.connection_id != invalid &&
                       _connections[ s.connection_id ].source.node != invalid;
            };
            if( node.named_inputs && inputs.size() > 1 &&
                std::all_of( inputs.begin(), inputs.end(), internal ) )
            {
                auto const y = [ & ]( auto const & slot )
                {
                    auto const src = _connections[ slot.connection_id ].source;
                    return gv._nodes[ src.node ].slot_position( src.slot, true ).y();
                };
                std::stable_sort( inputs.begin(), inputs.end(),
                    [ & ]( auto const & a, auto const & b ) { return y( a ) > y( b ); } );
            }
            for( size_t i = 0; i < inputs.size(); ++i )
            {
                size_t const index = inputs[ i ].connection_id;
                if( index != invalid ) _connections[ index ].targets.push_back( { id, i } );
            }
        }
    }

    // Only viewer IDs and copied labels survive the snapshot. Give shared
    // external sources one number across all their visible inputs.
    size_t external = 0;
    for( size_t i = first; i < _connections.size(); ++i )
    {
        auto & c = _connections[ i ];
        if( c.source.node == invalid )
        {
            auto const suffix = "  ext " + motor::to_string( ++external );
            for( auto const & target : c.targets )
            {
                auto & slot = gv._nodes[ target.node ].inputs[ target.slot ];
                slot.external = true;
                slot.label += suffix;
            }
            continue;
        }
        auto & slot = gv._nodes[ c.source.node ].outputs[ c.source.slot ];
        if( c.num_inputs > c.targets.size() )
        {
            slot.external = true;
            slot.label += "  ext";
        }
        else if( c.targets.empty() )
            slot.connection_id = invalid;
    }
}

//********************************************************************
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

    // Translate the temporary traversal indices to viewer IDs. Slot counts
    // must be known before separating rows, even without an ImGui context.
    for( auto const & tier : result.tiers )
    {
        for( auto * n : tier.nodes )
        {
            auto & id = ids.at( n );
            auto & entry = nodes[ id ];
            entry.viewer_id = gv.add_node( { .title = n->name(),
                .pos = offset,
                .size = { min_width, node_height },
                .header_color = get_color( entry.column ) } );
            id = entry.viewer_id;
        }
    }
    size_t const first = _connections.size();
    this_t::collect_slots( gv, result, ids );
    _columns.clear();
    for( size_t i = 0; i < nodes.size(); ++i )
    {
        auto & n = nodes[ i ];
        if( n.column >= _columns.size() ) _columns.resize( n.column + 1 );
        auto & column = _columns[ n.column ];
        auto & box = gv._nodes[ n.viewer_id ];
        box.column = n.column;
        box.body_color = ImColor( 38, 45, 54 );
        box.border_color = ImColor( 102, 117, 132 );
        size_t const rows = std::max( box.inputs.size(), box.outputs.size() );
        if( rows != 0 )
        {
            n.height =
                graph_viewer::header_height + 8.0f + float_t( rows ) * graph_viewer::slot_pitch;
        }
        n.row = float_t( column.size() ) * ( node_height + row_gap );
        column.emplace_back( i );
    }
    arrange_rows( nodes, _columns );

    float_t const origin = offset.y() - nodes.front().row + nodes.front().height * 0.5f;
    for( auto const & n : nodes )
    {
        auto & box = gv._nodes[ n.viewer_id ];
        box.bottom_left.y( origin + n.row - n.height * 0.5f );
        box.top_right.y( box.bottom_left.y() + n.height );
        for( size_t const to : n.outputs )
            _links.emplace_back( link{ n.viewer_id, nodes[ to ].viewer_id } );
    }
    for( auto & column : _columns )
    {
        for( auto & id : column ) id = nodes[ id ].viewer_id;
    }
    this_t::connect_slots( gv, first );
    this_t::place_columns( gv, false );
    _measure_columns = true;
}

//********************************************************************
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
            auto const slots = n.measure_slots( measure ? gv._can : nullptr );
            n.top_right.x( x + std::max( { min_width, width, slots } ) );
            widest = std::max( widest, n.size().x() );
        }
        x += widest + column_gap;
    }
}

//********************************************************************
void_t graph_view_wire::visualize( graph_viewer_ref_t gv ) noexcept
{
    // Resolve the actual font metrics before drawing links. Subsequent
    // frames use the user-edited positions, even after panning or zooming.
    if( _measure_columns )
    {
        this_t::place_columns( gv, true );
        _measure_columns = false;
    }
    // The canvas is the last ImGui item. Keep the graph below its toolbar
    // even while panning and zooming.
    ImGui::PushClipRect( ImGui::GetItemRectMin(), ImGui::GetItemRectMax(), true );
    gv._show_data = _mode != view_mode::execution;
    gv.find_slot();
    if( _mode != view_mode::data )
    {
        auto const color =
            ImColor( 206, 211, 217, gv._highlight == graph_viewer::invalid ? 235 : 60 );
        for( auto const & l : _links )
        {
            gv.draw_link( { .node_id_from = l.from, .node_id_to = l.to, .color = color } );
        }
    }
    if( gv._show_data ) this_t::draw_connections( gv );
    gv.draw_all_nodes();
    ImGui::PopClipRect();
}

//********************************************************************
void_t graph_view_wire::draw_connections( graph_viewer_ref_t gv ) const noexcept
{
    auto const draw = [ & ]( connection const & c, ImColor const color, float_t const thickness )
    {
        if( c.source.node >= gv._nodes.size() || c.targets.empty() ) return;
        auto const & source = gv._nodes[ c.source.node ];
        if( !source.used ) return;
        auto const a = source.slot_position( c.source.slot, true );
        for( auto const & target : c.targets )
        {
            if( target.node >= gv._nodes.size() ) continue;
            auto const & dest = gv._nodes[ target.node ];
            if( !dest.used ) continue;
            auto const b = dest.slot_position( target.slot, false );
            // Cross intervening columns in the closest free gap. Re-evaluate
            // from current bounds so dragging does not leave stale bends.
            auto cursor = a;
            for( size_t i = source.column + 1; i < dest.column && i < _columns.size(); ++i )
            {
                float_t left = b.x();
                float_t right = a.x();
                float_t const t =
                    float_t( i - source.column ) / float_t( dest.column - source.column );
                float_t y = a.y() + ( b.y() - a.y() ) * t;
                constexpr float_t gap = 10.0f;
                for( size_t const id : _columns[ i ] )
                {
                    if( id >= gv._nodes.size() || !gv._nodes[ id ].used ) continue;
                    auto const & box = gv._nodes[ id ];
                    left = std::min( left, box.bottom_left.x() - gap );
                    right = std::max( right, box.top_right.x() + gap );
                    auto const low = box.bottom_left.y() - gap;
                    auto const high = box.top_right.y() + gap;
                    if( low < y && y < high ) y = y - low < high - y ? low : high;
                }
                if( left <= cursor.x() || right >= b.x() || left >= right ) continue;
                motor::math::vec2f_t const enter( left, y );
                motor::math::vec2f_t const exit( right, y );
                gv.draw_curve( cursor, enter, color, thickness );
                gv.draw_curve( enter, exit, color, thickness );
                cursor = exit;
            }
            gv.draw_curve( cursor, b, color, thickness );
        }
    };
    bool_t const highlight = gv._highlight < _connections.size();
    auto const color = ImColor( 92, 207, 220, highlight ? 50 : 210 );
    for( size_t i = 0; i < _connections.size(); ++i )
    {
        if( i != gv._highlight ) draw( _connections[ i ], color, 2.0f );
    }
    if( highlight ) draw( _connections[ gv._highlight ], ImColor( 255, 221, 100 ), 3.5f );
}

//********************************************************************
void_t graph_view_wire::clear( graph_viewer_ref_t gv ) noexcept
{
    _measure_columns = false;
    _columns.clear();
    _links.clear();
    _connections.clear();
    gv.clear();
}
