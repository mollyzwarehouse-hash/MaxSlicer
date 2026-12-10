cmake_minimum_required(VERSION 3.24)
project(MaxSliceNative VERSION 2.0.3 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(WIN32)
    include(FetchContent)
    set(FETCHCONTENT_QUIET OFF)
    set(BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(BUILD_TESTS OFF CACHE BOOL "" FORCE)
    set(tinyxml2_BUILD_TESTING OFF CACHE BOOL "" FORCE)
    set(tinyxml2_INSTALL_PKGCONFIG OFF CACHE BOOL "" FORCE)
    set(INSTALL_PROJECT OFF CACHE BOOL "" FORCE)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(miniz
        GIT_REPOSITORY https://github.com/richgel999/miniz.git
        GIT_TAG 3.1.2
        GIT_SHALLOW TRUE)
    FetchContent_Declare(tinyxml2
        GIT_REPOSITORY https://github.com/leethomason/tinyxml2.git
        GIT_TAG 11.0.0
        GIT_SHALLOW TRUE)
    FetchContent_Declare(imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.93.1
        GIT_SHALLOW TRUE)
    FetchContent_Declare(imguizmo
        GIT_REPOSITORY https://github.com/CedricGuillemet/ImGuizmo.git
        GIT_TAG 1.83
        GIT_SHALLOW TRUE)
    FetchContent_MakeAvailable(miniz tinyxml2)
    if(POLICY CMP0169)
        cmake_policy(SET CMP0169 OLD)
    endif()
    FetchContent_GetProperties(imgui)
    if(NOT imgui_POPULATED)
        FetchContent_Populate(imgui)
    endif()
    FetchContent_GetProperties(imguizmo)
    if(NOT imguizmo_POPULATED)
        FetchContent_Populate(imguizmo)
    endif()
    set(_imguizmo_source "${imguizmo_SOURCE_DIR}/ImGuizmo.cpp")
    file(READ "${_imguizmo_source}" _imguizmo_content)
    if(_imguizmo_content MATCHES "ImGui::CaptureMouseFromApp")
        string(REPLACE "colors[3 - axis], false, 2);" "colors[3 - axis], ImDrawFlags_None, 2.0f);" _imguizmo_content "${_imguizmo_content}")
        string(REPLACE "IM_COL32(0xFF, 0x80, 0x10, 0xFF), true, 2);" "IM_COL32(0xFF, 0x80, 0x10, 0xFF), ImDrawFlags_Closed, 2.0f);" _imguizmo_content "${_imguizmo_content}")
        string(REPLACE "directionColor[i], true, 1.0f);" "directionColor[i], ImDrawFlags_Closed, 1.0f);" _imguizmo_content "${_imguizmo_content}")
        string(REPLACE "ImGui::CaptureMouseFromApp();" "ImGui::SetNextFrameWantCaptureMouse(true);" _imguizmo_content "${_imguizmo_content}")
        if(_imguizmo_content MATCHES "ImGui::CaptureMouseFromApp|, false, 2\\);|, true, 2\\);|, true, 1\\.0f\\);")
            message(FATAL_ERROR "Failed to apply the ImGuizmo compatibility update for Dear ImGui 1.93.1.")
        endif()
        file(WRITE "${_imguizmo_source}" "${_imguizmo_content}")
    elseif(NOT _imguizmo_content MATCHES "ImGui::SetNextFrameWantCaptureMouse")
        message(FATAL_ERROR "Unrecognized ImGuizmo source; expected the pinned version 1.83.")
    endif()
endif()

add_library(maxslice_core STATIC
    src/core/mesh.cpp
    src/core/profile.cpp
    src/core/gcode.cpp
    src/core/project.cpp)
target_include_directories(maxslice_core PUBLIC src)

# The portable core test target is available on both Windows and non-Windows
# platforms so the same importer/profile/G-code checks run in either build.
enable_testing()
add_executable(maxslice_core_tests tests/core_tests.cpp)
target_link_libraries(maxslice_core_tests PRIVATE maxslice_core)
add_test(NAME maxslice_core_tests COMMAND maxslice_core_tests)
if(WIN32)
    target_link_libraries(maxslice_core PUBLIC miniz tinyxml2)
    target_compile_definitions(maxslice_core PRIVATE NOMINMAX WIN32_LEAN_AND_MEAN MAXSLICE_WITH_3MF=1)
endif()

if(WIN32)
    add_library(imgui STATIC
        ${imgui_SOURCE_DIR}/imgui.cpp
        ${imgui_SOURCE_DIR}/imgui_draw.cpp
        ${imgui_SOURCE_DIR}/imgui_tables.cpp
        ${imgui_SOURCE_DIR}/imgui_widgets.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
        ${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp)
    target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
    target_compile_definitions(imgui PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(imgui PRIVATE /W3 /EHsc /utf-8)
    endif()

    add_library(imguizmo STATIC ${imguizmo_SOURCE_DIR}/ImGuizmo.cpp)
    target_include_directories(imguizmo PUBLIC ${imguizmo_SOURCE_DIR})
    target_link_libraries(imguizmo PUBLIC imgui)
    target_compile_definitions(imguizmo PRIVATE IMGUI_DEFINE_MATH_OPERATORS)
    if(MSVC)
        target_compile_options(imguizmo PRIVATE /W3 /EHsc /utf-8)
    endif()

    add_executable(MaxSlice WIN32
        src/main.cpp
        src/app/app.cpp
        src/app/qidi_printer.cpp
        src/app/prusa_slicer_setup.cpp
        src/renderer/d3d11_viewport.cpp)
    target_include_directories(MaxSlice PRIVATE src ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
    target_link_libraries(MaxSlice PRIVATE maxslice_core imgui imguizmo
        d3d11 dxgi d3dcompiler comdlg32 comctl32 shell32 ole32 shlwapi ws2_32 winhttp bcrypt)
    add_custom_command(TARGET MaxSlice POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:MaxSlice>/assets"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/qidi_xmax_original_bed.stl"
            "$<TARGET_FILE_DIR:MaxSlice>/assets/qidi_xmax_original_bed.stl"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/assets/Qidi-Print-LICENSE.txt"
            "$<TARGET_FILE_DIR:MaxSlice>/assets/Qidi-Print-LICENSE.txt")
    target_compile_definitions(MaxSlice PRIVATE UNICODE _UNICODE NOMINMAX WIN32_LEAN_AND_MEAN)
    if(MSVC)
        target_compile_options(MaxSlice PRIVATE /W4 /permissive- /EHsc /MP /utf-8)
        target_compile_options(maxslice_core PRIVATE /W4 /permissive- /EHsc /MP /utf-8)
        target_link_options(MaxSlice PRIVATE /SUBSYSTEM:WINDOWS)
    endif()
else()
    message(STATUS "The MaxSlice desktop application uses Win32 + Direct3D 11. Only core tests are built on this platform.")
endif()
