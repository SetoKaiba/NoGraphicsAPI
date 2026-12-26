cmake_minimum_required(VERSION 3.24)

project(NoGraphicsAPI VERSION 0.1.0 LANGUAGES CXX)

if(MINGW)
    message(FATAL_ERROR "NoGraphicsAPI does not support MinGW")
endif()
if(NOT EMSCRIPTEN AND NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "NoGraphicsAPI requires a 64-bit target")
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

option(NOGRAPHICSAPI_USE_WEBGPU "Use WebGPU backend (Dawn Native on macOS, Dawn Wire on Emscripten)" OFF)
if(EMSCRIPTEN)
    set(NOGRAPHICSAPI_USE_WEBGPU ON CACHE BOOL "Use WebGPU backend on Emscripten" FORCE)
endif()

option(NOGRAPHICSAPI_BUILD_EXAMPLES "Build NoGraphicsAPI examples" OFF)
option(NOGRAPHICSAPI_BUILD_TESTS "Build NoGraphicsAPI tests" OFF)

# CMake adds /EHsc to MSVC's default flags. Remove it before adding the explicit
# no-exceptions mode below so cl.exe does not report an option-override warning.
if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
    string(REPLACE "/EHsc" "" CMAKE_CXX_FLAGS "${CMAKE_CXX_FLAGS}")
endif()

function(NoGraphicsAPI_disable_exceptions target)
    if(MSVC OR CMAKE_CXX_SIMULATE_ID STREQUAL "MSVC")
        target_compile_options(${target} PRIVATE /EHs-c- /GR-)
        target_compile_definitions(${target} PRIVATE _HAS_EXCEPTIONS=0)
    elseif(CMAKE_CXX_COMPILER_ID MATCHES "Clang|GNU")
        target_compile_options(${target} PRIVATE -fno-exceptions -fno-rtti)
    endif()
endfunction()

if(NOGRAPHICSAPI_USE_WEBGPU)
    set(NoGraphicsAPI_backend_source src/NoGraphicsAPIWebGPU.cpp)
    message(STATUS "Using WebGPU backend (Dawn)")
elseif(APPLE)
    if(NOT CMAKE_OSX_DEPLOYMENT_TARGET)
        set(CMAKE_OSX_DEPLOYMENT_TARGET "26.0")
    elseif(CMAKE_OSX_DEPLOYMENT_TARGET VERSION_LESS "26.0")
        message(FATAL_ERROR "The Metal backend requires macOS or iOS 26 or newer")
    endif()
    enable_language(OBJCXX)
    set(CMAKE_OBJCXX_STANDARD 20)
    set(CMAKE_OBJCXX_STANDARD_REQUIRED ON)
    set(NoGraphicsAPI_backend_source src/NoGraphicsAPIMetal.mm)
    message(STATUS "Using Metal 4")
else()
    find_package(Vulkan 1.4.357 REQUIRED)
    set(NoGraphicsAPI_backend_source src/NoGraphicsAPI.cpp)
    message(STATUS "Using Vulkan ${Vulkan_VERSION}: ${Vulkan_LIBRARY}")
    message(STATUS "Using Vulkan headers: ${Vulkan_INCLUDE_DIR}")
endif()

add_library(NoGraphicsAPI STATIC
    include/NoGraphicsAPI/types.h
    include/NoGraphicsAPI/span.hpp
    include/NoGraphicsAPI/traits.hpp
    include/NoGraphicsAPI/bit.hpp
    include/NoGraphicsAPI/NoGraphicsAPI.hpp
    ${NoGraphicsAPI_backend_source}
)
add_library(NoGraphicsAPI::NoGraphicsAPI ALIAS NoGraphicsAPI)
set_target_properties(NoGraphicsAPI PROPERTIES EXPORT_NAME NoGraphicsAPI)

target_compile_features(NoGraphicsAPI PUBLIC cxx_std_20)
target_include_directories(NoGraphicsAPI PUBLIC
    $<BUILD_INTERFACE:${PROJECT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>
)
if(NOGRAPHICSAPI_USE_WEBGPU)
    target_compile_definitions(NoGraphicsAPI PUBLIC NOGRAPHICSAPI_WEBGPU)
    if(EMSCRIPTEN)
        set(DAWN_DIR "/Volumes/Acer/GFX_Engine/third_party/dawn" CACHE PATH "Path to Dawn repository")
        set(EMDAWNWEBGPU_PORT "${DAWN_DIR}/cmake-build-wasm-release/emdawnwebgpu_pkg/emdawnwebgpu.port.py"
            CACHE FILEPATH "Path to emdawnwebgpu Emscripten port")
        target_compile_options(NoGraphicsAPI PUBLIC "--use-port=${EMDAWNWEBGPU_PORT}")
        target_link_options(NoGraphicsAPI PUBLIC
            "--use-port=${EMDAWNWEBGPU_PORT}"
            "-sUSE_WEBGPU=0"
            "-sDISABLE_EXCEPTION_THROWING=0"
            "-sALLOW_MEMORY_GROWTH=1"
            "-sEXPORTED_RUNTIME_METHODS=ccall,cwrap,UTF8ToString"
        )
    elseif(APPLE)
        set(DAWN_DIR "/Volumes/Acer/GFX_Engine/third_party/dawn" CACHE PATH "Path to Dawn repository")
        set(DAWN_MAC_BUILD "${DAWN_DIR}/cmake-build-mac-release")
        set(DAWN_NATIVE_LIB "${DAWN_MAC_BUILD}/src/dawn/native/libwebgpu_dawn.a")
        target_include_directories(NoGraphicsAPI PUBLIC
            ${DAWN_DIR}/include
            ${DAWN_MAC_BUILD}/gen/include
        )
        target_link_libraries(NoGraphicsAPI PUBLIC
            ${DAWN_NATIVE_LIB}
            "-framework Metal"
            "-framework Foundation"
            "-framework QuartzCore"
            "-framework CoreGraphics"
            "-framework IOKit"
            "-framework IOSurface"
        )
    endif()
elseif(APPLE)
    target_link_libraries(NoGraphicsAPI PRIVATE "-framework Metal" "-framework Foundation" "-framework QuartzCore" "-framework CoreGraphics")
    target_compile_options(NoGraphicsAPI PRIVATE -fno-objc-arc)
else()
    target_link_libraries(NoGraphicsAPI PUBLIC Vulkan::Headers PRIVATE Vulkan::Vulkan)
endif()
NoGraphicsAPI_disable_exceptions(NoGraphicsAPI)

if(MSVC)
    target_compile_options(NoGraphicsAPI PRIVATE /W4 /permissive-)
else()
    target_compile_options(NoGraphicsAPI PRIVATE
        -Wall
        -Wextra
        -Wpedantic
        -Wconversion
        -Wshadow
        -Wno-missing-field-initializers
    )
endif()

if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_compile_options(NoGraphicsAPI PRIVATE -Wno-missing-field-initializers)
endif()

add_subdirectory(utility)
include(cmake/NoGraphicsAPIShaders.cmake)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux" AND (NOGRAPHICSAPI_BUILD_EXAMPLES OR NOGRAPHICSAPI_BUILD_TESTS))
    include(cmake/NoGraphicsAPILinuxWindow.cmake)
endif()

if(NOGRAPHICSAPI_BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

if(NOGRAPHICSAPI_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

install(TARGETS
        NoGraphicsAPI
    EXPORT NoGraphicsAPITargets
    ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
    LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR}
    INCLUDES DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)
install(DIRECTORY include/NoGraphicsAPI
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}
)

configure_package_config_file(
    cmake/NoGraphicsAPIConfig.cmake.in
    ${CMAKE_CURRENT_BINARY_DIR}/NoGraphicsAPIConfig.cmake
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NoGraphicsAPI
)
write_basic_package_version_file(
    ${CMAKE_CURRENT_BINARY_DIR}/NoGraphicsAPIConfigVersion.cmake
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion
)

install(EXPORT NoGraphicsAPITargets
    FILE NoGraphicsAPITargets.cmake
    NAMESPACE NoGraphicsAPI::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NoGraphicsAPI
)
install(FILES
        ${CMAKE_CURRENT_BINARY_DIR}/NoGraphicsAPIConfig.cmake
        ${CMAKE_CURRENT_BINARY_DIR}/NoGraphicsAPIConfigVersion.cmake
        cmake/NoGraphicsAPIShaders.cmake
        tools/compile_shader.py
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/NoGraphicsAPI
)
install(FILES
        LICENSE
        THIRD_PARTY_NOTICES.md
        examples/cube/LICENSE-Apache-2.0.txt
    DESTINATION ${CMAKE_INSTALL_DOCDIR}
)

if(CMAKE_GENERATOR MATCHES "^Visual Studio" AND NOGRAPHICSAPI_BUILD_EXAMPLES)
    cmake_path(GET Vulkan_INCLUDE_DIR PARENT_PATH vulkan_sdk_dir)
    foreach(example_target IN ITEMS
            example_triangle
            example_cube
            example_deferred_renderer)
        get_target_property(example_binary_dir ${example_target} BINARY_DIR)
        set_target_properties(${example_target} PROPERTIES
            VS_DEBUGGER_WORKING_DIRECTORY "${example_binary_dir}"
            VS_DEBUGGER_ENVIRONMENT
                "VK_LAYER_PATH=${vulkan_sdk_dir}/Bin\nVK_LOADER_LAYERS_DISABLE=~implicit~")
    endforeach()

    set_property(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}
        PROPERTY VS_STARTUP_PROJECT example_triangle)
endif()
