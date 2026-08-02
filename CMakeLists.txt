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

find_program(
    EPH_GLSLC_EXECUTABLE
    NAMES glslc glslc.exe
    HINTS "$ENV{VULKAN_SDK}/Bin" "$ENV{VULKAN_SDK}/bin"
    DOC "Path to the glslc shader compiler"
)
if(NOT EPH_GLSLC_EXECUTABLE)
    message(FATAL_ERROR
        "glslc was not found. Install it or set EPH_GLSLC_EXECUTABLE to its path."
    )
endif()

string(TOLOWER "${EPH_GLSLC_EXECUTABLE}" EPH_GLSLC_EXECUTABLE_LOWER)
if(CMAKE_HOST_SYSTEM_NAME STREQUAL "Linux" AND EPH_GLSLC_EXECUTABLE_LOWER MATCHES "\\.exe$")
    find_program(EPH_WSLPATH_EXECUTABLE NAMES wslpath)
    if(NOT EPH_WSLPATH_EXECUTABLE)
        message(FATAL_ERROR "A Windows glslc executable under Linux requires wslpath.")
    endif()
    set(EPH_GLSLC_USES_WINDOWS_PATHS TRUE)
endif()

set(EPH_SHADER_SOURCE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/engine/src/renderer/shaders")
set(EPH_GENERATED_SHADER_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/generated/renderer")
set(EPH_GENERATED_SHADERS)
foreach(shader vertex_color.vert vertex_color.frag)
    set(shader_source "${EPH_SHADER_SOURCE_DIRECTORY}/${shader}")
    set(shader_output "${EPH_GENERATED_SHADER_DIRECTORY}/${shader}.inc")
    set(shader_source_argument "${shader_source}")
    set(shader_output_argument "${shader_output}")
    if(EPH_GLSLC_USES_WINDOWS_PATHS)
        execute_process(
            COMMAND "${EPH_WSLPATH_EXECUTABLE}" -w "${shader_source}"
            OUTPUT_VARIABLE shader_source_argument
            OUTPUT_STRIP_TRAILING_WHITESPACE
            COMMAND_ERROR_IS_FATAL ANY
        )
        execute_process(
            COMMAND "${EPH_WSLPATH_EXECUTABLE}" -w "${shader_output}"
            OUTPUT_VARIABLE shader_output_argument
            OUTPUT_STRIP_TRAILING_WHITESPACE
            COMMAND_ERROR_IS_FATAL ANY
        )
    endif()
    add_custom_command(
        OUTPUT "${shader_output}"
        COMMAND "${CMAKE_COMMAND}" -E make_directory "${EPH_GENERATED_SHADER_DIRECTORY}"
        COMMAND "${EPH_GLSLC_EXECUTABLE}" -mfmt=num -o "${shader_output_argument}" "${shader_source_argument}"
        DEPENDS "${shader_source}"
        COMMENT "Compiling ${shader} to embedded SPIR-V"
        VERBATIM
    )
    list(APPEND EPH_GENERATED_SHADERS "${shader_output}")
endforeach()
set_source_files_properties(${EPH_GENERATED_SHADERS} PROPERTIES GENERATED TRUE)
add_custom_target(builtin_shaders_generated DEPENDS ${EPH_GENERATED_SHADERS})
set_source_files_properties(
    engine/src/renderer/builtin_shaders.c
    PROPERTIES OBJECT_DEPENDS "${EPH_GENERATED_SHADERS}"
)

set(EPH_ASSET_OUTPUT_DIRECTORY "${EPH_OUTPUT_DIRECTORY}/assets/textures")
file(MAKE_DIRECTORY "${EPH_ASSET_OUTPUT_DIRECTORY}")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/textures/checker.png"
    "${EPH_ASSET_OUTPUT_DIRECTORY}/checker.png"
    COPYONLY
)
set(EPH_MODEL_OUTPUT_DIRECTORY "${EPH_OUTPUT_DIRECTORY}/assets/models")
file(MAKE_DIRECTORY "${EPH_MODEL_OUTPUT_DIRECTORY}")
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/models/textured_cube.gltf"
    "${EPH_MODEL_OUTPUT_DIRECTORY}/textured_cube.gltf"
    COPYONLY
)
configure_file(
    "${CMAKE_CURRENT_SOURCE_DIR}/assets/textures/checker.png"
    "${EPH_MODEL_OUTPUT_DIRECTORY}/checker.png"
    COPYONLY
)

set(ENGINE_SOURCES
    engine/src/core/application.c
    engine/src/core/input.c
    engine/src/core/logger.c
    engine/src/platform/platform_path.c
    engine/src/renderer/builtin_shaders.c
    engine/src/renderer/renderer.c
    engine/src/renderer/vulkan_buffer.c
    engine/src/renderer/vulkan_image.c
    engine/src/renderer/vulkan_material.c
    engine/src/renderer/vulkan_mesh.c
    engine/src/renderer/vulkan_texture.c
    engine/src/resources/cgltf_impl.c
    engine/src/resources/gltf_asset.c
    engine/src/resources/image_asset.c
    engine/src/resources/mesh_asset.c
    engine/src/resources/resource_file.c
    engine/src/resources/stb_image_impl.c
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
add_dependencies(engine builtin_shaders_generated)
set_target_properties(engine PROPERTIES C_VISIBILITY_PRESET hidden)
target_compile_definitions(
    engine
    PRIVATE EPHEXPORT ${EPH_PLATFORM_DEFINITION} ${EPH_PLATFORM_FEATURE_DEFINITION}
)
target_include_directories(
    engine
    PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/engine/src"
    PRIVATE "${EPH_GENERATED_SHADER_DIRECTORY}"
)
target_include_directories(
    engine
    SYSTEM PRIVATE
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cgltf"
        "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb"
)
target_link_libraries(engine PUBLIC Vulkan::Vulkan)

if(WIN32)
    target_link_libraries(engine PRIVATE user32)
else()
    target_link_libraries(engine PRIVATE PkgConfig::XCB m)
endif()

add_executable(testbed
    testbed/src/entry.c
    testbed/src/game.c
)
target_include_directories(testbed PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/testbed/src")
target_link_libraries(testbed PRIVATE engine)
if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    target_link_libraries(testbed PRIVATE m)
endif()

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    set_target_properties(testbed PROPERTIES
        BUILD_WITH_INSTALL_RPATH ON
        INSTALL_RPATH "$ORIGIN"
    )
endif()

if(BUILD_TESTING)
    add_executable(application_lifecycle_test
        engine/src/core/application.c
        engine/src/core/input.c
        tests/application_lifecycle_test.c
    )
    target_compile_definitions(application_lifecycle_test PRIVATE EPH_STATIC)
    target_include_directories(
        application_lifecycle_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/engine/src"
    )
    target_link_libraries(application_lifecycle_test PRIVATE Vulkan::Headers)
    add_test(NAME application_lifecycle COMMAND application_lifecycle_test)

    add_executable(input_test
        engine/src/core/input.c
        tests/input_test.c
    )
    target_compile_definitions(input_test PRIVATE EPH_STATIC)
    target_include_directories(input_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/engine/src")
    add_test(NAME input_state COMMAND input_test)

    add_executable(vulkan_texture_test
        engine/src/renderer/vulkan_texture.c
        engine/src/renderer/vulkan_image.c
        engine/src/renderer/vulkan_buffer.c
        tests/vulkan_texture_test.c
    )
    target_compile_definitions(vulkan_texture_test PRIVATE EPH_STATIC)
    target_include_directories(
        vulkan_texture_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/engine/src"
    )
    target_link_libraries(vulkan_texture_test PRIVATE Vulkan::Headers)
    add_test(NAME vulkan_texture COMMAND vulkan_texture_test)

    add_executable(vulkan_resources_test
        engine/src/renderer/vulkan_material.c
        engine/src/renderer/vulkan_mesh.c
        tests/vulkan_resources_test.c
    )
    target_compile_definitions(vulkan_resources_test PRIVATE EPH_STATIC)
    target_include_directories(
        vulkan_resources_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/engine/src"
    )
    target_link_libraries(vulkan_resources_test PRIVATE Vulkan::Headers)
    add_test(NAME vulkan_resources COMMAND vulkan_resources_test)

    add_executable(image_asset_test
        engine/src/platform/platform_path.c
        engine/src/resources/image_asset.c
        engine/src/resources/resource_file.c
        engine/src/resources/stb_image_impl.c
        tests/image_asset_test.c
    )
    target_compile_definitions(
        image_asset_test
        PRIVATE EPH_STATIC ${EPH_PLATFORM_FEATURE_DEFINITION}
    )
    target_include_directories(
        image_asset_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/engine/src"
    )
    target_include_directories(
        image_asset_test
        SYSTEM PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb"
    )
    target_link_libraries(image_asset_test PRIVATE Vulkan::Headers)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(image_asset_test PRIVATE m)
    endif()
    add_test(NAME image_asset COMMAND image_asset_test)
    set_tests_properties(image_asset PROPERTIES WORKING_DIRECTORY "${CMAKE_BINARY_DIR}")

    add_executable(gltf_asset_test
        engine/src/platform/platform_path.c
        engine/src/resources/cgltf_impl.c
        engine/src/resources/gltf_asset.c
        engine/src/resources/image_asset.c
        engine/src/resources/mesh_asset.c
        engine/src/resources/resource_file.c
        engine/src/resources/stb_image_impl.c
        tests/gltf_asset_test.c
    )
    target_compile_definitions(
        gltf_asset_test
        PRIVATE EPH_STATIC ${EPH_PLATFORM_FEATURE_DEFINITION}
    )
    target_include_directories(
        gltf_asset_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/engine/src"
    )
    target_include_directories(
        gltf_asset_test
        SYSTEM PRIVATE
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/cgltf"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb"
    )
    target_link_libraries(gltf_asset_test PRIVATE Vulkan::Headers)
    if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
        target_link_libraries(gltf_asset_test PRIVATE m)
    endif()
    add_test(NAME gltf_asset COMMAND gltf_asset_test)

    add_executable(resource_api_link_test tests/resource_api_link_test.c)
    target_include_directories(
        resource_api_link_test
        PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/engine/src"
    )
    target_link_libraries(resource_api_link_test PRIVATE engine)
    add_test(NAME resource_api_link COMMAND resource_api_link_test)
endif()
