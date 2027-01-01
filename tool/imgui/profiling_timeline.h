// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../api.h"
#include "../typedefs.h"

#include <motor/profiling/manager.h>
#include <motor/std/hash_map>

namespace motor::tool
{
class MOTOR_TOOL_API profiling_timeline
{
    motor_this_typedefs( profiling_timeline );

    using manager = motor::profiling::manager_t;
    using timer = motor::profiling::clock_t;

    struct site
    {
        motor::string_t category;
        motor::string_t name;
        motor::profiling::probe_type type;
    };

    // Seconds relative to the first batch. Keep double precision until drawing.
    struct interval
    {
        size_t id;
        double_t begin;
        double_t end;
        std::thread::id source;
        size_t depth = 0;
        double_t self = 0.0;
    };

    enum class lane
    {
        phase,
        marker,
        thread
    };

    struct track
    {
        lane group;
        std::thread::id tid;
        motor::string_t label;
        motor::string_t thread_id;
        motor::vector< interval > events;
        size_t levels = 1;
        bool_t expanded = true;
    };

    motor::vector< track > _tracks;
    motor::hash_map< size_t, site > _sites;
    // Reuse temporary storage between batches and frames.
    motor::vector< size_t > _parents;
    motor::vector< float_t > _edges;
    timer::time_point _origin{};
    double_t _first = 0.0;
    double_t _last = 0.0;
    double_t _left = 0.0;
    double_t _span = 0.050;
    bool_t _live = true;
    bool_t _panning = false;
    bool_t _limited = false;
    bool_t _show_phases = true;
    bool_t _show_markers = true;
    bool_t _show_guides = true;

    struct selection
    {
        size_t row = size_t( -1 );
        size_t event = 0;
    };
    selection _selected;
    selection _hover;

  public:

    // Feed each completed batch once on the UI thread. Pausing freezes the capture.
    void_t update( manager::data_points_cref_t ) noexcept;
    void_t display( void_t ) noexcept;
    void_t clear( void_t ) noexcept;

  private:

    track & find_track( site const & info, std::thread::id const tid ) noexcept;
    bool_t visible( lane const group ) const noexcept;
    void_t draw_plot( float_t const height ) noexcept;
    void_t draw_details( selection const & ) const noexcept;
    void_t set_view( double_t const left, double_t const span ) noexcept;
};
motor_typedef( profiling_timeline );
} // namespace motor::tool
