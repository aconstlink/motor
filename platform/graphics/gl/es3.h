// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../../api.h"
#include "../../typedefs.h"
#include <motor/graphics/backend/gen4/backend.h>

namespace motor
{
namespace platform
{
namespace gen4
{
class MOTOR_PLATFORM_API es3_backend : public motor::graphics::gen4::backend
{
    typedef motor::graphics::gen4::backend base_t;
    motor_this_typedefs( es3_backend );

  private:

    struct pimpl;
    pimpl * _pimpl = nullptr;

  public:

    explicit es3_backend( void_ptr_t const gles_module ) noexcept;
    es3_backend( this_cref_t ) = delete;
    es3_backend( this_rref_t ) = delete;
    virtual ~es3_backend( void_t ) noexcept override;

    bool_t valid( void_t ) const noexcept;
    // Abandon GPU names if the EGL context can no longer be made current.
    void_t on_context_destruction( void_t ) noexcept;

  public:

    virtual void_t set_window_info( window_info_cref_t ) noexcept override;

    virtual motor::graphics::result configure(
        motor::graphics::msl_object_mtr_t ) noexcept override;
    virtual motor::graphics::result configure(
        motor::graphics::geometry_object_mtr_t ) noexcept override;
    virtual motor::graphics::result configure(
        motor::graphics::render_object_mtr_t ) noexcept override;
    virtual motor::graphics::result configure(
        motor::graphics::shader_object_mtr_t ) noexcept override;
    virtual motor::graphics::result configure(
        motor::graphics::image_object_mtr_t ) noexcept override;
    virtual motor::graphics::result configure(
        motor::graphics::framebuffer_object_mtr_t ) noexcept override;
    virtual motor::graphics::result configure(
        motor::graphics::state_object_mtr_t ) noexcept override;
    virtual motor::graphics::result configure(
        motor::graphics::array_object_mtr_t ) noexcept override;
    virtual motor::graphics::result configure(
        motor::graphics::streamout_object_mtr_t ) noexcept override;

    virtual motor::graphics::result release( motor::graphics::msl_object_mtr_t ) noexcept override;
    virtual motor::graphics::result release(
        motor::graphics::geometry_object_mtr_t ) noexcept override;
    virtual motor::graphics::result release(
        motor::graphics::render_object_mtr_t ) noexcept override;
    virtual motor::graphics::result release(
        motor::graphics::shader_object_mtr_t ) noexcept override;
    virtual motor::graphics::result release(
        motor::graphics::image_object_mtr_t ) noexcept override;
    virtual motor::graphics::result release(
        motor::graphics::framebuffer_object_mtr_t ) noexcept override;
    virtual motor::graphics::result release(
        motor::graphics::state_object_mtr_t ) noexcept override;
    virtual motor::graphics::result release(
        motor::graphics::array_object_mtr_t ) noexcept override;
    virtual motor::graphics::result release(
        motor::graphics::streamout_object_mtr_t ) noexcept override;

    virtual motor::graphics::result update(
        motor::graphics::geometry_object_mtr_t ) noexcept override;
    virtual motor::graphics::result update( motor::graphics::array_object_mtr_t ) noexcept override;
    virtual motor::graphics::result update(
        motor::graphics::streamout_object_mtr_t ) noexcept override;
    virtual motor::graphics::result update( motor::graphics::image_object_mtr_t ) noexcept override;

    virtual motor::graphics::result use(
        motor::graphics::framebuffer_object_mtr_t ) noexcept override;
    virtual motor::graphics::result use(
        motor::graphics::streamout_object_mtr_t ) noexcept override;
    virtual motor::graphics::result unuse(
        motor::graphics::gen4::backend::unuse_type const ) noexcept override;
    virtual motor::graphics::result push(
        motor::graphics::state_object_mtr_t, size_t const, bool_t const ) noexcept override;
    virtual motor::graphics::result pop(
        motor::graphics::gen4::backend::pop_type const ) noexcept override;

    virtual motor::graphics::result prepare_render( motor::graphics::render_object_mtr_t,
        motor::graphics::gen4::backend::render_detail_cref_t ) noexcept override;
    virtual motor::graphics::result prepare_render( motor::graphics::msl_object_mtr_t,
        motor::graphics::gen4::backend::render_detail_cref_t ) noexcept override;
    virtual motor::graphics::result render( motor::graphics::render_object_mtr_t,
        motor::graphics::gen4::backend::render_detail_cref_t ) noexcept override;
    virtual motor::graphics::result render( motor::graphics::msl_object_mtr_t,
        motor::graphics::gen4::backend::render_detail_cref_t ) noexcept override;

    virtual motor::graphics::result render(
        motor::graphics::gen4::backend::render_detail_cref_t ) noexcept override;

    virtual void_t render_begin( void_t ) noexcept override;
    virtual void_t render_end( void_t ) noexcept override;

    void_t commit_frame_snapshot( void_t ) noexcept override;
};
motor_typedef( es3_backend );
} // namespace gen4
} // namespace platform
} // namespace motor
