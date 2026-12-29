# Zandex's UI library on Windows, Linux and macOS (README.md). Not part of the
# system's own build: configured by itself, or added by an app's project:
#
#   add_subdirectory(ilibcxx/host)
#   zandex_add_host_app(my-app src/main.cpp)
cmake_minimum_required(VERSION 3.24)
project(zandex_host LANGUAGES C CXX)

if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang" OR CMAKE_CXX_COMPILER_FRONTEND_VARIANT STREQUAL "MSVC")
    message(FATAL_ERROR "The UI library needs Clang: -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++")
endif()
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING "" FORCE)
endif()

set(ZANDEX_LIBRARY_DIR ${CMAKE_CURRENT_SOURCE_DIR}/..)
# This library is a submodule of a submodule of the system's repository, which
# has the fonts and icons.
set(ZANDEX_ASSETS_DIR ${CMAKE_CURRENT_SOURCE_DIR}/../../../../../assets CACHE PATH "Zandex's assets folder")
option(ZANDEX_SYSTEM_SDL "Use the SDL3 installed here rather than the pinned one" OFF)
option(ZANDEX_HOST_TESTS "Build the runtime's test" ${PROJECT_IS_TOP_LEVEL})

# ---- SDL -------------------------------------------------------------------------

if(ZANDEX_SYSTEM_SDL)
    find_package(SDL3 3.4 REQUIRED CONFIG)
else()
    include(FetchContent)
    set(SDL_SHARED OFF CACHE BOOL "" FORCE)
    set(SDL_STATIC ON CACHE BOOL "" FORCE)
    set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
    set(SDL_AUDIO ON CACHE BOOL "" FORCE)
    foreach(part CAMERA GPU HAPTIC HIDAPI JOYSTICK SENSOR POWER)
        set(SDL_${part} OFF CACHE BOOL "" FORCE)
    endforeach()
    FetchContent_Declare(SDL3
        URL https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz
        URL_HASH SHA256=60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427
        EXCLUDE_FROM_ALL)
    FetchContent_MakeAvailable(SDL3)
endif()

# ---- the runtime -------------------------------------------------------------------

add_library(zandex_runtime STATIC
    src/audio.cpp
    src/files_posix.cpp
    src/files_windows.cpp
    src/kernel.cpp
    src/main.cpp
    src/paths.cpp
    src/processes.cpp
    src/processes_posix.cpp
    src/processes_windows.cpp
    src/settings.cpp
    src/sockets.cpp
    src/windows.cpp)
target_compile_features(zandex_runtime PRIVATE cxx_std_20)
target_compile_definitions(zandex_runtime PRIVATE ZANDEX_HOST=1)
if(WIN32)
    target_compile_definitions(zandex_runtime PRIVATE _CRT_SECURE_NO_WARNINGS _CRT_NONSTDC_NO_WARNINGS)
endif()
target_compile_options(zandex_runtime PRIVATE -Wall -Wextra -fno-exceptions -fno-rtti -Uunix)
# libinstant's <syscall.hpp> and <instantos/...>, after the host's own headers.
target_compile_options(zandex_runtime PRIVATE "SHELL:-idirafter \"${ZANDEX_LIBRARY_DIR}/include\"")
target_link_libraries(zandex_runtime PUBLIC SDL3::SDL3)
if(WIN32)
    target_link_libraries(zandex_runtime PRIVATE ws2_32)
endif()

# ---- the UI library, and what every app is compiled with ---------------------------

# libinstant's headers alone: the host's C and C++ libraries stay out, as on
# Zandex, so a source means the same on both.
add_library(zandex_app_options INTERFACE)
target_compile_features(zandex_app_options INTERFACE cxx_std_23)
target_compile_definitions(zandex_app_options INTERFACE ZANDEX_HOST=1)
target_compile_options(zandex_app_options INTERFACE
    -ffreestanding -nostdlibinc -nostdinc++ -fno-exceptions -fno-rtti -fno-threadsafe-statics
    -Wno-deprecated-register
    -Uunix)     # Linux compilers define it; <timezone.hpp> has parameters named so
if(NOT CMAKE_SYSTEM_PROCESSOR MATCHES "^(x86_64|AMD64|amd64|i.86)$" OR CMAKE_OSX_ARCHITECTURES MATCHES "arm64")
    target_include_directories(zandex_app_options INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/arm)
endif()
target_include_directories(zandex_app_options INTERFACE
    ${ZANDEX_LIBRARY_DIR}/include ${ZANDEX_LIBRARY_DIR}/extras/include)

file(GLOB ZANDEX_UI_SOURCES CONFIGURE_DEPENDS ${ZANDEX_LIBRARY_DIR}/src/ui/*.cpp)
add_library(zandex_ui STATIC ${ZANDEX_UI_SOURCES} ${ZANDEX_LIBRARY_DIR}/src/svg_renderer.cpp src/support.cpp)
target_link_libraries(zandex_ui PUBLIC zandex_app_options zandex_runtime)

# ---- /System, beside the programs --------------------------------------------------

set(ZANDEX_HOST_BIN ${CMAKE_BINARY_DIR}/bin CACHE PATH "Where the programs and System/ go")

# The theme files are the library's compiled-in copies (as in the system's
# build): the text between the first line, R"tag(, and the last, )tag".
foreach(theme Zandex Aster)
    string(TOLOWER ${theme} tag)
    set(source ${ZANDEX_LIBRARY_DIR}/src/ui/theme_${tag}.inc)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS ${source})
    file(READ ${source} text)
    string(FIND "${text}" "\n" first)
    string(FIND "${text}" ")${tag}\"" last REVERSE)
    math(EXPR first "${first} + 1")
    math(EXPR length "${last} - ${first}")
    string(SUBSTRING "${text}" ${first} ${length} text)
    file(CONFIGURE OUTPUT ${ZANDEX_HOST_BIN}/System/Themes/${theme}.json CONTENT "${text}" @ONLY)
endforeach()

if(NOT EXISTS ${ZANDEX_ASSETS_DIR}/fonts/Inter-Regular.ttf)
    message(FATAL_ERROR "No fonts in ${ZANDEX_ASSETS_DIR}: set ZANDEX_ASSETS_DIR to the assets folder of the Zandex repository")
endif()
set(asset_copies "")
foreach(folder fonts icons images backgrounds)
    list(APPEND asset_copies COMMAND ${CMAKE_COMMAND} -E copy_directory_if_different
        ${ZANDEX_ASSETS_DIR}/${folder} ${ZANDEX_HOST_BIN}/System/Assets/${folder})
endforeach()
add_custom_target(zandex_system ALL ${asset_copies} COMMENT "Copying fonts, icons and images to System/" VERBATIM)

# zandex_add_host_app(NAME SOURCES... [BUNDLE FOLDER MANIFEST ICON]): an app of
# Zandex's as a program of this system, in ZANDEX_HOST_BIN. With BUNDLE other
# apps find it, as /Apps/FOLDER: its app.json, whose "launch" has to be
# NAME.app, and its icon, one of the assets' by name.
function(zandex_add_host_app name)
    cmake_parse_arguments(PARSE_ARGV 1 app "" "" "BUNDLE")
    if(app_BUNDLE)
        list(GET app_BUNDLE 0 folder)
        list(GET app_BUNDLE 1 manifest)
        list(GET app_BUNDLE 2 icon)
        configure_file(${manifest} ${ZANDEX_HOST_BIN}/Apps/${folder}/app.json COPYONLY)
        configure_file(${ZANDEX_ASSETS_DIR}/icons/${icon}.svg ${ZANDEX_HOST_BIN}/Apps/${folder}/${name}.svg COPYONLY)
    endif()
    add_executable(${name} ${app_UNPARSED_ARGUMENTS})
    target_link_libraries(${name} PRIVATE zandex_ui)
    target_compile_options(${name} PRIVATE
        "SHELL:-include \"${CMAKE_CURRENT_FUNCTION_LIST_DIR}/src/app_main.hpp\"")
    set_target_properties(${name} PROPERTIES
        WIN32_EXECUTABLE TRUE
        RUNTIME_OUTPUT_DIRECTORY ${ZANDEX_HOST_BIN})
    add_dependencies(${name} zandex_system)
endfunction()

# ---- the test ------------------------------------------------------------------------

if(ZANDEX_HOST_TESTS)
    enable_testing()
    zandex_add_host_app(runtime-test tests/runtime_test.cpp)
    set_target_properties(runtime-test PROPERTIES WIN32_EXECUTABLE FALSE)
    add_test(NAME runtime COMMAND runtime-test)
    set_tests_properties(runtime PROPERTIES TIMEOUT 60
        ENVIRONMENT "SDL_VIDEO_DRIVER=dummy;SDL_AUDIO_DRIVER=dummy;SDL_RENDER_DRIVER=software;ZANDEX_SCALE=1;ZANDEX_DATA=${CMAKE_CURRENT_BINARY_DIR}/test-data")
    file(REMOVE_RECURSE ${CMAKE_CURRENT_BINARY_DIR}/test-data)
    file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/test-data)
endif()
