// SPDX-FileCopyrightText: 2023-2026 Alex Link
// SPDX-License-Identifier: MIT

#pragma once

#include "../../api.h"
#include "../../typedefs.h"
#include "../../result.h"

#include <motor/graphics/backend/gen4/backend.h>

#include <windows.h>

namespace motor::platform::egl
{
class MOTOR_PLATFORM_API egl_context
{
    motor_this_typedefs( egl_context );

  private:

    struct pimpl;
    pimpl * _impl = nullptr;

  public:

    egl_context( void_t ) noexcept = default;
    egl_context( this_cref_t ) = delete;
    this_ref_t operator=( this_cref_t ) = delete;
    ~egl_context( void_t ) noexcept;

    // Windows on one carrier share the EGL display, never their contexts or render state.
    motor::platform::result create_context(
        HWND const hwnd, this_t const * const sibling ) noexcept;
    motor::platform::result activate( void_t ) noexcept;
    motor::platform::result vsync( bool_t const enabled ) noexcept;
    motor::platform::result swap( void_t ) noexcept;
    motor::graphics::gen4::backend_ptr_t borrow_backend( void_t ) noexcept;
};
motor_typedef( egl_context );
} // namespace motor::platform::egl
