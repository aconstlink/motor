# SPDX-FileCopyrightText: 2023-2026 Alex Link
# SPDX-License-Identifier: MIT

set( sources
    api.h
    typedefs.h
    types.hpp
    dummy.cpp

    audio_analysis.h
    audio_analysis.cpp

    scene/iscene.h
    scene/dummy_scene.hpp
    scene/simple_gltf_scene.hpp
    scene/stalled_scene.hpp
    scene/scene_manager.h
    scene/scene_manager.cpp

    the_app/the_app.h
    the_app/the_app.cpp
    the_app/on_audio.cpp
    the_app/on_tool.cpp
    )

motor_vs_src_dir( sources )

add_library( ${cur_lib_name} ${MOTOR_LIBRARY_BUILD_TYPE} ${sources} )
add_library( ${cur_alias_name} ALIAS ${cur_lib_name} )

target_compile_definitions( ${cur_lib_name} PRIVATE DATAPATH="." )

target_link_libraries( ${cur_lib_name}
    PUBLIC motor::application
    PUBLIC motor::platform
    PUBLIC motor::audio
    PUBLIC motor::concurrent
    PUBLIC motor::io
    PUBLIC motor::property
    PUBLIC motor::graphics
    PUBLIC motor::gfx
    PUBLIC motor::scene
    PUBLIC motor::format
    PUBLIC motor::tool
    )

install_headers( "${sources}" "include/${PROJECT_NAME}/${cur_lib_name}" )
install_library( ${cur_lib_name} ${PROJECT_NAME}-targets )
