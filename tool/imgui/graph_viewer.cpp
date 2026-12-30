// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "graph_viewer.h"

#include <utility>
#include <limits>

using namespace motor::tool::imgui;

namespace
{
ImColor const connected_color( 92, 207, 220 );
ImColor const external_color( 239, 177, 91 );
ImColor const highlight_color( 255, 221, 100 );
} // namespace

float_t graph_viewer::node_entry::measure_slots( canvas2d_t * const canvas ) noexcept
{
    auto const measure = [ canvas ]( slots & list )
    {
        float_t width = 0.0f;
        for( auto & s : list )
        {
            s.width = canvas ? canvas->measure_text_size( s.label.c_str(), slot_font ).x()
                             : float_t( s.label.size() ) * 8.0f;
            width = std::max( width, s.width );
        }
        return width;
    };
    return measure( inputs ) + measure( outputs ) + 4.0f * slot_padding;
}

motor::math::vec2f_t graph_viewer::node_entry::slot_position(
    size_t const index, bool_t const output ) const noexcept
{
    float_t const y =
        top_right.y() - header_height - 4.0f - ( float_t( index ) + 0.5f ) * slot_pitch;
    return { output ? top_right.x() : bottom_left.x(), y };
}

motor::math::vec2f_t graph_viewer::node_entry::visible_bottom(
    bool_t const show_data ) const noexcept
{
    if( show_data || ( inputs.empty() && outputs.empty() ) ) return bottom_left;
    return { bottom_left.x(), top_right.y() - header_height - 10.0f };
}

//********************************************************************
bool_t graph_viewer::begin( canvas2d_t * can ) noexcept
{
    _can = can;
    _is_in = true;

    auto const mouse_world = can->screen_to_world( ImGui::GetMousePos() );

    if( !ImGui::IsMouseDown( ImGuiMouseButton_Left ) && _dragging_idx != size_t( -1 ) )
    {
        _nodes[ _dragging_idx ].is_dragged = false;
        _nodes[ _dragging_idx ].is_hovered = false;
        _dragging_idx = size_t( -1 );
    }

    // check if still hovered
    if( _hovered_idx != size_t( -1 ) )
    {
        _hovered_idx = _nodes[ _hovered_idx ].is_hovered ? _hovered_idx : size_t( -1 );
    }

    // determine hovering and dragging
    if( _dragging_idx == size_t( -1 ) )
    {
        for( size_t i = 0; i < _nodes.size(); ++i )
        {
            auto & n = _nodes[ i ];
            if( !n.used ) continue;

            // keep hovered if n.is_dragged
            n.is_hovered =
                n.is_dragged ||
                ( mouse_world.greater_equal_than( n.visible_bottom( _show_data ) ).all() &&
                    mouse_world.less_equal_than( n.top_right ).all() );

            // only start dragging if the mouse actually clicked inside region.
            // without the click condition, the drag would start if the user clicks
            // anywhere in the canvas and drags the mouse over a node while holding the
            // left mouse button.
            if( ImGui::IsMouseClicked( ImGuiMouseButton_Left ) && n.is_hovered )
                n.is_dragged = ImGui::IsItemHovered() &&
                               ImGui::IsMouseDown( ImGuiMouseButton_Left ) && n.is_hovered;

            // if one is dragged, just break out.
            if( n.is_dragged )
            {
                _mouse_pos = mouse_world;
                _dragging_idx = i;
                break;
            }

            if( n.is_hovered )
            {
                _hovered_idx = i;
                break;
            }
        }
    }

    if( _dragging_idx != size_t( -1 ) )
    {
        auto & n = _nodes[ _dragging_idx ];
        n.bottom_left += mouse_world - _mouse_pos;
        n.top_right += mouse_world - _mouse_pos;
    }

    _mouse_pos = mouse_world;
    return true;
}

//********************************************************************
void_t graph_viewer::end( void_t ) noexcept
{
    assert( _is_in );
    _is_in = false;
}

//********************************************************************
size_t graph_viewer::add_node( node_info const & info ) noexcept
{
    size_t idx = size_t( -1 );
    while( ++idx < _nodes.size() && _nodes[ idx ].used );

    if( idx == _nodes.size() )
    {
        _nodes.emplace_back( this_t::node_entry{} );
    }

    auto & n = _nodes[ idx ];

    n = node_entry{};
    n.used = true;
    n.bottom_left = info.pos;
    n.top_right = info.pos + info.size;
    n.body_color = info.body_color;
    n.border_color = info.border_color;
    n.text_color = info.text_color;
    n.header_color = info.header_color;
    n.title = info.title;

    return idx;
}

//********************************************************************
bool_t graph_viewer::remove_node( size_t const idx ) noexcept
{
    if( idx >= _nodes.size() ) return false;

    _nodes[ idx ].used = false;
    if( _dragging_idx == idx )
    {
        _dragging_idx = size_t( -1 );
    }

    if( _hovered_idx == idx )
    {
        _hovered_idx = size_t( -1 );
    }
    return true;
}

//********************************************************************
graph_viewer::min_max_t graph_viewer::calculate_extend( void_t ) const noexcept
{
    motor::math::vec2f_t min( std::numeric_limits< float_t >::max() );
    motor::math::vec2f_t max( -std::numeric_limits< float_t >::max() );

    for( auto & n : _nodes )
    {
        min = min.min( n.bottom_left );
        max = max.max( n.top_right );
    }

    return std::make_pair( min, max );
}

//********************************************************************
void_t graph_viewer::clear( void_t ) noexcept
{
    assert( !_is_in && "call outside of begin/end" );
    _nodes.clear();
    _highlight = invalid;
    _show_data = true;
    _dragging_idx = size_t( -1 );
    _hovered_idx = size_t( -1 );
}

//********************************************************************
bool_t graph_viewer::draw_all_nodes( void_t ) noexcept
{
    // Clip before tessellating the slot circles. Their screen-space radii
    // grow with zoom even on nodes far outside the viewport.
    for( size_t i = 0; i < _nodes.size(); ++i )
    {
        auto const & n = _nodes[ i ];
        if( !n.used || i == _hovered_idx ) continue;
        if( !n.inputs.empty() || !n.outputs.empty() )
        {
            auto const low = _can->world_to_screen( n.bottom_left - motor::math::vec2f_t( 7.0f ) );
            auto const high = _can->world_to_screen( n.top_right + motor::math::vec2f_t( 7.0f ) );
            if( !ImGui::IsRectVisible( { low.x, high.y }, { high.x, low.y } ) ) continue;
        }
        this_t::draw_node( i );
    }
    if( _hovered_idx != size_t( -1 ) )
    {
        this_t::draw_node( _hovered_idx );
    }
    return true;
}

//********************************************************************
bool_t graph_viewer::draw_node( size_t const idx ) noexcept
{
    if( idx >= _nodes.size() || !_nodes[ idx ].used ) return false;

    auto & n = _nodes[ idx ];

    auto size = n.size();
    size.x( std::max( size.x(), n.measure_title( *_can ) ) );
    n.top_right = n.bottom_left + size;

    auto const pos = n.visible_bottom( _show_data );
    size.y( n.top_right.y() - pos.y() );

    // size = abs( bottom_left - top_right )
    float_t const body_h = size.y() - header_height;

    float_t const radius = 6.0f;

    // draw header
    _can->draw_rect_filled( { { pos.x(), pos.y() + body_h }, { size.x(), header_height },
        n.header_color, 6.0f, ImDrawFlags_RoundTop } );

    // draw body
    _can->draw_rect_filled(
        { pos, { size.x(), body_h }, n.body_color, radius, ImDrawFlags_RoundBottom } );

    _can->push_clip_rect(
        { .pos = pos + motor::math::vec2f_t( title_padding, body_h ), .size = n.title_size } );

    _can->draw_text( { .title = n.title.c_str(),
        .pos = pos + motor::math::vec2f_t( title_padding, body_h ),
        .font_height = title_height,
        .color = n.text_color } );

    _can->pop_clip_rect();

    {
        motor::math::vec3f_t bc = {
            n.border_color.Value.x, n.border_color.Value.y, n.border_color.Value.z };

        if( n.is_hovered ) bc = motor::math::vec3f_t( 0.95f );

        ImColor border_color = { bc.x(), bc.y(), bc.z(), n.border_color.Value.w };

        _can->draw_rect( { .pos = pos, .size = size, .color = border_color, .radius = radius } );
    }

    if( _show_data )
    {
        this_t::draw_slots( n, false );
        this_t::draw_slots( n, true );
    }
    return true;
}

//********************************************************************
void_t graph_viewer::find_slot( void_t ) noexcept
{
    _highlight = invalid;
    if( !_show_data || _dragging_idx != invalid || !ImGui::IsItemHovered() ) return;

    auto const mouse = _can->screen_to_world( ImGui::GetMousePos() );
    for( auto const & n : _nodes )
    {
        if( !n.used ) continue;
        auto const hit = [ & ]( slots const & list, bool_t const output )
        {
            for( size_t i = 0; i < list.size(); ++i )
            {
                auto const d = mouse - n.slot_position( i, output );
                float_t const x = output ? -d.x() : d.x();
                if( std::abs( d.y() ) > slot_pitch * 0.5f || x < -8.0f ||
                    x > list[ i ].width + slot_padding )
                    continue;

                _highlight = list[ i ].connection_id;
                return true;
            }
            return false;
        };
        if( hit( n.inputs, false ) || hit( n.outputs, true ) ) return;
    }
}

//********************************************************************
void_t graph_viewer::draw_slots( node_entry const & node, bool_t const output ) noexcept
{
    auto const & list = output ? node.outputs : node.inputs;
    for( size_t i = 0; i < list.size(); ++i )
    {
        auto const & s = list[ i ];
        bool_t const connected = s.connection_id != invalid;
        bool_t const active = connected && s.connection_id == _highlight;
        auto const pos = node.slot_position( i, output );
        auto const color = active ? highlight_color : s.external ? external_color : connected_color;
        auto const text = active || s.external ? color
                          : connected          ? ImColor( 222, 230, 238 )
                                               : ImColor( 155, 169, 185 );
        float_t const x = output ? -slot_padding - s.width : slot_padding;
        _can->draw_text( { .title = s.label.c_str(),
            .pos = pos + motor::math::vec2f_t( x, -0.5f * slot_font ),
            .font_height = slot_font,
            .color = text } );
        _can->draw_circle( { pos, 6.0f, node.body_color } );
        _can->draw_circle( { pos, active ? 5.5f : 4.5f,
            connected ? color : ImColor( 155, 169, 185 ), connected } );
    }
}

//********************************************************************
void_t graph_viewer::draw_link( link_info const & li ) noexcept
{
    if( li.node_id_from >= _nodes.size() || !_nodes[ li.node_id_from ].used ) return;
    if( li.node_id_to >= _nodes.size() || !_nodes[ li.node_id_to ].used ) return;

    auto const a = this_t::exec_pin_position( { li.node_id_from, this_t::exec_pin::out } );
    auto const b = this_t::exec_pin_position( { li.node_id_to, this_t::exec_pin::in } );

    this_t::draw_curve( a, b, li.color, 2.0f );
}

//********************************************************************
void_t graph_viewer::draw_curve( motor::math::vec2f_in_t a, motor::math::vec2f_in_t b,
    ImColor const color, float_t const thickness ) noexcept
{
    // Keep forward links inside the gap even on a tall fan-out.
    float_t const reach = ( b - a ).length() * 0.25f;
    float_t const bend = b.x() > a.x() ? std::min( reach, ( b.x() - a.x() ) * 0.5f ) : reach;

    auto const pad = motor::math::vec2f_t( thickness );
    auto const low = _can->world_to_screen( a.min_ed( { b.x() - bend, b.y() } ) - pad );
    auto const high = _can->world_to_screen( b.max_ed( { a.x() + bend, a.y() } ) + pad );
    if( !ImGui::IsRectVisible( { low.x, high.y }, { high.x, low.y } ) ) return;

    _can->draw_bezier_curve(
        { { a, { a.x() + bend, a.y() }, { b.x() - bend, b.y() }, b }, color, thickness } );
}

//********************************************************************
motor::math::vec2f_t graph_viewer::exec_pin_position( this_t::exec_pin_info const & ifo ) noexcept
{
    auto const p0 = _nodes[ ifo.node_id ].top_right;
    auto const p1 = _nodes[ ifo.node_id ].bottom_left;

    auto const pos = ifo.pin == exec_pin::out ? p0 : motor::math::vec2f_t{ p1.x(), p0.y() };
    return pos + motor::math::vec2f_t( 0.0f, -0.5f * header_height );
}
