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
} // namespace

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

        auto row = std::find_if(
            _tracks.begin(), _tracks.end(), [ & ]( track const & t ) { return t.tid == p.tid; } );
        if( row == _tracks.end() )
        {
            motor::stringstream_t os;
            os << "TID " << p.tid;
            row = _tracks.emplace( _tracks.end() );
            row->tid = p.tid;
            row->thread_id = os.str();
            row->label = it->second.category;
        }
        else if( row->label != it->second.category )
            row->label = "Thread";

        auto const begin = seconds( p.begin - _origin ).count();
        auto const end = begin + seconds( p.dur ).count();
        row->events.push_back( { p.probe_id, begin, end } );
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
        return 16.0f + std::max( font * 2.8f, line * levels( row ) );
    };

    float_t plot_height = font + 14.0f;
    for( auto const & row : _tracks ) plot_height += min_height( row );
    auto const extra =
        std::clamp( ( height - plot_height ) / float_t( _tracks.size() ), 0.0f, font * 3.8f );
    auto const row_height = [ = ]( track const & row )
    {
        return min_height( row ) + extra;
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
    for( size_t r = 0; r < _tracks.size(); ++r )
    {
        auto const & row = _tracks[ r ];
        auto const next = y + row_height( row );
        if( !ImGui::IsRectVisible( ImVec2( pos.x, y ), ImVec2( right, next ) ) )
        {
            y = next;
            continue;
        }
        draw->AddLine( ImVec2( pos.x, y ), ImVec2( right, y ), border );
        auto const stride = line + std::min( extra / levels( row ), font * 0.85f );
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
            if( x1 <= _edges[ depth ] ) continue;
            float_t const top = first + float_t( depth ) * stride;
            ImVec2 const a( x0, top );
            ImVec2 const b( std::max( x0 + 1.0f, x1 - 1.0f ), top + stride - 2.0f );
            _edges[ depth ] = b.x;
            auto const & info = _sites.at( event->id );
            auto const index = size_t( event - events.begin() );
            bool_t const over = hovered && ImGui::IsMouseHoveringRect( a, b );
            if( over ) hover = { r, index };

            draw->AddRectFilled( a, b, color( info.type, event->id ) );
            if( b.x - a.x > 12.0f &&
                ImGui::CalcTextSize( info.name.c_str() ).x + 10.0f < b.x - a.x )
            {
                draw->AddText( ImVec2( a.x + 5.0f, a.y + ( stride - font - 2.0f ) * 0.5f ),
                    info.type == kind::idle ? ink : background, info.name.c_str() );
            }
            if( over || ( _selected.row == r && _selected.event == index ) )
                draw->AddRect( a, b, IM_COL32_WHITE, 0.0f, 2.0f );
        }
        y = next;
        if( dense ) break;
    }
    if( hovered )
    {
        draw->AddLine(
            ImVec2( mouse.x, pos.y ), ImVec2( mouse.x, bottom ), IM_COL32( 244, 249, 255, 135 ) );
    }
    ImPlot::PopPlotClipRect();
    ImPlot::EndPlot();
    ImPlot::PopStyleColor( 3 );
    ImPlot::PopStyleVar( 3 );

    // Keep thread labels out of the plot clip rectangle.
    draw->AddText( ImVec2( start.x + 6.0f, start.y + 3.0f ), muted, "THREAD" );
    y = pos.y;
    for( auto & row : _tracks )
    {
        auto const next = y + row_height( row );
        ImVec2 const a( start.x, y ), b( pos.x, next );
        if( ImGui::IsRectVisible( a, b ) )
        {
            bool_t const over =
                row.levels > 1 && ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect( a, b );
            draw->AddRectFilled( a, b, over ? border : IM_COL32( 29, 38, 51, 255 ) );
            draw->AddLine( a, ImVec2( b.x, y ), border );
            draw->PushClipRect( a, b, true );
            auto const label_y = y + ( next - y ) * 0.5f - font - 2.0f;
            if( row.levels > 1 )
                draw->AddText( ImVec2( a.x + 6.0f, label_y ), green, row.expanded ? "-" : "+" );
            draw->AddText( ImVec2( a.x + 21.0f, label_y ), ink, row.label.c_str() );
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
                auto const pad = ( e.end - e.begin ) * 0.1;
                set_view( e.begin - pad, e.end - e.begin + 2.0 * pad );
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
    ImGui::Text( "%s / %s    %s", info.category.c_str(), info.name.c_str(), row.thread_id.c_str() );
    duration( "Duration", e.end - e.begin );
    ImGui::SameLine( 0.0f, 20.0f );
    duration( "Self", std::max( 0.0, e.self ) );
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
    draw_details( _selected.row < _tracks.size() ? _selected : _hover );
    ImGui::PopID();
}
