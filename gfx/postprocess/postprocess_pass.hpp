// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../typedefs.h"
#include <motor/graphics/frontend/gen4/frontend.hpp>

namespace motor::gfx::detail
{
// D3D11 converts the viewport's Y origin using the height of the currently bound target.
inline void_t render_postprocess_pass( motor::graphics::gen4::frontend_ptr_t const fe,
    motor::graphics::framebuffer_object_ptr_t const target,
    motor::graphics::state_object_mtr_t const state, motor::graphics::msl_object_mtr_t const shader,
    size_t const varset = 0 ) noexcept
{
    using backend_t = motor::graphics::gen4::backend_t;
    backend_t::render_detail_t detail;
    detail.varset = varset;

    fe->use( target );
    if( state ) fe->push( state );
    fe->render( shader, detail );
    if( state ) fe->pop( backend_t::pop_type::render_state );
    fe->unuse( backend_t::unuse_type::framebuffer );
}
} // namespace motor::gfx::detail
