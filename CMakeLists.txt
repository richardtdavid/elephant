cmake_minimum_required(VERSION 3.21)

project(elephant LANGUAGES C)

include(CTest)

set(CMAKE_C_STANDARD 17)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)

set(EPH_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${EPH_OUTPUT_DIRECTORY}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${EPH_OUTPUT_DIRECTORY}")
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${EPH_OUTPUT_DIRECTORY}")

# Multi-config generators otherwise add a configuration-specific subdirectory.
foreach(config Debug Release RelWithDebInfo MinSizeRel)
    string(TOUPPER "${config}" config_upper)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY_${config_upper} "${EPH_OUTPUT_DIRECTORY}")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY_${config_upper} "${EPH_OUTPUT_DIRECTORY}")
    set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY_${config_upper} "${EPH_OUTPUT_DIRECTORY}")
endforeach()

if(MSVC OR (CMAKE_C_COMPILER_ID MATCHES "Clang" AND CMAKE_C_SIMULATE_ID STREQUAL "MSVC"))
    add_compile_options(/W4)
else()
    add_compile_options(-Wall -Wextra -Wpedantic)
endif()

add_compile_definitions(
    $<$<CONFIG:Debug>:_DEBUG>
    $<$<NOT:$<CONFIG:Debug>>:EPHRELEASE>
)

find_package(Vulkan REQUIRED)

set(ENGINE_SOURCES
    engine/src/core/application.c
    engine/src/core/logger.c
    engine/src/renderer/renderer.c
)

if(WIN32)
    list(APPEND ENGINE_SOURCES engine/src/platform/platform_wind32.c)
    set(EPH_PLATFORM_DEFINITION VK_USE_PLATFORM_WIN32_KHR)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    list(APPEND ENGINE_SOURCES engine/src/platform/platform_linux.c)
    set(EPH_PLATFORM_DEFINITION VK_USE_PLATFORM_XCB_KHR)
    set(EPH_PLATFORM_FEATURE_DEFINITION _POSIX_C_SOURCE=200809L)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(XCB REQUIRED IMPORTED_TARGET xcb)
else()
    message(FATAL_ERROR "Elephant supports only Windows and Linux")
endif()

add_library(engine SHARED ${ENGINE_SOURCES})
set_target_properties(engine PROPERTIES C_VISIBILITY_PRESET hidden)
target_compile_definitions(
    engine
    PRIVATE EPHEXPORT ${EPH_PLATFORM_DEFINITION} ${EPH_PLATFORM_FEATURE_DEFINITION}
)
target_include_directories(engine PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/engine/src")
target_link_libraries(engine PUBLIC Vulkan::Vulkan)

if(WIN32)
    target_link_libraries(engine PRIVATE user32)
else()
    target_link_libraries(engine PRIVATE PkgConfig::XCB)
endif()

add_executable(testbed
    testbed/src/entry.c
    testbed/src/game.c
)
target_include_directories(testbed PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/testbed/src")
target_link_libraries(testbed PRIVATE engine)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set_target_properties(testbed PROPERTIES
        BUILD_WITH_INSTALL_RPATH ON
        INSTALL_RPATH "$ORIGIN"
    )
endif()

if(BUILD_TESTING)
    add_executable(application_lifecycle_test
        engine/src/core/application.c
        tests/application_lifecycle_test.c
    )
    target_compile_definitions(application_lifecycle_test PRIVATE EPH_STATIC)
    target_include_directories(
        application_lifecycle_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/engine/src"
    )
    target_link_libraries(application_lifecycle_test PRIVATE Vulkan::Headers)
    add_test(NAME application_lifecycle COMMAND application_lifecycle_test)
endif()
