# SPDX-FileCopyrightText: 2023-2026 Alex Link
# SPDX-License-Identifier: MIT



set( SOURCES ${SOURCES}
    "api.h"
    "typedefs.h"
    "release.hpp"
    "global.h"
    "global.cpp"
    "manager.h"
    "manager.cpp"
    "variable.hpp"
    "node/node.h"
    "node/node.cpp"
    "node/node_disconnector.hpp"
    "node/slot_sheet_policies.hpp"

    "slot/islot.h"
    "slot/islot.cpp"
    "slot/input_slot.h"
    "slot/input_slot.cpp"
    "slot/output_slot.h"
    "slot/output_slot.cpp"
    "slot/sheet.hpp"
    "slot/port.hpp"
    "slot/other_slot.hpp"

    "variables/variable_set.hpp"
    "variables/vector_variables.hpp"
    "variables/trafo_variables.hpp"

    "kit/trafo3_composer.hpp"
    "kit/time_node.hpp"
    "kit/time_trafo_node.hpp"
    "kit/trigger_filter_node.hpp"
    "kit/update_sync_node.hpp"
    "kit/inout_node.hpp"
    )

motor_vs_src_dir( SOURCES )

add_library( ${cur_lib_name} ${MOTOR_LIBRARY_BUILD_TYPE} ${SOURCES} )
add_library( ${cur_alias_name} ALIAS ${cur_lib_name} )

target_link_libraries( ${cur_lib_name}
PUBLIC motor::core
)

###########################################################
# SECTION: Build Tree
###########################################################

#motor_export( ${cur_lib_name} )

###########################################################
# SECTION: Install
###########################################################

install_headers( "${SOURCES}" "include/${PROJECT_NAME}/${cur_lib_name}" )
install_library( ${cur_lib_name} ${PROJECT_NAME}-targets )
