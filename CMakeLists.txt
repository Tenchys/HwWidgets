cmake_minimum_required(VERSION 3.25)
set(CMAKE_MSVC_DEBUG_INFORMATION_FORMAT "Embedded")
project(HwWidgets VERSION 2.0.2 LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "HwWidgets requires 64-bit Windows.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

set(HW_ADLX_SDK "${CMAKE_CURRENT_SOURCE_DIR}/dependencies/adlx/SDK" CACHE PATH "AMD ADLX SDK directory")

add_library(HwWidgetsCore STATIC
    src/core/metrics.cpp
    src/core/sensors.cpp
    src/core/adlx_provider.cpp
    src/core/other_gpu_providers.cpp
    src/core/settings.cpp
    src/core/monitor.cpp
    src/core/file_log.cpp
    src/core/frames.cpp
    src/core/game_detection.cpp
    src/core/pawnio_provider.cpp
)
target_include_directories(HwWidgetsCore PUBLIC src)
target_include_directories(HwWidgetsCore SYSTEM PRIVATE third_party/nlohmann third_party/igcl)
target_link_libraries(HwWidgetsCore PUBLIC shell32 ole32 advapi32 user32)
target_compile_definitions(HwWidgetsCore PUBLIC UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
if(EXISTS "${HW_ADLX_SDK}/Include/ADLX.h")
    target_include_directories(HwWidgetsCore SYSTEM PRIVATE "${HW_ADLX_SDK}/Include")
    target_compile_definitions(HwWidgetsCore PRIVATE HW_HAS_ADLX=1)
else()
    message(STATUS "AMD ADLX headers unavailable; AMD GPU provider disabled in this build.")
endif()

add_executable(HwWidgetsProbe src/probe/main.cpp)
target_link_libraries(HwWidgetsProbe PRIVATE HwWidgetsCore)

function(copy_pawnio_modules target)
    add_custom_command(TARGET ${target} POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:${target}>/modules"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/pawnio-modules/AMDFamily17.bin"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/pawnio-modules/IntelMSR.bin"
            "${CMAKE_CURRENT_SOURCE_DIR}/third_party/pawnio-modules/COPYING"
            "$<TARGET_FILE_DIR:${target}>/modules"
    )
endfunction()
copy_pawnio_modules(HwWidgetsProbe)

add_executable(HwWidgets WIN32 src/app/main.cpp src/app/canvas.cpp src/app/icons.cpp src/app/app.manifest src/app/resources.rc)
target_link_libraries(HwWidgets PRIVATE HwWidgetsCore d2d1 dwrite dwmapi comctl32 windowscodecs)
copy_pawnio_modules(HwWidgets)
add_custom_command(TARGET HwWidgets POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_CURRENT_SOURCE_DIR}/installer/install-pawnio.ps1" "$<TARGET_FILE_DIR:HwWidgets>"
)

enable_testing()
add_executable(HwWidgetsTests tests/core_tests.cpp)
target_link_libraries(HwWidgetsTests PRIVATE HwWidgetsCore)
add_test(NAME HwWidgetsCore COMMAND HwWidgetsTests)

if(MSVC)
    foreach(target HwWidgetsCore HwWidgetsProbe HwWidgetsTests HwWidgets)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive- /EHsc)
    endforeach()
endif()

