// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#include "profiling_timeline.h"

#include <motor/std/sstream>
#include "imgui.h"
#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace motor::tool;

namespace
{
using kind = motor::profiling::probe_type;
using seconds = std::chrono::duration< double_t >;
constexpr double_t history = 5.0;
constexpr double_t min_span = 0.000001;
constexpr size_t max_events = 65536;

constexpr ImU32 ink = IM_COL32( 222, 231, 244, 255 );
constexpr ImU32 muted = IM_COL32( 155, 172, 193, 255 );
constexpr ImU32 green = IM_COL32( 99, 222, 182, 255 );
constexpr ImU32 background = IM_COL32( 20, 26, 36, 255 );
constexpr ImU32 border = IM_COL32( 53, 65, 81, 255 );

ImU32 color( kind const type, size_t const id = 0 )
{
    constexpr ImU32 palette[] = { IM_COL32( 111, 181, 246, 255 ), IM_COL32( 102, 213, 192, 255 ),
        IM_COL32( 174, 166, 248, 255 ), IM_COL32( 115, 204, 231, 255 ) };
    switch( type )
    {
    case kind::phase:
        return IM_COL32( 189, 169, 255, 255 );
    case kind::marker:
        return IM_COL32( 255, 206, 117, 255 );
    case kind::wait:
        return IM_COL32( 250, 187, 100, 255 );
    case kind::lock_acquire:
        return IM_COL32( 248, 126, 118, 255 );
    case kind::idle:
        return IM_COL32( 78, 93, 113, 255 );
    default:
        return palette[ id % std::size( palette ) ];
    }
}

char_cptr_t type_name( kind const type )
{
    switch( type )
    {
    case kind::phase:
        return "Phase";
    case kind::marker:
        return "Marker";
    case kind::wait:
        return "Wait";
    case kind::lock_acquire:
        return "Lock";
    case kind::idle:
        return "Idle";
    default:
        return "Scope";
    }
}

struct unit
{
    double_t scale;
    char_cptr_t suffix;
};

unit time_unit( double_t const s )
{
    if( s >= 1.0 ) return { 1.0, "s" };
    if( s >= 0.001 ) return { 1000.0, "ms" };
    return { 1000000.0, "us" };
}

void_t duration( char_cptr_t const label, double_t const s )
{
    auto const u = time_unit( s );
    ImGui::Text( "%s %.2f %s", label, s * u.scale, u.suffix );
}

// Drawing each dash as a thin quad avoids the extra anti-aliasing geometry
// of line segments. Leave room for the visible intervals on dense traces.
void_t guide(
    ImDrawList * draw, float_t const x, float_t const y, float_t const bottom, ImU32 const tint )
{
    auto const px = std::floor( x );
    for( float_t top = y; top < bottom && draw->VtxBuffer.Size < 52000; top += 9.0f )
    {
        draw->AddRectFilled( ImVec2( px, top ), ImVec2( px + 1, top + 4 ), tint );
    }
}

// Return the right edge of the hit area, including the label when it fits.
float_t draw_marker( ImDrawList * draw, ImVec2 const p, float_t const limit, char_cptr_t const name,
    float_t const font )
{
    auto const tint = color( kind::marker );
    draw->AddQuadFilled( ImVec2( p.x, p.y - 5 ), ImVec2( p.x + 5, p.y ), ImVec2( p.x, p.y + 5 ),
        ImVec2( p.x - 5, p.y ), tint );
    auto const end = p.x + 9.0f + ImGui::CalcTextSize( name ).x;
    if( end + 6.0f > limit ) return p.x + 5.0f;
    draw->AddText( ImVec2( p.x + 9.0f, p.y - font * 0.5f ), tint, name );
    return end;
}
} // namespace

// Keep pipeline annotations separate from CPU work. Markers in one category can
// come from different threads. Phase nesting is local to the emitting thread.
profiling_timeline::track & profiling_timeline::find_track(
    site const & info, std::thread::id const tid ) noexcept
{
    auto const group = info.type == kind::phase    ? lane::phase
                       : info.type == kind::marker ? lane::marker
                                                   : lane::thread;

    for( auto & row : _tracks )
    {
        if( row.group != group ) continue;
        if( group != lane::marker && row.tid != tid ) continue;
        if( group != lane::thread && row.label != info.category ) continue;

        if( row.label != info.category ) row.label = "Thread";
        return row;
    }

    auto pos = _tracks.end();
    if( group != lane::thread )
    {
        pos = std::find_if( _tracks.begin(), _tracks.end(),
            [ group ]( track const & row ) { return row.group >= group; } );
    }
    auto & row = *_tracks.emplace( pos );
    row.group = group;
    row.label = info.category;
    if( group != lane::marker )
    {
        row.tid = tid;
        motor::stringstream_t os;
        os << "TID " << tid;
        row.thread_id = os.str();
    }
    return row;
}

bool_t profiling_timeline::visible( lane const group ) const noexcept
{
    if( group == lane::phase ) return _show_phases;
    if( group == lane::marker ) return _show_markers;
    return true;
}

// The producer delivers scopes when they finish. An enclosing interval may arrive
// several updates after its children, so keep each thread in completion order.
void_t profiling_timeline::update( manager::data_points_cref_t points ) noexcept
{
    if( !_live || points.empty() ) return;
    if( _tracks.empty() )
    {
        _origin = points.front().begin;
        _last = 0.0;
    }

    for( auto const & p : points )
    {
        auto [ it, added ] = _sites.try_emplace( p.probe_id );
        if( added )
        {
            it->second = { manager::get_category( p.probe_id ), manager::get_name( p.probe_id ),
                manager::get_type( p.probe_id ) };
        }

        auto & row = find_track( it->second, p.tid );
        auto const begin = seconds( p.begin - _origin ).count();
        auto const end = begin + seconds( p.dur ).count();
        interval const event{ p.probe_id, begin, end, p.tid };

        // Batches can be grouped by thread, especially in the suites. Merge
        // out-of-order events by completion time so range searches stay valid.
        auto & events = row.events;
        if( !events.empty() && end < events.back().end )
        {
            auto pos = std::upper_bound( events.begin(), events.end(), end,
                []( double_t const t, interval const & e ) { return t < e.end; } );
            events.insert( pos, event );
        }
        else
            events.push_back( event );
        _last = std::max( _last, end );
    }

    // Share a fixed history budget between the active tracks.
    auto const cutoff = _last - history;
    size_t const limit = std::max( size_t( 1 ), max_events / _tracks.size() );
    _first = _last;
    _limited = false;
    for( auto & row : _tracks )
    {
        auto & events = row.events;
        auto keep = std::lower_bound( events.begin(), events.end(), cutoff,
            []( interval const & e, double_t const time ) { return e.end < time; } );
        if( size_t( events.end() - keep ) > limit )
        {
            keep = events.end() - limit;
            _limited = true;
        }
        events.erase( events.begin(), keep );

        if( row.group == lane::marker )
        {
            if( !events.empty() ) _first = std::min( _first, events.front().begin );
            continue;
        }

        // Walk backwards so parents precede their children. Subtract each direct
        // child's inclusive duration once, even when it also contains children.
        _parents.clear();
        row.levels = 1;
        for( size_t i = events.size(); i > 0; --i )
        {
            auto & e = events[ i - 1 ];
            while( !_parents.empty() && e.begin < events[ _parents.back() ].begin )
                _parents.pop_back();
            e.depth = _parents.size();
            e.self = e.end - e.begin;
            if( !_parents.empty() ) events[ _parents.back() ].self -= e.self;
            _parents.push_back( i - 1 );
            row.levels = std::max( row.levels, _parents.size() );
            _first = std::min( _first, std::max( e.begin, cutoff ) );
        }
    }
    std::erase_if( _tracks, []( track const & row ) { return row.events.empty(); } );
    _left = _last - _span;
}

void_t profiling_timeline::clear( void_t ) noexcept
{
    _tracks.clear();
    _sites.clear();
    _selected = {};
    _first = _last = _left = 0.0;
    _limited = _panning = false;
}

void_t profiling_timeline::set_view( double_t const left, double_t const span ) noexcept
{
    _live = false;
    _span = std::clamp( span, min_span, std::max( min_span, _last - _first ) );
    _left = std::clamp( left, _first, std::max( _first, _last - _span ) );
}

void_t profiling_timeline::draw_plot( float_t const height ) noexcept
{
    auto const font = ImGui::GetFontSize();
    auto const line = font + 10.0f;
    auto const gutter = std::min( font * 11.0f, ImGui::GetContentRegionAvail().x * 0.26f );
    auto const levels = []( track const & row )
    {
        return float_t( row.expanded ? row.levels : 1 );
    };
    auto const min_height = [ = ]( track const & row )
    {
        if( row.group != lane::thread ) return 10.0f + line * levels( row );
        return 16.0f + std::max( font * 2.8f, line * levels( row ) );
    };

    float_t plot_height = font + 14.0f;
    size_t threads = 0;
    for( auto const & row : _tracks )
    {
        if( !visible( row.group ) ) continue;
        plot_height += min_height( row );
        if( row.group == lane::thread ) ++threads;
    }
    auto const extra = std::clamp(
        ( height - plot_height ) / float_t( std::max( size_t( 1 ), threads ) ), 0.0f, font * 3.8f );
    auto const row_height = [ = ]( track const & row )
    {
        return min_height( row ) + ( row.group == lane::thread ? extra : 0.0f );
    };
    auto const start = ImGui::GetCursorScreenPos();
    ImGui::SetCursorPosX( ImGui::GetCursorPosX() + gutter );
    ImPlot::PushStyleVar( ImPlotStyleVar_PlotPadding, ImVec2( 5, 3 ) );
    ImPlot::PushStyleVar( ImPlotStyleVar_PlotBorderSize, 0.0f );
    ImPlot::PushStyleVar( ImPlotStyleVar_PlotMinSize, ImVec2( 1, 1 ) );
    ImPlot::PushStyleColor( ImPlotCol_PlotBg, background );
    ImPlot::PushStyleColor( ImPlotCol_AxisText, muted );
    ImPlot::PushStyleColor( ImPlotCol_AxisGrid, border );
    if( !ImPlot::BeginPlot( "##threads", ImVec2( -1, std::max( height, plot_height ) ),
            ImPlotFlags_CanvasOnly | ImPlotFlags_NoInputs | ImPlotFlags_NoFrame ) )
    {
        ImPlot::PopStyleColor( 3 );
        ImPlot::PopStyleVar( 3 );
        return;
    }

    // Zero is the newest completed event. Only the displayed units change on zoom.
    auto const u = time_unit( _span );
    auto const x = [ & ]( double_t const t )
    {
        return ( t - _last ) * u.scale;
    };
    ImPlot::SetupAxis(
        ImAxis_X1, nullptr, ImPlotAxisFlags_Opposite | ImPlotAxisFlags_NoInitialFit );
    ImPlot::SetupAxis(
        ImAxis_Y1, nullptr, ImPlotAxisFlags_NoDecorations | ImPlotAxisFlags_NoInitialFit );
    ImPlot::SetupAxisFormat( ImAxis_X1,
        []( double_t const v, char_ptr_t text, int_t const size, void_ptr_t data )
    {
        if( std::abs( v ) < 1.0e-8 ) return std::snprintf( text, size, "0" );
        auto const & range = *static_cast< double_t const * >( data );
        return std::snprintf( text, size, "%.*f %s",
            range * time_unit( range ).scale < 20.0 ? 2 : 1, v, time_unit( range ).suffix );
    }, &_span );
    ImPlot::SetupAxesLimits( x( _left ), x( _left + _span ), 0.0, 1.0, ImPlotCond_Always );
    ImPlot::SetupFinish();

    auto * draw = ImPlot::GetPlotDrawList();
    auto const pos = ImPlot::GetPlotPos();
    auto const size = ImPlot::GetPlotSize();
    auto const right = pos.x + size.x;
    auto const bottom = pos.y + size.y;
    auto const & io = ImGui::GetIO();
    auto const mouse = io.MousePos;
    bool_t const hovered =
        ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect( pos, ImVec2( right, bottom ) );

    selection hover;
    bool_t dense = false;
    ImPlot::PushPlotClipRect();
    float_t y = pos.y;
    float_t thread_top = pos.y;
    for( size_t r = 0; r < _tracks.size(); ++r )
    {
        auto const & row = _tracks[ r ];
        if( !visible( row.group ) ) continue;
        auto const next = y + row_height( row );
        if( row.group != lane::thread ) thread_top = next;
        if( !ImGui::IsRectVisible( ImVec2( pos.x, y ), ImVec2( right, next ) ) )
        {
            y = next;
            continue;
        }
        draw->AddLine( ImVec2( pos.x, y ), ImVec2( right, y ), border );
        auto const stride = row.group == lane::thread
                                ? line + std::min( extra / levels( row ), font * 0.85f )
                                : line;
        float_t last_guide = pos.x - 60.0f;
        auto const first = y + ( next - y - stride * levels( row ) ) * 0.5f;
        auto const & events = row.events;
        auto event = std::lower_bound( events.begin(), events.end(), _left,
            []( interval const & e, double_t const t ) { return e.end < t; } );

        // Collapse subpixel runs on each level. The Motor frontend uses 16-bit indices.
        _edges.assign( row.levels, -1.0f );
        for( ; event != events.end(); ++event )
        {
            if( event->begin > _left + _span || ( !row.expanded && event->depth != 0 ) ) continue;
            if( draw->VtxBuffer.Size > 54000 )
            {
                dense = true;
                break;
            }
            auto const depth = event->depth;
            float_t const x0 = std::max( pos.x, ImPlot::PlotToPixels( x( event->begin ), 0.0 ).x );
            float_t const x1 = std::min( right, ImPlot::PlotToPixels( x( event->end ), 0.0 ).x );
            auto const & info = _sites.at( event->id );
            auto const index = size_t( event - events.begin() );
            bool_t const selected = _selected.row == r && _selected.event == index;

            if( row.group == lane::marker )
            {
                if( x0 < _edges[ 0 ] ) continue;
                auto const limit =
                    event + 1 == events.end()
                        ? right
                        : std::min(
                              right, ImPlot::PlotToPixels( x( ( event + 1 )->begin ), 0.0 ).x );
                auto const center = ( y + next ) * 0.5f;
                auto const end =
                    draw_marker( draw, ImVec2( x0, center ), limit, info.name.c_str(), font );
                _edges[ 0 ] = x0 + 11.0f;

                bool_t const over = hovered && ImGui::IsMouseHoveringRect(
                                                   ImVec2( x0 - 5, y ), ImVec2( end, next ) );
                if( over ) hover = { r, index };
                if( over || selected ) draw->AddCircle( ImVec2( x0, center ), 7.0f, ink );
                if( _show_guides && x0 - last_guide >= 42.0f )
                {
                    guide( draw, x0, next, bottom, IM_COL32( 255, 206, 117, 110 ) );
                    last_guide = x0;
                }
                continue;
            }

            if( x1 <= _edges[ depth ] ) continue;
            float_t const top = first + float_t( depth ) * stride;
            ImVec2 const a( x0, top );
            ImVec2 const b( std::max( x0 + 1.0f, x1 - 1.0f ), top + stride - 2.0f );
            _edges[ depth ] = b.x;
            bool_t const over = hovered && ImGui::IsMouseHoveringRect( a, b );
            if( over ) hover = { r, index };

            if( row.group == lane::phase && _show_guides && x1 - x0 > 25.0f )
            {
                // A clipped edge at the viewport boundary is not a phase boundary.
                if( event->begin >= _left && x0 - last_guide > 10.0f )
                    guide( draw, x0, next, bottom, IM_COL32( 189, 169, 255, 86 ) );
                if( event->end <= _left + _span )
                    guide( draw, x1, next, bottom, IM_COL32( 189, 169, 255, 86 ) );
                last_guide = x1;
            }

            auto const tint = row.group == lane::phase ? IM_COL32( 61, 56, 95, 255 )
                                                       : color( info.type, event->id );
            draw->AddRectFilled( a, b, tint );
            if( row.group == lane::phase )
                draw->AddRectFilled( a, ImVec2( b.x, a.y + 2.0f ), color( kind::phase ) );
            if( b.x - a.x > 12.0f &&
                ImGui::CalcTextSize( info.name.c_str() ).x + 10.0f < b.x - a.x )
            {
                draw->AddText( ImVec2( a.x + 5.0f, a.y + ( stride - font - 2.0f ) * 0.5f ),
                    info.type == kind::idle || info.type == kind::phase ? ink : background,
                    info.name.c_str() );
            }
            if( over || selected ) draw->AddRect( a, b, IM_COL32_WHITE, 0.0f, 2.0f );
        }
        y = next;
        if( dense ) break;
    }
    // Project the selected phase over every worker without changing its timing.
    // A pinned boundary stays in view while inspecting the tasks below it.
    auto const focus = hover.row < _tracks.size() && _tracks[ hover.row ].group != lane::thread
                           ? hover
                           : _selected;
    if( focus.row < _tracks.size() )
    {
        auto const & row = _tracks[ focus.row ];
        auto const & e = row.events[ focus.event ];
        if( row.group == lane::phase && _show_phases )
        {
            auto const x0 = ImPlot::PlotToPixels( x( e.begin ), 0.0 ).x;
            auto const x1 = ImPlot::PlotToPixels( x( e.end ), 0.0 ).x;
            draw->AddRectFilled(
                ImVec2( x0, thread_top ), ImVec2( x1, bottom ), IM_COL32( 185, 164, 255, 55 ) );
            guide( draw, x0, thread_top, bottom, ink );
            guide( draw, x1, thread_top, bottom, ink );
        }
        else if( row.group == lane::marker && _show_markers )
            guide( draw, ImPlot::PlotToPixels( x( e.begin ), 0.0 ).x, thread_top, bottom,
                color( kind::marker ) );
    }
    if( hovered && ( hover.row >= _tracks.size() || _tracks[ hover.row ].group == lane::thread ) )
    {
        draw->AddLine(
            ImVec2( mouse.x, pos.y ), ImVec2( mouse.x, bottom ), IM_COL32( 244, 249, 255, 135 ) );
    }
    ImPlot::PopPlotClipRect();
    ImPlot::EndPlot();
    ImPlot::PopStyleColor( 3 );
    ImPlot::PopStyleVar( 3 );

    // Keep thread labels out of the plot clip rectangle.
    draw->AddText( ImVec2( start.x + 6.0f, start.y + 3.0f ), muted, "TIMELINE" );
    y = pos.y;
    for( auto & row : _tracks )
    {
        if( !visible( row.group ) ) continue;
        auto const next = y + row_height( row );
        ImVec2 const a( start.x, y ), b( pos.x, next );
        if( ImGui::IsRectVisible( a, b ) )
        {
            bool_t const over =
                row.levels > 1 && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect( a, b );
            draw->AddRectFilled( a, b, over ? border : IM_COL32( 29, 38, 51, 255 ) );
            draw->AddLine( a, ImVec2( b.x, y ), border );
            draw->PushClipRect( a, b, true );
            auto const label_y =
                y + ( next - y ) * 0.5f - ( row.group == lane::thread ? font + 2.0f : font * 0.5f );
            auto const label_color = row.group == lane::phase    ? color( kind::phase )
                                     : row.group == lane::marker ? color( kind::marker )
                                                                 : ink;
            if( row.levels > 1 )
                draw->AddText( ImVec2( a.x + 6.0f, label_y ), green, row.expanded ? "-" : "+" );
            draw->AddText( ImVec2( a.x + 21.0f, label_y ), label_color, row.label.c_str() );
            if( row.group == lane::thread )
                draw->AddText(
                    ImVec2( a.x + 21.0f, label_y + 4.0f + font ), muted, row.thread_id.c_str() );
            draw->PopClipRect();
            if( over && ImGui::IsMouseClicked( ImGuiMouseButton_Left ) )
                row.expanded = !row.expanded;
        }
        y = next;
    }

    if( hovered && ImGui::IsMouseClicked( ImGuiMouseButton_Left ) )
    {
        _selected = hover;
        if( hover.row < _tracks.size() )
        {
            _live = false;
            if( ImGui::IsMouseDoubleClicked( ImGuiMouseButton_Left ) )
            {
                auto const & e = _tracks[ hover.row ].events[ hover.event ];
                if( _tracks[ hover.row ].group == lane::marker )
                    set_view( e.begin - _span * 0.125, _span * 0.25 );
                else
                {
                    auto const pad = ( e.end - e.begin ) * 0.1;
                    set_view( e.begin - pad, e.end - e.begin + 2.0 * pad );
                }
            }
        }
    }

    if( hovered && io.MouseWheel != 0.0f )
    {
        auto const fraction = ( mouse.x - pos.x ) / size.x;
        auto const span = std::clamp( _span * std::pow( 0.75, io.MouseWheel ), min_span, history );
        set_view( _left + fraction * ( _span - span ), span );
    }
    if( hovered && ImGui::IsMouseClicked( ImGuiMouseButton_Middle ) )
    {
        _panning = true;
        _live = false;
    }
    else if( !ImGui::IsMouseDown( ImGuiMouseButton_Middle ) )
        _panning = false;
    else if( _panning )
        set_view( _left - io.MouseDelta.x * _span / size.x, _span );

    if( dense ) draw->AddText( pos, ink, "Dense trace - zoom in" );
    _hover = hover;
}

void_t profiling_timeline::draw_details( selection const & selected ) const noexcept
{
    if( selected.row >= _tracks.size() )
    {
        ImGui::TextColored( ImGui::ColorConvertU32ToFloat4( muted ),
            "Wheel: zoom    Middle drag: pan    Click: select    Double-click: focus" );
        return;
    }
    auto const & row = _tracks[ selected.row ];
    auto const & e = row.events[ selected.event ];
    auto const & info = _sites.at( e.id );
    ImGui::TextColored(
        ImGui::ColorConvertU32ToFloat4( color( info.type, e.id ) ), "%s", type_name( info.type ) );
    ImGui::SameLine();
    if( row.group == lane::marker )
    {
        motor::stringstream_t os;
        os << e.source;
        ImGui::Text(
            "%s / %s    TID %s", info.category.c_str(), info.name.c_str(), os.str().c_str() );
        ImGui::Text( "Time %+.3f ms", ( e.begin - _last ) * 1000.0 );
        return;
    }
    ImGui::Text( "%s / %s    %s", info.category.c_str(), info.name.c_str(), row.thread_id.c_str() );
    duration( "Duration", e.end - e.begin );
    if( row.group == lane::thread )
    {
        ImGui::SameLine( 0.0f, 20.0f );
        duration( "Self", std::max( 0.0, e.self ) );
    }
    ImGui::SameLine( 0.0f, 20.0f );
    ImGui::Text( "Start %+.3f ms", ( e.begin - _last ) * 1000.0 );
}

void_t profiling_timeline::display( void_t ) noexcept
{
    ImGui::PushID( this );
    ImGui::PushStyleVar( ImGuiStyleVar_FrameRounding, 4.0f );
    ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 12, 6 ) );
    ImGui::PushStyleColor( ImGuiCol_Button, IM_COL32( 44, 60, 79, 255 ) );
    ImGui::PushStyleColor( ImGuiCol_ButtonHovered, IM_COL32( 63, 84, 108, 255 ) );
    ImGui::PushStyleColor( ImGuiCol_Text, ink );

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored( ImGui::ColorConvertU32ToFloat4( _live ? green : color( kind::wait ) ),
        _live ? "LIVE" : "PAUSED" );
    ImGui::SameLine( ImGui::GetCursorPosX() + ImGui::CalcTextSize( "PAUSED" ).x + 16.0f );
    if( ImGui::Button(
            _live ? "Pause" : "Live", ImVec2( ImGui::CalcTextSize( "Pause" ).x + 24, 0 ) ) )
    {
        _live = !_live;
        if( _live )
        {
            _selected = {};
            _left = _last - _span;
        }
    }
    ImGui::SameLine();
    if( ImGui::Button( "Fit" ) && !_tracks.empty() ) set_view( _first, _last - _first );
    ImGui::SameLine();
    if( ImGui::Button( "Clear" ) ) clear();

    if( ImGui::GetContentRegionAvail().x > 530.0f )
    {
        ImGui::SameLine( 0, 20 );
        duration( "View", _span );
        ImGui::SameLine( 0, 18 );
        duration( "History", _last - _first );
        if( _limited )
        {
            ImGui::SameLine();
            ImGui::TextUnformatted( "(limited)" );
        }
    }
    ImGui::PopStyleColor( 3 );
    ImGui::PopStyleVar( 2 );

    ImGui::Spacing();
    for( auto const type : { kind::scope, kind::wait, kind::lock_acquire, kind::idle } )
    {
        if( type != kind::scope ) ImGui::SameLine( 0, 18 );
        auto const p = ImGui::GetCursorScreenPos();
        auto const half = ImGui::GetTextLineHeight() * 0.5f;
        ImGui::GetWindowDrawList()->AddCircleFilled(
            ImVec2( p.x + 5, p.y + half ), 4, color( type ) );
        ImGui::Dummy( ImVec2( 10, 2 * half ) );
        ImGui::SameLine( 0, 4 );
        ImGui::TextUnformatted( type_name( type ) );
    }

    if( !_tracks.empty() && _tracks.front().group != lane::thread )
    {
        if( ImGui::GetContentRegionAvail().x > 40.0f * ImGui::GetFontSize() )
            ImGui::SameLine( 0, 30 );
        ImGui::PushStyleVar( ImGuiStyleVar_FramePadding, ImVec2( 2, 0 ) );
        ImGui::PushStyleColor( ImGuiCol_CheckMark, color( kind::phase ) );
        ImGui::Checkbox( "Phases", &_show_phases );
        ImGui::PopStyleColor();
        ImGui::SameLine( 0, 16 );
        ImGui::PushStyleColor( ImGuiCol_CheckMark, color( kind::marker ) );
        ImGui::Checkbox( "Markers", &_show_markers );
        ImGui::PopStyleColor();
        ImGui::SameLine( 0, 16 );
        ImGui::Checkbox( "Guides", &_show_guides );
        ImGui::PopStyleVar();
        if( _selected.row < _tracks.size() && !visible( _tracks[ _selected.row ].group ) )
            _selected = {};
    }

    _hover = {};
    auto const height = std::max( 100.0f,
        ImGui::GetContentRegionAvail().y - ImGui::GetTextLineHeightWithSpacing() * 3.0f - 10.0f );
    ImGui::PushStyleColor( ImGuiCol_ChildBg, background );
    if( ImGui::BeginChild(
            "##capture", ImVec2( 0, height ), 0, ImGuiWindowFlags_NoScrollWithMouse ) )
    {
        if( _tracks.empty() )
        {
            ImGui::TextColored( ImGui::ColorConvertU32ToFloat4( muted ),
                _live ? "Waiting for completed probes..."
                      : "Capture cleared. Press Live to resume." );
        }
        else if( ImGui::GetContentRegionAvail().x > 100.0f )
            draw_plot( height );
    }
    ImGui::EndChild();
    ImGui::PopStyleColor();
    ImGui::Spacing();
    auto const pinned_task =
        _selected.row < _tracks.size() && _tracks[ _selected.row ].group == lane::thread;
    draw_details( pinned_task || _hover.row >= _tracks.size() ? _selected : _hover );
    ImGui::PopID();
}
