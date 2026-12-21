cmake_minimum_required(VERSION 3.20)
project(LeonidaInteractiveMap LANGUAGES CXX)

enable_testing()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if (MSVC)
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()

# ==============================================================================
# Edition 1: Native Game Map Direct Overlay (LeonidaNativeMap.asi)
# ==============================================================================
add_library(LeonidaNativeMap SHARED
    native-overlay/src/dllmain.cpp
    native-overlay/src/vicehook_dyn.cpp
    native-overlay/src/native_map_cam.cpp
    native-overlay/src/config.cpp
    native-overlay/src/map_data.cpp
    native-overlay/src/tile_manager.cpp
    native-overlay/src/input_controller.cpp
    native-overlay/src/ui_renderer.cpp
    native-overlay/src/overlay_window.cpp
    native-overlay/src/wheel_diagnostics.cpp
    native-overlay/src/wheel_forward_win32.cpp
    native-overlay/src/mouse_drag_win32.cpp
)
set_target_properties(LeonidaNativeMap PROPERTIES
    PREFIX ""
    OUTPUT_NAME "LeonidaNativeMap"
    SUFFIX ".asi"
)
target_compile_definitions(LeonidaNativeMap PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
)
if (MSVC)
    target_compile_options(LeonidaNativeMap PRIVATE
        /utf-8 /W4 /wd4100 /wd4244 /wd4267 /wd4996 /EHsc
        $<$<CONFIG:Release>:/O2 /GL /MT>
    )
    target_link_options(LeonidaNativeMap PRIVATE
        $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF>
    )
endif()
target_link_libraries(LeonidaNativeMap PRIVATE
    user32 gdi32 d3d11 dxgi d2d1 dwrite dcomp windowscodecs ole32
)

add_executable(leonida_native_verify
    native-overlay/tests/test_verify.cpp
    native-overlay/src/vicehook_dyn.cpp
    native-overlay/src/native_map_cam.cpp
    native-overlay/src/config.cpp
    native-overlay/src/map_data.cpp
    native-overlay/src/tile_manager.cpp
    native-overlay/src/ui_renderer.cpp
    native-overlay/src/input_controller.cpp
)
target_compile_definitions(leonida_native_verify PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
    LEONIDA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)
if (MSVC)
    target_compile_options(leonida_native_verify PRIVATE /utf-8 /W4 /wd4100 /wd4244 /wd4267 /wd4996 /EHsc)
endif()
target_link_libraries(leonida_native_verify PRIVATE
    user32 gdi32 d3d11 dxgi d2d1 dwrite windowscodecs ole32
)
add_test(NAME leonida_native_verify
    COMMAND leonida_native_verify "${CMAKE_SOURCE_DIR}/assets"
)

# Module 7.1B: portable routing/diagnostic policies + Win32 observer/transport harness.
add_executable(leonida_wheel_diag_policy_test native-overlay/tests/test_wheel_diag_policy.cpp)
add_test(NAME leonida_wheel_diag_policy_test COMMAND leonida_wheel_diag_policy_test)
add_executable(leonida_wheel_forward_policy_test native-overlay/tests/test_wheel_forward_policy.cpp)
add_test(NAME leonida_wheel_forward_policy_test COMMAND leonida_wheel_forward_policy_test)
add_executable(leonida_wheel_diag_win32_test
    native-overlay/tests/test_wheel_diagnostics_win32.cpp
    native-overlay/src/wheel_diagnostics.cpp
    native-overlay/src/wheel_forward_win32.cpp
)
target_compile_definitions(leonida_wheel_diag_win32_test PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
)
if (MSVC)
    target_compile_options(leonida_wheel_diag_policy_test PRIVATE /utf-8 /W4 /EHsc)
    target_compile_options(leonida_wheel_forward_policy_test PRIVATE /utf-8 /W4 /EHsc)
    target_compile_options(leonida_wheel_diag_win32_test PRIVATE /utf-8 /W4 /EHsc)
endif()
target_link_libraries(leonida_wheel_diag_win32_test PRIVATE user32)
add_test(NAME leonida_wheel_diag_win32_test COMMAND leonida_wheel_diag_win32_test)
set_tests_properties(leonida_wheel_diag_win32_test PROPERTIES TIMEOUT 20)

# Module 7.1C: isolated left drag policy and Win32 coordinate transport.
add_executable(leonida_mouse_drag_policy_test native-overlay/tests/test_mouse_drag_policy.cpp)
add_test(NAME leonida_mouse_drag_policy_test COMMAND leonida_mouse_drag_policy_test)
add_executable(leonida_mouse_drag_win32_test
    native-overlay/tests/test_mouse_drag_win32.cpp
    native-overlay/src/mouse_drag_win32.cpp
)
target_compile_definitions(leonida_mouse_drag_win32_test PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
)
if (MSVC)
    target_compile_options(leonida_mouse_drag_policy_test PRIVATE /utf-8 /W4 /EHsc)
    target_compile_options(leonida_mouse_drag_win32_test PRIVATE /utf-8 /W4 /EHsc)
endif()
target_link_libraries(leonida_mouse_drag_win32_test PRIVATE user32)
add_test(NAME leonida_mouse_drag_win32_test COMMAND leonida_mouse_drag_win32_test)
set_tests_properties(leonida_mouse_drag_win32_test PROPERTIES TIMEOUT 20)

# Module 7.2D: read-only collectible sync and cross-source portable policy.
add_executable(leonida_collectible_pilot_test native-overlay/tests/test_collectible_pilot.cpp)
if (MSVC)
    target_compile_options(leonida_collectible_pilot_test PRIVATE /utf-8 /W4 /EHsc)
endif()
add_test(NAME leonida_collectible_pilot_test COMMAND leonida_collectible_pilot_test)

# Module 7.2E: independent location policy on the shared native scheduler.
add_executable(leonida_location_sync_test native-overlay/tests/test_location_sync.cpp)
if (MSVC)
    target_compile_options(leonida_location_sync_test PRIVATE /utf-8 /W4 /EHsc)
endif()
add_test(NAME leonida_location_sync_test COMMAND leonida_location_sync_test)

# Module 7.2F: Kenton unlock-ID policy on the shared native scheduler.
add_executable(leonida_treasure_sync_test native-overlay/tests/test_treasure_sync.cpp)
if (MSVC)
    target_compile_options(leonida_treasure_sync_test PRIVATE /utf-8 /W4 /EHsc)
endif()
add_test(NAME leonida_treasure_sync_test COMMAND leonida_treasure_sync_test)

# Module 7.2H: split and cross-check book group counts; no marker matching.
add_executable(leonida_book_count_test native-overlay/tests/test_book_count.cpp)
if (MSVC)
    target_compile_options(leonida_book_count_test PRIVATE /utf-8 /W4 /EHsc)
endif()
add_test(NAME leonida_book_count_test COMMAND leonida_book_count_test)


# Module 7.2I: verified flamingo samples and separate group count.
add_executable(leonida_flamingo_sync_test native-overlay/tests/test_flamingo_sync.cpp)
if (MSVC)
    target_compile_options(leonida_flamingo_sync_test PRIVATE /utf-8 /W4 /EHsc)
endif()
add_test(NAME leonida_flamingo_sync_test COMMAND leonida_flamingo_sync_test)

# Module 7.2L: independent exploration group counts; no marker identities.
add_executable(leonida_exploration_counts_test native-overlay/tests/test_exploration_counts.cpp)
if (MSVC)
    target_compile_options(leonida_exploration_counts_test PRIVATE /utf-8 /W4 /EHsc)
endif()
add_test(NAME leonida_exploration_counts_test COMMAND leonida_exploration_counts_test)

# Module 7.2M: independent Ahol group counter.
add_executable(leonida_ahol_count_test native-overlay/tests/test_ahol_count.cpp)
if (MSVC)
    target_compile_options(leonida_ahol_count_test PRIVATE /utf-8 /W4 /EHsc)
endif()
add_test(NAME leonida_ahol_count_test COMMAND leonida_ahol_count_test)

# ==============================================================================
# Edition 2: Standalone Interactive Map & Minimap (LeonidaMap.asi)
# ==============================================================================
add_library(LeonidaMap SHARED
    standalone-map/src/dllmain.cpp
    standalone-map/src/vicehook_dyn.cpp
    standalone-map/src/config.cpp
    standalone-map/src/map_data.cpp
    standalone-map/src/tile_manager.cpp
    standalone-map/src/input_controller.cpp
    standalone-map/src/ui_renderer.cpp
    standalone-map/src/overlay_window.cpp
)
set_target_properties(LeonidaMap PROPERTIES
    PREFIX ""
    OUTPUT_NAME "LeonidaMap"
    SUFFIX ".asi"
)
target_compile_definitions(LeonidaMap PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
)
if (MSVC)
    target_compile_options(LeonidaMap PRIVATE
        /utf-8 /W4 /wd4100 /wd4244 /wd4267 /wd4996 /EHsc
        $<$<CONFIG:Release>:/O2 /GL /MT>
    )
    target_link_options(LeonidaMap PRIVATE
        $<$<CONFIG:Release>:/LTCG /OPT:REF /OPT:ICF>
    )
endif()
target_link_libraries(LeonidaMap PRIVATE
    user32 gdi32 d3d11 dxgi d2d1 dwrite dcomp windowscodecs winhttp xinput ole32
)

add_executable(leonida_verify
    standalone-map/tests/test_verify.cpp
    standalone-map/src/vicehook_dyn.cpp
    standalone-map/src/config.cpp
    standalone-map/src/map_data.cpp
    standalone-map/src/tile_manager.cpp
    standalone-map/src/ui_renderer.cpp
)
target_compile_definitions(leonida_verify PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX _CRT_SECURE_NO_WARNINGS
    LEONIDA_ASSETS_DIR="${CMAKE_SOURCE_DIR}/assets"
)
if (MSVC)
    target_compile_options(leonida_verify PRIVATE /utf-8 /W4 /wd4100 /wd4244 /wd4267 /wd4996 /EHsc)
endif()
target_link_libraries(leonida_verify PRIVATE
    user32 gdi32 d3d11 dxgi d2d1 dwrite windowscodecs winhttp xinput ole32
)
