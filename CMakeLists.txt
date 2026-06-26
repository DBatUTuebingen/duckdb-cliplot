cmake_minimum_required(VERSION 3.30...4.0)

# Set extension name here
set(TARGET_NAME cliplot)

set(EXTENSION_NAME ${TARGET_NAME}_extension)
set(LOADABLE_EXTENSION_NAME ${TARGET_NAME}_loadable_extension)

project(${TARGET_NAME})

# incplot-lib requires C++23
set(CMAKE_CXX_STANDARD "23" CACHE STRING "C++ standard to enforce")
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

include_directories(src/include)

set(EXTENSION_SOURCES src/cliplot_extension.cpp)

# Add incplot-lib as a subdirectory (before building the extension)
# Set options to build everything as static to avoid export issues
set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
set(incplot-lib_BUILD_SHARED_LIB OFF CACHE BOOL "" FORCE)  # Static linking for extension
set(incplot-lib_BUILD_DEMOS OFF CACHE BOOL "" FORCE)       # Don't build demos
set(incplot-lib_BUILD_TESTS OFF CACHE BOOL "" FORCE)       # Don't build tests
set(incplot-lib_STAGE_OUTPUTS OFF CACHE BOOL "" FORCE)     # Don't stage outputs

# incplot-lib dependency brotli fails with -Werror=vla because it uses VLAs
# We need to modify the flags before adding incplot-lib as a subdirectory
set(SAVED_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
set(SAVED_C_FLAGS "${CMAKE_C_FLAGS}")
set(SAVED_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
set(SAVED_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")

# Turn off VLA errors only for incplot-lib
string(REPLACE "-Werror=vla" "-Wno-error=vla" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
string(REPLACE "-Werror=vla" "-Wno-error=vla" CMAKE_C_FLAGS "${CMAKE_C_FLAGS}")
string(REPLACE "-Werror=vla" "-Wno-error=vla" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
string(REPLACE "-Werror=vla" "-Wno-error=vla" CMAKE_C_FLAGS_DEBUG "${CMAKE_C_FLAGS_DEBUG}")

add_subdirectory(incplot-lib)

# Restore original flags
set(CMAKE_CXX_FLAGS "${SAVED_CXX_FLAGS}")
set(CMAKE_C_FLAGS "${SAVED_C_FLAGS}")
set(CMAKE_CXX_FLAGS_DEBUG "${SAVED_CXX_FLAGS_DEBUG}")
set(CMAKE_C_FLAGS_DEBUG "${SAVED_C_FLAGS_DEBUG}")

# Remove libstdc++exp from incplot-lib libraries. It's no longer needed and
# not supported out of the box by the CI runner building our extension.
get_target_property(INCPLOT_LIB_LIBS incplot-lib LINK_LIBRARIES)
list(REMOVE_ITEM INCPLOT_LIB_LIBS stdc++exp)
set_target_properties(incplot-lib PROPERTIES LINK_LIBRARIES "${INCPLOT_LIB_LIBS}")

# Build extension targets
build_static_extension(${TARGET_NAME} ${EXTENSION_SOURCES})
build_loadable_extension(${TARGET_NAME} " " ${EXTENSION_SOURCES})

# Ensure incplot-lib is built before our extension
add_dependencies(${EXTENSION_NAME} incplot-lib)
add_dependencies(${LOADABLE_EXTENSION_NAME} incplot-lib)

# Set include directories for incplot-lib - must be after build_*_extension creates the targets
# This allows the extension source files to find incplot-lib headers and its transitive dependencies
# Use generator expressions to get incplot-lib's transitive include directories
target_include_directories(${EXTENSION_NAME} PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/incplot-lib/include
    $<TARGET_PROPERTY:incplot-lib,INTERFACE_INCLUDE_DIRECTORIES>
)
target_include_directories(${LOADABLE_EXTENSION_NAME} PRIVATE 
    ${CMAKE_CURRENT_SOURCE_DIR}/incplot-lib/include
    $<TARGET_PROPERTY:incplot-lib,INTERFACE_INCLUDE_DIRECTORIES>
)

# Link to incplot-lib target to automatically get ALL transitive dependencies
# Use plain signature to match build_static_extension
target_link_libraries(${EXTENSION_NAME} incplot-lib)
target_link_libraries(${LOADABLE_EXTENSION_NAME} incplot-lib)
