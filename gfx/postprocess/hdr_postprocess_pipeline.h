// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../api.h"
#include "../typedefs.h"

#include "tone_map_stage.hpp"
#include "ssao_stage.hpp"
#include "ssdo_stage.hpp"
#include "dof_stage.hpp"
#include "bright_pass_stage.hpp"
#include "bloom_stage.h"
#include "merge_stage.hpp"
#include "fxaa_stage.hpp"

#include <motor/graphics/object/msl_object.h>
#include <motor/graphics/object/state_object.h>
#include <motor/graphics/object/geometry_object.h>
#include <motor/graphics/object/framebuffer_object.h>
#include <motor/graphics/frontend/gen4/frontend.hpp>

#include <motor/property/property_sheet.hpp>

#include <motor/std/hash_map>
#include <optional>

namespace motor
{
namespace gfx
{
class MOTOR_GFX_API hdr_postprocess_pipeline
{
    motor_this_typedefs( hdr_postprocess_pipeline );

  private: // post off-screen

    motor::graphics::framebuffer_object_mtr_t _hdr_fbs[ 2 ] = {};
    motor::graphics::state_object_mtr_t _hdr_so = nullptr;
    motor::graphics::state_object_mtr_t _zpre_so = nullptr;

    motor::graphics::state_object_mtr_t _post_so = nullptr;
    motor::graphics::geometry_object_mtr_t _post_quad = nullptr;

    enum class framebuffer_type
    {
        full_hdr_0,
        full_hdr_1,
        full_hdr_2,
        full_hdr_3,
        half_hdr,
        quater_hdr,
        eigth_hdr,
        sixteenth_hdr,
        full_ldr,
        num_types
    };
    std::array< motor::graphics::framebuffer_object_mtr_t, size_t( framebuffer_type::num_types ) >
        _post_fbs;

    static size_t to_idx( framebuffer_type const fbt ) noexcept
    {
        return size_t( fbt );
    }

    // the resolution we use for the
    // post processing framebuffers
    motor::math::vec2ui_t _post_fb_dims = motor::math::vec2ui_t( 1920, 1080 );
    bool_t _size_changed = false;

  private: // map to screen

    motor::graphics::state_object_mtr_t _mts_so = nullptr;
    motor::graphics::msl_object_mtr_t _msl = nullptr;

  private: // window size

    motor::math::vec2ui_t _wdims;
    bool_t _wsize_changed = false;

  private:

    enum class ao_mode
    {
        off,
        ssao,
        ssdo
    };

    using color_source_t = motor::wire::output_slot< motor::graphics::texture_variable_data >;
    using color_input_t = motor::wire::input_slot< motor::graphics::texture_variable_data >;
    color_source_t * _scene_color = nullptr;
    motor::gfx::ssao_stage_mtr_t _ssao = nullptr;
    motor::gfx::ssdo_stage_mtr_t _ssdo = nullptr;
    motor::gfx::dof_stage_mtr_t _dof = nullptr;
    // The sheet keeps the user's selection while a scene has no depth camera.
    motor::property::property_sheet_t _pipeline_properties;
    std::optional< motor::math::mat4f_t > _projection;
    ao_mode _ao_mode = ao_mode::off;
    bool_t _dof_enabled = false;
    bool_t _bloom_enabled = true;
    bool_t _fxaa_enabled = true;

    motor::gfx::tone_map_stage_mtr_t _tone_map = nullptr;
    motor::gfx::bright_pass_stage_mtr_t _brightpass = nullptr;
    motor::gfx::bloom_stage_mtr_t _bloom = nullptr;
    motor::gfx::merge_stage_mtr_t _merge = nullptr;
    motor::gfx::fxaa_stage_mtr_t _fxaa = nullptr;

  public:

    hdr_postprocess_pipeline( uint_t const w = 1920, uint_t const h = 1080 ) noexcept;
    hdr_postprocess_pipeline( this_cref_t ) = delete;
    hdr_postprocess_pipeline( this_rref_t ) noexcept;
    ~hdr_postprocess_pipeline( void_t ) noexcept;

  public:

    motor::graphics::framebuffer_object_mtr_t borrow_hdr_fb( size_t const idx ) noexcept;
    motor::graphics::state_object_mtr_t borrow_hdr_states( void_t ) noexcept;
    motor::graphics::state_object_mtr_t borrow_zpre_states( void_t ) noexcept;

    // Shader configuration status for this frontend; no resources are exposed.
    motor::gfx::postprocess_status_t check_status(
        motor::graphics::gen4::frontend_ptr_t ) const noexcept;

  public:

    void_t on_resize_window( uint_t const w, uint_t const h ) noexcept;
    void_t on_resize( uint_t const w, uint_t const h ) noexcept;
    void_t init( void_t ) noexcept;
    void_t release( void_t ) noexcept;
    void_t init_render( motor::graphics::gen4::frontend_ptr_t ) noexcept;
    void_t release_render( motor::graphics::gen4::frontend_ptr_t ) noexcept;

    // Supply the projection used by the current depth pass. Null suspends AO and DoF.
    void_t set_projection( motor::math::mat4f_cptr_t const projection ) noexcept;

    // AO and DoF default to off.
    // Enabling one AO stage replaces the other. Disabling an inactive stage has no effect.
    void_t set_ssao( bool_t const enabled, motor::math::mat4f_cref_t projection ) noexcept;
    // SSDO requires view normals in HDR attachment 1 (N * 0.5 + 0.5, alpha 0 if invalid).
    void_t set_ssdo( bool_t const enabled, motor::math::mat4f_cref_t projection ) noexcept;
    void_t set_dof( bool_t const enabled, motor::math::mat4f_cref_t projection ) noexcept;

    // Both are enabled by default. Change the routing after init, before rendering.
    void_t set_bloom_enabled( bool_t const enabled ) noexcept;
    void_t set_fxaa_enabled( bool_t const enabled ) noexcept;

    void_t render( motor::graphics::gen4::frontend_ptr_t, bool_t const temp = false ) noexcept;

  public:

    using inputs_map_t = motor::hash_map< motor::string_t, motor::wire::inputs_mtr_t >;
    inputs_map_t inputs( void_t ) noexcept;

    using property_sheets_t =
        motor::hash_map< motor::string_t, motor::property::property_sheet_mtr_t >;
    property_sheets_t property_sheets( void_t ) noexcept;

    // for properties which are not easily mapped to
    // inputs slots. e.g. shader variables used in multiple passes.
    // this is usually used in ui.
    void_t update_properies( void_t ) noexcept;

    void_t set_map_to_screen_texture_temp( motor::string_in_t name ) noexcept;

  private:

    void_t set_ao_mode(
        ao_mode const mode, bool_t const enabled, motor::math::mat4f_cref_t projection ) noexcept;
    void_t update_depth_stages( void_t ) noexcept;
    void_t update_hdr_inputs( void_t ) noexcept;
    motor::graphics::framebuffer_object_mtr_t borrow_post_framebuffer(
        this_t::framebuffer_type const ) noexcept;
};
motor_typedef( hdr_postprocess_pipeline );
} // namespace gfx
} // namespace motor
