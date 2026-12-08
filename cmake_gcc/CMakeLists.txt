
# Define minimal required version of CMake.
cmake_minimum_required(VERSION "3.25")

# Project definition
project(
    bt_soc_thermometer
    VERSION 1.0
    LANGUAGES C CXX ASM
)

# Project directories
set(PROJECT_ROOT "${CMAKE_CURRENT_SOURCE_DIR}/..")
set(AUTOGEN_DIR "${PROJECT_ROOT}/autogen")

# Include the definition of the SLC project
include(bt_soc_thermometer.cmake)

# Main executable
add_executable(bt_soc_thermometer
    "${PROJECT_ROOT}/app_ml.cpp"
)

# Include project directories
target_include_directories(bt_soc_thermometer PUBLIC
    "${PROJECT_ROOT}"
    "${AUTOGEN_DIR}"
)

# Compile definitions
target_compile_definitions(bt_soc_thermometer PUBLIC
)

# Compile options
target_compile_options(bt_soc_thermometer PUBLIC
)

# Link with Silicon Labs SLC project
target_link_libraries(bt_soc_thermometer PRIVATE
    slc
)

# Include managed project content if available
include(bt_soc_thermometer_project.cmake OPTIONAL RESULT_VARIABLE managed_project)

if(managed_project)
    message(STATUS "Using managed project content from ${managed_project}")
endif()

# Use C++ linker to include the C++ runtime.
set_target_properties(bt_soc_thermometer PROPERTIES
    LINKER_LANGUAGE CXX
)

# Create .bin, .hex and .s37 artifacts after building.
add_custom_command(TARGET bt_soc_thermometer
    POST_BUILD
    COMMAND ${CMAKE_OBJCOPY} ${OBJCOPY_SREC_CMD}
        "$<TARGET_FILE:bt_soc_thermometer>"
        "$<TARGET_FILE_DIR:bt_soc_thermometer>/$<TARGET_FILE_BASE_NAME:bt_soc_thermometer>.s37"

    COMMAND ${CMAKE_OBJCOPY} ${OBJCOPY_IHEX_CMD}
        "$<TARGET_FILE:bt_soc_thermometer>"
        "$<TARGET_FILE_DIR:bt_soc_thermometer>/$<TARGET_FILE_BASE_NAME:bt_soc_thermometer>.hex"

    COMMAND ${CMAKE_OBJCOPY} ${OBJCOPY_BIN_CMD}
        "$<TARGET_FILE:bt_soc_thermometer>"
        "$<TARGET_FILE_DIR:bt_soc_thermometer>/$<TARGET_FILE_BASE_NAME:bt_soc_thermometer>.bin"
)

# Run post-build pipeline.
if(post_build_command)
    add_custom_command(TARGET bt_soc_thermometer
        POST_BUILD
        WORKING_DIRECTORY "${CMAKE_CURRENT_LIST_DIR}/.."
        COMMAND ${post_build_command}
    )
endif()
