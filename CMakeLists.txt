cmake_minimum_required(VERSION 3.16)

# The release: year, month, and the release's number in that month
# (2026.11-01 is the first release of November 2026). Change it here only;
# the code, the executable's properties and the packages take it from here.
set(SELENEWATCH_RELEASE "2027.01-01")
string(REGEX REPLACE "^([0-9]+)\\.0?([0-9]+)-0?([0-9]+)$" "\\1.\\2.\\3" selenewatch_numeric_version "${SELENEWATCH_RELEASE}")
project(SeleneWatch VERSION ${selenewatch_numeric_version} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_NO_SYSTEM_FROM_IMPORTED TRUE)
find_package(Qt6 REQUIRED COMPONENTS Core Gui Widgets Network Test)
qt_standard_project_setup()

add_custom_target(selenewatch_version
    COMMAND ${CMAKE_COMMAND} "-DSELENEWATCH_SOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}"
        "-DSELENEWATCH_RELEASE=${SELENEWATCH_RELEASE}"
        "-DSELENEWATCH_VERSION_HEADER=${CMAKE_CURRENT_BINARY_DIR}/selenewatch_version.h"
        -P "${CMAKE_CURRENT_SOURCE_DIR}/write_version.cmake"
    BYPRODUCTS "${CMAKE_CURRENT_BINARY_DIR}/selenewatch_version.h"
    VERBATIM)

function(selenewatch_compile_options target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    endif()
endfunction()

# One processing library, shared by the application and tests. It has no
# Widgets dependency; the UI library and its tests use Widgets separately.
set(SELENEWATCH_OPENCV_DIR "" CACHE PATH "Path to OpenCV build directory containing OpenCVConfig.cmake")
set(SELENEWATCH_CFITSIO_DIR "" CACHE PATH "Path to CFITSIO install root")
set(SELENEWATCH_FFMPEG_DIR "" CACHE PATH "Path to FFmpeg LGPL shared distribution root")

if(SELENEWATCH_OPENCV_DIR AND NOT OpenCV_DIR)
    file(TO_CMAKE_PATH "${SELENEWATCH_OPENCV_DIR}" _opencv_hint)
    if(EXISTS "${_opencv_hint}/x64/vc16/lib/OpenCVConfig.cmake")
        set(OpenCV_DIR "${_opencv_hint}/x64/vc16/lib")
    else()
        set(OpenCV_DIR "${_opencv_hint}")
    endif()
endif()
find_package(OpenCV REQUIRED COMPONENTS world)

if(SELENEWATCH_CFITSIO_DIR AND NOT cfitsio_DIR)
    file(TO_CMAKE_PATH "${SELENEWATCH_CFITSIO_DIR}" _cfitsio_hint)
    set(cfitsio_DIR "${_cfitsio_hint}/lib/cmake/cfitsio")
endif()
find_package(cfitsio CONFIG REQUIRED)

# The code is under src/, one folder per job (DEVELOPER.md, Code organization);
# includes name the folder, as in "cameras/zwo_api.h".
add_library(selenewatch_core STATIC
    src/core/frame_pool.cpp src/core/memory_budget.cpp src/core/row_bands.cpp
    src/display/preview_image.cpp src/display/lunar_atlas.cpp src/display/local_lunar_solver.cpp
    src/detection/flash_detector.cpp src/detection/flash_match.cpp src/detection/faint_flash_search.cpp src/detection/faint_streak_search.cpp src/detection/noise_level.cpp src/detection/flash_spot_fit.h src/detection/shadow_motion.cpp src/detection/detection_mask.cpp src/detection/lunar_limb.cpp
    src/sources/fine_sleep.cpp src/sources/synthetic_scene.cpp
    src/sources/synthetic_frame_source.cpp src/sources/recording_source.cpp
    src/cameras/zwo_source.cpp src/cameras/zwo_sdk.cpp src/cameras/qhy_source.cpp src/cameras/qhy_sdk.cpp src/cameras/vendor_runtime.cpp
    src/cameras/playerone_source.cpp src/cameras/playerone_sdk.cpp src/cameras/touptek_source.cpp src/cameras/touptek_sdk.cpp
    src/capture/frame_ring_buffer.cpp src/capture/event_capture.cpp
    src/recording/firecapture_log.cpp src/recording/recording_reader.cpp src/recording/ser_reader.cpp src/recording/ser_writer.cpp
    src/recording/avi_reader.cpp src/recording/avi_writer.cpp src/recording/event_writer.cpp src/recording/clip_overview.cpp src/recording/frame_comparison.cpp
    src/recording/event_metadata.cpp src/recording/meteor_filter.cpp
    src/recording/metadata_text.cpp src/recording/moon_report.cpp src/recording/output_paths.cpp src/recording/batch_summary.cpp src/recording/nightly_report.cpp src/recording/report_cards.cpp src/recording/ffmpeg_video.cpp
    src/recording/flash_photometry.cpp src/recording/flash_neighbours.cpp src/recording/flash_light_curve.cpp
    src/recording/frame_timing.cpp src/recording/recording_writer.cpp src/recording/occultation_note.cpp src/display/star_mark.cpp src/recording/clip_groups.cpp src/recording/streak_trace.cpp src/recording/report_links.cpp src/recording/spot_checks.cpp
    src/recording/collab_hold_store.h src/recording/collab_hold_store.cpp
    src/recording/collab_recovery_checker.h src/recording/collab_recovery_checker.cpp
    src/sky/moon_position.cpp src/sky/sky_schedule.cpp src/sky/sky_exposure.cpp src/sky/equator.cpp src/sky/planet_position.cpp src/sky/target_aim.cpp
    src/sky/plate_solve.cpp src/sky/horizon.cpp src/sky/polar_alignment.cpp src/sky/point_spread.cpp
    src/sky/star_catalogue.cpp src/sky/star_lookup.cpp src/sky/star_finder.cpp
    src/sky/star_light.cpp src/sky/star_focus.cpp src/sky/focus_guide.cpp
    src/sky/focus_meter.cpp src/sky/focus_meter.h
    src/autotune/auto_tune.cpp src/autotune/auto_tune_watch.cpp src/autotune/planet_exposure.cpp
    src/mounts/simulated_mount.cpp src/mounts/ascom_mount.cpp src/mounts/polar_turn.cpp src/mounts/slew_watch.cpp
    src/simulation/simulated_sky.cpp src/simulation/simulated_camera.cpp src/simulation/telescope_follower.cpp
    src/simulation/star_direction.cpp
    src/guiding/feature_lock.cpp src/guiding/lock_tracker.cpp src/guiding/guider.cpp
    src/guiding/calibrator.cpp src/guiding/guide_controller.cpp
    src/timelapse/timelapse_settings.cpp src/timelapse/fits_io.cpp src/timelapse/stack_image.cpp src/timelapse/tile_alignment.cpp src/timelapse/alignment_points.cpp src/timelapse/burst_tiles.cpp src/timelapse/stack_registration.cpp src/timelapse/session_log.cpp src/timelapse/raw_rebuild.cpp src/timelapse/combine_exposures.cpp
    src/timelapse/processing_record.cpp
    src/timelapse/stack_processor.cpp
    src/timelapse/moon_size.cpp src/timelapse/timelapse_report.cpp src/timelapse/video_exporter.cpp src/timelapse/timelapse_session.cpp src/timelapse/sky_timelapse.cpp
    src/timelapse/clip_gif.cpp src/timelapse/clip_avi.cpp src/timelapse/clip_ser.cpp
    src/settings/detection_profiles.cpp src/settings/watch_settings.cpp
    src/settings/plate_solve_settings.cpp src/settings/site_settings.cpp src/settings/camera_delay_settings.cpp src/settings/gaia_account.cpp
    src/session/processing_monitor.cpp src/session/polar_sequence.cpp src/session/goto_run.cpp
    src/session/session.cpp src/session/blip_injector.cpp src/session/clock_check.cpp src/session/session_end.cpp
    src/session/frame_stabilizer.cpp
    src/session/star_drift_tracker.cpp
    src/session/star_watch.cpp
    src/session/search_thread.cpp src/session/faint_flash_watch.cpp src/session/faint_meteor_watch.cpp
)
qt_add_resources(selenewatch_core "flash_review" PREFIX "/" FILES src/recording/flash_review.html)
target_include_directories(selenewatch_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_include_directories(selenewatch_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_compile_definitions(selenewatch_core PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_include_directories(selenewatch_core SYSTEM PRIVATE ${OpenCV_INCLUDE_DIRS})
if(SELENEWATCH_CFITSIO_DIR)
    file(TO_CMAKE_PATH "${SELENEWATCH_CFITSIO_DIR}" _cfitsio_root)
    target_include_directories(selenewatch_core SYSTEM PRIVATE "${_cfitsio_root}/include")
endif()
target_link_libraries(selenewatch_core PUBLIC Qt6::Core Qt6::Gui)
target_link_libraries(selenewatch_core PRIVATE opencv_world CFITSIO::cfitsio)
add_dependencies(selenewatch_core selenewatch_version)
if(WIN32)
    target_link_libraries(selenewatch_core PRIVATE winmm ws2_32 version crypt32)
    set(_timelapse_copy_cmds
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:opencv_world>" "${CMAKE_CURRENT_BINARY_DIR}"
    )
    if(SELENEWATCH_CFITSIO_DIR)
        file(TO_CMAKE_PATH "${SELENEWATCH_CFITSIO_DIR}" _cfitsio_root)
        if(EXISTS "${_cfitsio_root}/bin/cfitsio.dll")
            list(APPEND _timelapse_copy_cmds
                COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_cfitsio_root}/bin/cfitsio.dll" "${CMAKE_CURRENT_BINARY_DIR}"
            )
        endif()
    endif()
    if(SELENEWATCH_FFMPEG_DIR)
        file(TO_CMAKE_PATH "${SELENEWATCH_FFMPEG_DIR}" _ffmpeg_root)
        if(EXISTS "${_ffmpeg_root}/bin/ffmpeg.exe")
            target_compile_definitions(selenewatch_core PRIVATE
                "SELENEWATCH_FFMPEG_BIN_HINT=\"${_ffmpeg_root}/bin\""
            )
            foreach(_ff_file
                ffmpeg.exe avcodec-63.dll avdevice-63.dll avfilter-12.dll
                avformat-63.dll avutil-61.dll swresample-7.dll swscale-10.dll
            )
                if(EXISTS "${_ffmpeg_root}/bin/${_ff_file}")
                    list(APPEND _timelapse_copy_cmds
                        COMMAND ${CMAKE_COMMAND} -E copy_if_different
                        "${_ffmpeg_root}/bin/${_ff_file}"
                        "${CMAKE_CURRENT_BINARY_DIR}"
                    )
                endif()
            endforeach()
        endif()
    endif()
    add_custom_target(selenewatch_timelapse_runtime ALL ${_timelapse_copy_cmds}
        COMMENT "Copy OpenCV, CFITSIO, and FFmpeg runtime binaries to build directory"
    )
    add_dependencies(selenewatch_core selenewatch_timelapse_runtime)
endif()
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/data/lunar_atlas/lunar_albedo.jpg")
    add_custom_target(selenewatch_lunar_maps ALL
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/data/lunar_atlas"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/data/lunar_atlas/lunar_albedo.jpg"
            "${CMAKE_CURRENT_BINARY_DIR}/data/lunar_atlas/lunar_albedo.jpg"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/data/lunar_atlas/lunar_dem.png"
            "${CMAKE_CURRENT_BINARY_DIR}/data/lunar_atlas/lunar_dem.png"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
            "${CMAKE_CURRENT_SOURCE_DIR}/data/lunar_atlas/ATTRIBUTION.txt"
            "${CMAKE_CURRENT_BINARY_DIR}/data/lunar_atlas/ATTRIBUTION.txt"
        COMMENT "Copy offline NASA lunar reference maps to build directory"
        VERBATIM
    )
    add_dependencies(selenewatch_core selenewatch_lunar_maps)
endif()
selenewatch_compile_options(selenewatch_core)

# Use the ASI import library and place the matching DLL and notice beside the build outputs.
set(SELENEWATCH_ZWO_SDK_DIR "" CACHE PATH "Optional ZWO ASI SDK root, containing include and lib/x64")
if(SELENEWATCH_ZWO_SDK_DIR)
    if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The configured ASI SDK integration requires Windows x64")
    endif()
    foreach(part include/ASICamera2.h lib/x64/ASICamera2.lib lib/x64/ASICamera2.dll license.txt)
        if(NOT EXISTS "${SELENEWATCH_ZWO_SDK_DIR}/${part}")
            message(FATAL_ERROR "ASI SDK component missing: ${SELENEWATCH_ZWO_SDK_DIR}/${part}")
        endif()
    endforeach()
    target_compile_definitions(selenewatch_core PRIVATE SELENEWATCH_WITH_ZWO=1)
    target_include_directories(selenewatch_core SYSTEM PRIVATE "${SELENEWATCH_ZWO_SDK_DIR}/include")
    target_link_libraries(selenewatch_core PRIVATE "${SELENEWATCH_ZWO_SDK_DIR}/lib/x64/ASICamera2.lib")
    add_custom_target(selenewatch_zwo_runtime
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_CURRENT_BINARY_DIR}/licenses"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SELENEWATCH_ZWO_SDK_DIR}/lib/x64/ASICamera2.dll" "${CMAKE_CURRENT_BINARY_DIR}/ASICamera2.dll"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SELENEWATCH_ZWO_SDK_DIR}/license.txt" "${CMAKE_CURRENT_BINARY_DIR}/licenses/ZWO-ASI-SDK.txt"
        VERBATIM)
    add_dependencies(selenewatch_core selenewatch_zwo_runtime)
endif()

# The ASCOM mount adapter uses late-bound COM against the installed ASCOM
# Platform, so it needs no SDK at build time. Without the Platform the
# application offers the simulated mount only.
option(SELENEWATCH_WITH_ASCOM "Build the ASCOM telescope adapter (Windows)" ${WIN32})
if(SELENEWATCH_WITH_ASCOM)
    if(NOT WIN32)
        message(FATAL_ERROR "The ASCOM adapter requires Windows")
    endif()
    target_compile_definitions(selenewatch_core PRIVATE SELENEWATCH_WITH_ASCOM=1)
    target_link_libraries(selenewatch_core PRIVATE ole32 oleaut32)
endif()

# Build against the QHY declarations. The adapter discovers the user's DLL at runtime.
set(SELENEWATCH_QHY_SDK_DIR "" CACHE PATH "Optional QHY SDK root containing include/qhyccd.h")
if(SELENEWATCH_QHY_SDK_DIR)
    if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The QHY adapter requires Windows x64")
    endif()
    set(qhy_header "${SELENEWATCH_QHY_SDK_DIR}/include/qhyccd.h")
    if(NOT EXISTS "${qhy_header}")
        message(FATAL_ERROR "QHY SDK header missing: ${qhy_header}")
    endif()
    target_compile_definitions(selenewatch_core PRIVATE SELENEWATCH_WITH_QHY=1
        SELENEWATCH_QHY_HEADER="${qhy_header}")
    message(STATUS "QHY runtime will be discovered on demand from the user's Windows installation")
endif()

# Feature-16: Player One and ToupTek, built against the vendors' headers and
# using the DLL the observer installs, found at run time as for QHY. Neither
# SDK's files are in the repository or the packages (THIRD_PARTY_LICENSES.md).
set(SELENEWATCH_PLAYERONE_SDK_DIR "" CACHE PATH "Optional Player One camera SDK root containing include/PlayerOneCamera.h")
if(SELENEWATCH_PLAYERONE_SDK_DIR)
    if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The Player One adapter requires Windows x64")
    endif()
    set(playerone_header "${SELENEWATCH_PLAYERONE_SDK_DIR}/include/PlayerOneCamera.h")
    if(NOT EXISTS "${playerone_header}")
        message(FATAL_ERROR "Player One SDK header missing: ${playerone_header}")
    endif()
    target_compile_definitions(selenewatch_core PRIVATE SELENEWATCH_WITH_PLAYERONE=1
        SELENEWATCH_PLAYERONE_HEADER="${playerone_header}")
endif()
set(SELENEWATCH_TOUPTEK_SDK_DIR "" CACHE PATH "Optional ToupTek camera SDK root containing inc/toupcam.h")
if(SELENEWATCH_TOUPTEK_SDK_DIR)
    if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
        message(FATAL_ERROR "The ToupTek adapter requires Windows x64")
    endif()
    set(touptek_header "${SELENEWATCH_TOUPTEK_SDK_DIR}/inc/toupcam.h")
    if(NOT EXISTS "${touptek_header}")
        message(FATAL_ERROR "ToupTek SDK header missing: ${touptek_header}")
    endif()
    target_compile_definitions(selenewatch_core PRIVATE SELENEWATCH_WITH_TOUPTEK=1
        SELENEWATCH_TOUPTEK_HEADER="${touptek_header}")
endif()

# Feature-47: the status page for a phone, on Qt Network, with Project
# Nayuki's MIT QR code generator (third_party/qrcodegen, compiled unmodified).
add_library(selenewatch_qrcodegen STATIC third_party/qrcodegen/qrcodegen.hpp third_party/qrcodegen/qrcodegen.cpp)
target_include_directories(selenewatch_qrcodegen PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/third_party/qrcodegen)
add_library(selenewatch_remote STATIC
    src/remote/status_page.h src/remote/status_page.cpp src/remote/status_server.h src/remote/status_server.cpp
    src/remote/phone_link.h src/remote/phone_link.cpp src/remote/agent_link.h src/remote/agent_link.cpp)
target_include_directories(selenewatch_remote PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(selenewatch_remote PUBLIC Qt6::Core Qt6::Gui Qt6::Network PRIVATE selenewatch_qrcodegen)
selenewatch_compile_options(selenewatch_remote)

# Feature-93: collaborative lunar flash watching client, types, and local server/test-node process managers.
add_library(selenewatch_collab STATIC
    src/collab/collab_types.h src/collab/collab_types.cpp
    src/collab/collab_client.h src/collab/collab_client.cpp
    src/collab/collab_field.h src/collab/collab_field.cpp
    src/collab/collab_process.h src/collab/collab_process.cpp
    src/collab/collab_session_log.h src/collab/collab_session_log.cpp
    src/collab/collab_station_activity.h src/collab/collab_station_activity.cpp)
target_include_directories(selenewatch_collab PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(selenewatch_collab PUBLIC selenewatch_core Qt6::Core Qt6::Network)
selenewatch_compile_options(selenewatch_collab)

# Optional Go toolchain for building SeleneWatchServer and SeleneWatchTestNode (Feature-93).
set(SELENEWATCH_GO_ROOT "" CACHE PATH "Optional Go toolchain root containing bin/go.exe")
find_program(SELENEWATCH_GO go
    HINTS "${SELENEWATCH_GO_ROOT}/bin" "$ENV{GOROOT}/bin" "C:/dev/tools/go/bin")
if(SELENEWATCH_GO)
    set(_sw_exe_ext "${CMAKE_EXECUTABLE_SUFFIX}")
    set(SELENEWATCH_SERVER_EXE "${CMAKE_CURRENT_BINARY_DIR}/SeleneWatchServer${_sw_exe_ext}")
    set(SELENEWATCH_TESTNODE_EXE "${CMAKE_CURRENT_BINARY_DIR}/SeleneWatchTestNode${_sw_exe_ext}")
    file(GLOB_RECURSE _collab_go_sources CONFIGURE_DEPENDS
        "${CMAKE_CURRENT_SOURCE_DIR}/server/*.go"
        "${CMAKE_CURRENT_SOURCE_DIR}/server/go.mod"
        "${CMAKE_CURRENT_SOURCE_DIR}/server/go.sum")
    add_custom_command(
        OUTPUT "${SELENEWATCH_SERVER_EXE}"
        COMMAND ${CMAKE_COMMAND} -E env CGO_ENABLED=0 "${SELENEWATCH_GO}" build -trimpath
            -o "${SELENEWATCH_SERVER_EXE}" ./cmd/selenewatch-server
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/server"
        DEPENDS ${_collab_go_sources}
        COMMENT "Building SeleneWatchServer (Go)"
        VERBATIM)
    add_custom_target(SeleneWatchServer ALL DEPENDS "${SELENEWATCH_SERVER_EXE}")
    add_custom_command(
        OUTPUT "${SELENEWATCH_TESTNODE_EXE}"
        COMMAND ${CMAKE_COMMAND} -E env CGO_ENABLED=0 "${SELENEWATCH_GO}" build -trimpath
            -o "${SELENEWATCH_TESTNODE_EXE}" ./cmd/selenewatch-testnode
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/server"
        DEPENDS ${_collab_go_sources}
        COMMENT "Building SeleneWatchTestNode (Go)"
        VERBATIM)
    add_custom_target(SeleneWatchTestNode ALL DEPENDS "${SELENEWATCH_TESTNODE_EXE}")
else()
    message(STATUS "Go toolchain not found (SELENEWATCH_GO_ROOT): skipping SeleneWatchServer and SeleneWatchTestNode")
endif()

add_library(selenewatch_ui STATIC
    src/ui/mainwindow.ui src/ui/mainwindow.h src/ui/mainwindow.cpp src/ui/mainwindow_measure.cpp src/ui/mainwindow_session_end.cpp src/ui/mainwindow_atlas.cpp
    src/ui/focus_run.h src/ui/focus_run.cpp src/ui/focus_tab.h src/ui/focus_tab.cpp src/ui/mainwindow_focus.cpp
    src/ui/focus_meter_tab.h src/ui/focus_meter_tab.cpp src/ui/mainwindow_focus_meter.cpp
    src/ui/measure_panel.h src/ui/measure_panel.cpp src/ui/detection_panel.h src/ui/detection_panel.cpp
    src/ui/capture_storage_dialog.h src/ui/capture_storage_dialog.cpp
    src/ui/batch_scan_dialog.h src/ui/batch_scan_dialog.cpp
    src/ui/display_panel.h src/ui/display_panel.cpp src/ui/guiding_panel.h src/ui/guiding_panel.cpp
    src/ui/histogram_panel.h src/ui/histogram_panel.cpp src/ui/histogram_plot.h src/ui/histogram_plot.cpp src/ui/timelapse_panel.h src/ui/timelapse_panel.cpp
    src/ui/star_lookup_client.h src/ui/star_lookup_client.cpp src/ui/gaia_account_dialog.h src/ui/gaia_account_dialog.cpp
    src/ui/lunar_atlas_client.h src/ui/lunar_atlas_client.cpp src/ui/lunar_atlas_panel.h src/ui/lunar_atlas_panel.cpp
    src/ui/preview_widget.h src/ui/preview_widget.cpp
    src/ui/session_end_dialog.h src/ui/session_end_dialog.cpp src/ui/site_dialog.h src/ui/site_dialog.cpp
    src/ui/plate_solve_dialog.cpp src/ui/plate_solve_dialog.h
    src/ui/horizon_dialog.cpp src/ui/horizon_dialog.h
    src/ui/polar_alignment_dialog.cpp src/ui/polar_alignment_dialog.h
    src/ui/polar_sequence_dialog.cpp src/ui/polar_sequence_dialog.h
    src/ui/goto_dialog.cpp src/ui/goto_dialog.h
    src/ui/flash_ready.cpp src/ui/flash_ready.h src/ui/flash_ready_dialog.cpp src/ui/flash_ready_dialog.h
    src/ui/ready_mark.cpp src/ui/ready_mark.h src/ui/tool_marks.cpp src/ui/tool_marks.h
    src/ui/occultation_watch.cpp src/ui/occultation_watch.h src/ui/occultation_steps.cpp src/ui/occultation_steps.h
    src/ui/occultation_dialog.cpp src/ui/occultation_dialog.h src/ui/mainwindow_occultation.cpp
    src/ui/planet_exposure_dialog.cpp src/ui/planet_exposure_dialog.h src/ui/mainwindow_planet.cpp
    src/ui/polar_projection.cpp src/ui/polar_projection.h
    src/ui/polar_guide_dialog.cpp src/ui/polar_guide_dialog.h
    src/ui/polar_visuals.cpp src/ui/polar_visuals.h
    src/ui/polar_camera_box.cpp src/ui/polar_camera_box.h
    src/ui/plate_solve_settings_dialog.cpp src/ui/plate_solve_settings_dialog.h
    src/ui/resharpen_dialog.h src/ui/resharpen_dialog.cpp src/ui/clip_viewer_dialog.h src/ui/clip_viewer_dialog.cpp src/ui/manual_dialog.h src/ui/manual_dialog.cpp
    src/ui/startup_tips.h src/ui/startup_tips.cpp src/ui/tips_dialog.h src/ui/tips_dialog.cpp
    src/ui/release_checker.h src/ui/release_checker.cpp
    src/ui/remote_status_dialog.h src/ui/remote_status_dialog.cpp src/ui/mainwindow_remote.cpp src/ui/mainwindow_simulation.cpp src/ui/mainwindow_mount.cpp src/ui/mainwindow_ready.cpp
    src/ui/mainwindow_agent.cpp src/ui/agent_dialog.h src/ui/agent_dialog.cpp
    src/ui/live_agent.h src/ui/live_agent.cpp src/ui/live_agent_commands.cpp src/ui/live_agent_help.cpp src/ui/live_agent_tools.h
    src/ui/live_picture.h src/ui/live_picture.cpp src/ui/live_trial.h src/ui/live_trial.cpp
    src/ui/cameras/simulated_camera_panel.h src/ui/cameras/simulated_camera_panel.cpp
    src/ui/collab_moon_map.h src/ui/collab_moon_map.cpp
    src/ui/collab_table.h src/ui/collab_table.cpp
    src/ui/collab_station_panel.h src/ui/collab_station_panel.cpp
    src/ui/collab_dialog.h src/ui/collab_dialog.cpp src/ui/collab_dialog_checks.cpp src/ui/collab_dialog_watch_end.cpp
    src/ui/acknowledgements_dialog.h src/ui/acknowledgements_dialog.cpp
    src/ui/widgets/elided_label.h src/ui/widgets/elided_label.cpp src/ui/widgets/flow_layout.h src/ui/widgets/flow_layout.cpp
    src/ui/widgets/collapsible_section.h src/ui/widgets/collapsible_section.cpp
    src/ui/widgets/timelapse_stack_strip.h src/ui/widgets/timelapse_stack_strip.cpp
    src/ui/widgets/stack_quality_plot.h src/ui/widgets/stack_quality_plot.cpp
    src/ui/widgets/clip_timeline.h src/ui/widgets/clip_timeline.cpp
    src/ui/widgets/control_help.h src/ui/widgets/control_help.cpp src/ui/widgets/readout_label.h src/ui/widgets/readout_label.cpp
    src/ui/widgets/theme.h src/ui/widgets/theme.cpp
    src/ui/widgets/workspace_mode.h src/ui/widgets/workspace_mode.cpp
    src/ui/widgets/wheel_guard.h
    src/ui/cameras/camera_family_panel.h src/ui/cameras/camera_panel.h src/ui/cameras/camera_panel.cpp
    src/ui/cameras/camera_settings_editor.h src/ui/cameras/camera_settings_editor.cpp
    src/ui/cameras/camera_support_dialog.h src/ui/cameras/camera_support_dialog.cpp
    src/ui/cameras/runtime_chooser.h src/ui/cameras/runtime_chooser.cpp
    src/ui/cameras/qhy_camera_panel.h src/ui/cameras/qhy_camera_panel.cpp
    src/ui/cameras/playerone_camera_panel.h src/ui/cameras/playerone_camera_panel.cpp
    src/ui/cameras/touptek_camera_panel.h src/ui/cameras/touptek_camera_panel.cpp)
target_include_directories(selenewatch_ui PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_include_directories(selenewatch_ui PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
# Help → Acknowledgements and Help → About embed the repository's license and logos.
qt_add_resources(selenewatch_ui "acknowledgements" PREFIX "/" FILES
    LICENSE
    docs/images/logos/claude.png
    docs/images/logos/openai.png
    docs/images/logos/gemini.png
    docs/images/logos/esa.png
    docs/images/logos/cds.png)
qt_add_resources(selenewatch_ui "icons" PREFIX "/" FILES
    icons/selenewatch-16.png icons/selenewatch-32.png
    icons/selenewatch-48.png icons/selenewatch-256.png)
target_link_libraries(selenewatch_ui PUBLIC selenewatch_core selenewatch_remote selenewatch_collab Qt6::Widgets)
target_link_libraries(selenewatch_ui PRIVATE Qt6::Network)
add_dependencies(selenewatch_ui selenewatch_version)
selenewatch_compile_options(selenewatch_ui)
qt_add_executable(SeleneWatch src/app/main.cpp)
if(WIN32)
    # The resource script includes selenewatch_version.h for the file's version,
    # and names the icon from the repository root.
    target_sources(SeleneWatch PRIVATE src/app/selenewatch.rc)
    target_include_directories(SeleneWatch PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
    add_dependencies(SeleneWatch selenewatch_version)
endif()
set_target_properties(SeleneWatch PROPERTIES WIN32_EXECUTABLE TRUE)
target_link_libraries(SeleneWatch PRIVATE selenewatch_ui)
if(SELENEWATCH_GO)
    # Started from the window, so never an old one beside a new SeleneWatch.
    add_dependencies(SeleneWatch SeleneWatchServer SeleneWatchTestNode)
endif()
selenewatch_compile_options(SeleneWatch)

# Feature-62: offline console CLI built on selenewatch_core (no Qt Widgets).
add_library(selenewatch_cli STATIC
    src/cli/cli_options.h src/cli/cli_options.cpp
    src/cli/cli_report.h src/cli/cli_report.cpp
    src/cli/cli_runner.h src/cli/cli_runner.cpp)
target_include_directories(selenewatch_cli PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_include_directories(selenewatch_cli PRIVATE ${CMAKE_CURRENT_BINARY_DIR})
target_link_libraries(selenewatch_cli PUBLIC selenewatch_core PRIVATE selenewatch_remote)
add_dependencies(selenewatch_cli selenewatch_version)
selenewatch_compile_options(selenewatch_cli)

add_executable(SeleneWatchCli src/cli/cli_main.cpp)
if(WIN32)
    target_sources(SeleneWatchCli PRIVATE src/cli/selenewatch_cli.rc)
    target_include_directories(SeleneWatchCli PRIVATE ${CMAKE_CURRENT_BINARY_DIR} ${CMAKE_CURRENT_SOURCE_DIR})
    add_dependencies(SeleneWatchCli selenewatch_version)
endif()
target_link_libraries(SeleneWatchCli PRIVATE selenewatch_cli)
selenewatch_compile_options(SeleneWatchCli)
add_dependencies(SeleneWatch SeleneWatchCli)

# Rebuild a saved Moon watch's lunar flash worksheets from its clips' event.ser
# and event.txt with the current writeFlashPhotometry (including Feature-81's
# neighbour-light evidence). Reads only; replaces the selected clips' flash pages.
add_executable(SeleneWatchFlashReplay tools/flash_replay_main.cpp)
target_link_libraries(SeleneWatchFlashReplay PRIVATE selenewatch_core)
selenewatch_compile_options(SeleneWatchFlashReplay)
# The .zip and the installer, from the Release build only (a Debug build
# would need Qt's debug DLLs and the debug C++ runtime, which may not ship).
if(WIN32 AND CMAKE_BUILD_TYPE STREQUAL "Release")
    include(packaging/package.cmake)
endif()

enable_testing()
add_executable(SeleneWatchTests tests/core_tests.cpp)
target_link_libraries(SeleneWatchTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchTests)
# TAP reaches stdout on Windows even when CTest starts without a console.
add_test(NAME core COMMAND SeleneWatchTests -o -,tap)

qt_add_executable(SeleneWatchPreviewTests tests/preview_tests.cpp src/ui/preview_widget.cpp src/ui/preview_widget.h src/display/star_mark.cpp)
target_include_directories(SeleneWatchPreviewTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(SeleneWatchPreviewTests PRIVATE Qt6::Widgets Qt6::Test)
selenewatch_compile_options(SeleneWatchPreviewTests)
add_test(NAME preview COMMAND SeleneWatchPreviewTests -o -,tap)
set_tests_properties(preview PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
# Feature-84: 100% is one image pixel per screen pixel on scaled displays.
add_test(NAME preview_scaled_125 COMMAND SeleneWatchPreviewTests zoomCountsScreenPixels -o -,tap)
set_tests_properties(preview_scaled_125 PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.25")
add_test(NAME preview_scaled_150 COMMAND SeleneWatchPreviewTests zoomCountsScreenPixels -o -,tap)
set_tests_properties(preview_scaled_150 PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_SCALE_FACTOR=1.5")

# Design-2: the folders under src/ include only the folders they may.
add_executable(SeleneWatchDependencyTests tests/dependency_rules_tests.cpp)
target_compile_definitions(SeleneWatchDependencyTests PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(SeleneWatchDependencyTests PRIVATE Qt6::Core Qt6::Test)
selenewatch_compile_options(SeleneWatchDependencyTests)
add_test(NAME dependency_rules COMMAND SeleneWatchDependencyTests -o -,tap)

# Design-1: each watch's saved settings and the keys earlier versions wrote.
add_executable(SeleneWatchSettingsTests tests/watch_settings_tests.cpp)
target_link_libraries(SeleneWatchSettingsTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchSettingsTests)
add_test(NAME watch_settings COMMAND SeleneWatchSettingsTests -o -,tap)

add_executable(SeleneWatchSerTests tests/ser_writer_tests.cpp)
target_link_libraries(SeleneWatchSerTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchSerTests)
add_test(NAME ser COMMAND SeleneWatchSerTests -o -,tap)

add_executable(SeleneWatchDetectionTests tests/detection_tests.cpp)
target_link_libraries(SeleneWatchDetectionTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchDetectionTests)
add_test(NAME detection COMMAND SeleneWatchDetectionTests -o -,tap)

add_executable(SeleneWatchPlateTests tests/plate_solve_tests.cpp)
target_link_libraries(SeleneWatchPlateTests PRIVATE selenewatch_ui Qt6::Test CFITSIO::cfitsio)
target_include_directories(SeleneWatchPlateTests SYSTEM PRIVATE "${_cfitsio_root}/include")
selenewatch_compile_options(SeleneWatchPlateTests)
add_test(NAME plate_solve COMMAND SeleneWatchPlateTests -o -,tap)
set_tests_properties(plate_solve PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchHorizonTests tests/horizon_tests.cpp)
target_link_libraries(SeleneWatchHorizonTests PRIVATE selenewatch_ui Qt6::Test)
selenewatch_compile_options(SeleneWatchHorizonTests)
add_test(NAME horizon COMMAND SeleneWatchHorizonTests -o -,tap)
set_tests_properties(horizon PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchPolarTests tests/polar_alignment_tests.cpp)
target_link_libraries(SeleneWatchPolarTests PRIVATE selenewatch_ui Qt6::Test)
selenewatch_compile_options(SeleneWatchPolarTests)
add_test(NAME polar_alignment COMMAND SeleneWatchPolarTests -o -,tap)
set_tests_properties(polar_alignment PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchUiTests tests/ui_tests.cpp)
add_dependencies(SeleneWatchUiTests SeleneWatchCli)
target_link_libraries(SeleneWatchUiTests PRIVATE selenewatch_ui Qt6::Test)
target_compile_definitions(SeleneWatchUiTests PRIVATE SELENEWATCH_UI_QA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/out/qa-feature9")
target_compile_definitions(SeleneWatchUiTests PRIVATE SELENEWATCH_DISPLAY_QA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/out/qa-feature5")
target_compile_definitions(SeleneWatchUiTests PRIVATE SELENEWATCH_MANUAL_QA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/out/qa-manual")
target_compile_definitions(SeleneWatchUiTests PRIVATE SELENEWATCH_CAMERA_QA_DIR="${CMAKE_CURRENT_SOURCE_DIR}/out/qa-zwo")
target_compile_definitions(SeleneWatchUiTests PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
selenewatch_compile_options(SeleneWatchUiTests)
add_test(NAME ui COMMAND SeleneWatchUiTests -o -,tap)
set_tests_properties(ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchAgentTests tests/agent_ui_tests.cpp)
add_dependencies(SeleneWatchAgentTests SeleneWatchCli)
target_link_libraries(SeleneWatchAgentTests PRIVATE selenewatch_ui Qt6::Test)
selenewatch_compile_options(SeleneWatchAgentTests)
add_test(NAME agent COMMAND SeleneWatchAgentTests -o -,tap)
set_tests_properties(agent PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchFlashReadyTests tests/flash_ready_tests.cpp)
target_link_libraries(SeleneWatchFlashReadyTests PRIVATE selenewatch_ui Qt6::Test)
selenewatch_compile_options(SeleneWatchFlashReadyTests)
add_test(NAME flash_ready COMMAND SeleneWatchFlashReadyTests -o -,tap)
set_tests_properties(flash_ready PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchSimulatedSkyUiTests tests/simulated_sky_ui_tests.cpp)
target_link_libraries(SeleneWatchSimulatedSkyUiTests PRIVATE selenewatch_ui Qt6::Test)
selenewatch_compile_options(SeleneWatchSimulatedSkyUiTests)
add_test(NAME simulated_sky_ui COMMAND SeleneWatchSimulatedSkyUiTests -o -,tap)
set_tests_properties(simulated_sky_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchStarLookupTests tests/star_lookup_tests.cpp)
target_link_libraries(SeleneWatchStarLookupTests PRIVATE selenewatch_ui Qt6::Network Qt6::Test)
selenewatch_compile_options(SeleneWatchStarLookupTests)
add_test(NAME star_lookup COMMAND SeleneWatchStarLookupTests -o -,tap)
set_tests_properties(star_lookup PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchOccultationTests tests/occultation_tests.cpp)
target_link_libraries(SeleneWatchOccultationTests PRIVATE selenewatch_ui Qt6::Test)
selenewatch_compile_options(SeleneWatchOccultationTests)
add_test(NAME occultation COMMAND SeleneWatchOccultationTests -o -,tap)
set_tests_properties(occultation PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchStarFinderTests tests/star_finder_tests.cpp)
target_link_libraries(SeleneWatchStarFinderTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchStarFinderTests)
add_test(NAME star_finder COMMAND SeleneWatchStarFinderTests -o -,tap)

add_executable(SeleneWatchStarFocusTests tests/star_focus_tests.cpp)
target_link_libraries(SeleneWatchStarFocusTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchStarFocusTests)
add_test(NAME star_focus COMMAND SeleneWatchStarFocusTests -o -,tap)

add_executable(SeleneWatchFocusMeterTests tests/focus_meter_tests.cpp)
target_link_libraries(SeleneWatchFocusMeterTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchFocusMeterTests)
add_test(NAME focus_meter COMMAND SeleneWatchFocusMeterTests -o -,tap)

add_executable(SeleneWatchFocusUiTests tests/focus_ui_tests.cpp tests/fake_zwo_api.h)
target_compile_definitions(SeleneWatchFocusUiTests PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(SeleneWatchFocusUiTests PRIVATE selenewatch_ui Qt6::Test)
selenewatch_compile_options(SeleneWatchFocusUiTests)
add_test(NAME focus_ui COMMAND SeleneWatchFocusUiTests -o -,tap)
set_tests_properties(focus_ui PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchReleaseTests tests/release_checker_tests.cpp src/ui/release_checker.h src/ui/release_checker.cpp)
target_include_directories(SeleneWatchReleaseTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/src)
target_link_libraries(SeleneWatchReleaseTests PRIVATE Qt6::Network Qt6::Test)
selenewatch_compile_options(SeleneWatchReleaseTests)
add_test(NAME release_check COMMAND SeleneWatchReleaseTests -o -,tap)

add_executable(SeleneWatchDisplayTests tests/display_capture_tests.cpp)
target_link_libraries(SeleneWatchDisplayTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchDisplayTests)
add_test(NAME display_capture COMMAND SeleneWatchDisplayTests -o -,tap)

add_executable(SeleneWatchOverviewTests tests/overview_tests.cpp)
target_link_libraries(SeleneWatchOverviewTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchOverviewTests)
add_test(NAME overview COMMAND SeleneWatchOverviewTests -o -,tap)
set_tests_properties(overview PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchSkyTests tests/sky_tests.cpp)
target_link_libraries(SeleneWatchSkyTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchSkyTests)
add_test(NAME sky COMMAND SeleneWatchSkyTests -o -,tap)
set_tests_properties(sky PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchDarkeningTests tests/darkening_tests.cpp)
target_link_libraries(SeleneWatchDarkeningTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchDarkeningTests)
add_test(NAME darkening COMMAND SeleneWatchDarkeningTests -o -,tap)
set_tests_properties(darkening PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchFaintFlashTests tests/faint_flash_tests.cpp)
target_link_libraries(SeleneWatchFaintFlashTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchFaintFlashTests)
add_test(NAME faint_flashes COMMAND SeleneWatchFaintFlashTests -o -,tap)
set_tests_properties(faint_flashes PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchFaintStreakTests tests/faint_streak_tests.cpp)
target_link_libraries(SeleneWatchFaintStreakTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchFaintStreakTests)
add_test(NAME faint_streaks COMMAND SeleneWatchFaintStreakTests -o -,tap)
set_tests_properties(faint_streaks PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchFaintMeteorWatchTests tests/faint_meteor_watch_tests.cpp)
target_link_libraries(SeleneWatchFaintMeteorWatchTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchFaintMeteorWatchTests)
add_test(NAME faint_meteor_watch COMMAND SeleneWatchFaintMeteorWatchTests -o -,tap)
set_tests_properties(faint_meteor_watch PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchAutoTuneTests tests/auto_tune_tests.cpp)
target_link_libraries(SeleneWatchAutoTuneTests PRIVATE selenewatch_core Qt6::Test)
target_compile_definitions(SeleneWatchAutoTuneTests PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
selenewatch_compile_options(SeleneWatchAutoTuneTests)
add_test(NAME auto_tune COMMAND SeleneWatchAutoTuneTests -o -,tap)

add_executable(SeleneWatchSkyExtrasTests tests/sky_extras_tests.cpp)
target_compile_definitions(SeleneWatchSkyExtrasTests PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(SeleneWatchSkyExtrasTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchSkyExtrasTests)
add_test(NAME sky_extras COMMAND SeleneWatchSkyExtrasTests -o -,tap)
set_tests_properties(sky_extras PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchSessionRecordTests tests/session_record_tests.cpp)
target_link_libraries(SeleneWatchSessionRecordTests PRIVATE selenewatch_core Qt6::Test)
if(WIN32)
    target_link_libraries(SeleneWatchSessionRecordTests PRIVATE ws2_32)
endif()
selenewatch_compile_options(SeleneWatchSessionRecordTests)
add_test(NAME session_record COMMAND SeleneWatchSessionRecordTests -o -,tap)
set_tests_properties(session_record PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchRegistrationTests tests/registration_tests.cpp tools/translation_estimator.cpp)
target_include_directories(SeleneWatchRegistrationTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(SeleneWatchRegistrationTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchRegistrationTests)
add_test(NAME registration COMMAND SeleneWatchRegistrationTests -o -,tap)

add_executable(SeleneWatchManualTests tests/manual_capture_tests.cpp)
target_link_libraries(SeleneWatchManualTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchManualTests)
add_test(NAME manual_capture COMMAND SeleneWatchManualTests -o -,tap)

add_executable(SeleneWatchZwoTests tests/zwo_tests.cpp)
target_link_libraries(SeleneWatchZwoTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchZwoTests)
add_test(NAME zwo COMMAND SeleneWatchZwoTests -o -,tap)

add_executable(SeleneWatchSimulatedCameraTests tests/simulated_camera_tests.cpp)
target_link_libraries(SeleneWatchSimulatedCameraTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchSimulatedCameraTests)
add_test(NAME simulated_camera COMMAND SeleneWatchSimulatedCameraTests -o -,tap)

add_executable(SeleneWatchSimulatedStarsTests tests/simulated_stars_tests.cpp)
target_link_libraries(SeleneWatchSimulatedStarsTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchSimulatedStarsTests)
add_test(NAME simulated_stars COMMAND SeleneWatchSimulatedStarsTests -o -,tap)

add_executable(SeleneWatchGuidingTests tests/guiding_tests.cpp)
target_link_libraries(SeleneWatchGuidingTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchGuidingTests)
add_test(NAME guiding COMMAND SeleneWatchGuidingTests -o -,tap)
set_tests_properties(guiding PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchSetupTests tests/setup_turn_tests.cpp)
target_link_libraries(SeleneWatchSetupTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchSetupTests)
add_test(NAME setup_turn COMMAND SeleneWatchSetupTests -o -,tap)

add_executable(SeleneWatchGotoTests tests/goto_tests.cpp)
target_link_libraries(SeleneWatchGotoTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchGotoTests)
add_test(NAME goto COMMAND SeleneWatchGotoTests -o -,tap)

add_executable(SeleneWatchQhyTests tests/qhy_tests.cpp)
target_link_libraries(SeleneWatchQhyTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchQhyTests)
add_test(NAME qhy COMMAND SeleneWatchQhyTests -o -,tap)

add_executable(SeleneWatchVendorRuntimeTests tests/vendor_runtime_tests.cpp)
target_link_libraries(SeleneWatchVendorRuntimeTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchVendorRuntimeTests)
add_test(NAME vendor_runtime COMMAND SeleneWatchVendorRuntimeTests -o -,tap)
# It loads files that are not DLLs. Should Windows ever show an error box for
# one, the test fails within a minute instead of waiting for a click.
set_tests_properties(vendor_runtime PROPERTIES TIMEOUT 60)

add_executable(SeleneWatchPlayerOneTests tests/playerone_tests.cpp)
target_link_libraries(SeleneWatchPlayerOneTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchPlayerOneTests)
add_test(NAME playerone COMMAND SeleneWatchPlayerOneTests -o -,tap)

add_executable(SeleneWatchToupTekTests tests/touptek_tests.cpp)
if(SELENEWATCH_TOUPTEK_SDK_DIR)
    # Exercise the real adapter's failed-open cleanup without a camera or vendor DLL.
    add_library(TestToupTekRuntime MODULE tests/touptek_runtime.cpp tests/touptek_runtime.def)
    set_target_properties(TestToupTekRuntime PROPERTIES AUTOMOC OFF AUTOUIC OFF)
    add_dependencies(SeleneWatchToupTekTests TestToupTekRuntime)
    target_compile_definitions(SeleneWatchToupTekTests PRIVATE
        TEST_TOUPTEK_RUNTIME="$<TARGET_FILE:TestToupTekRuntime>")
endif()
target_link_libraries(SeleneWatchToupTekTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchToupTekTests)
add_test(NAME touptek COMMAND SeleneWatchToupTekTests -o -,tap)

add_executable(SeleneWatchLunarAtlasTests tests/lunar_atlas_tests.cpp)
target_compile_definitions(SeleneWatchLunarAtlasTests PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(SeleneWatchLunarAtlasTests PRIVATE selenewatch_ui Qt6::Test opencv_world)
selenewatch_compile_options(SeleneWatchLunarAtlasTests)
add_test(NAME lunar_atlas COMMAND SeleneWatchLunarAtlasTests -o -,tap)
set_tests_properties(lunar_atlas PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Run by hand, with an explicit input and output path; never part of CTest.
add_executable(SeleneWatchProbe tools/recording_probe.cpp tools/detection_probe.cpp tools/rearming_probe.cpp tools/translation_estimator.cpp
    tools/lock_probe.cpp tools/guide_probe.cpp tools/pulse_probe.cpp tools/overview_probe.cpp tools/darkening_probe.cpp
    tools/stabilize_bench.cpp tools/star_drift_probe.cpp tools/flash_bench.cpp tools/tile_bench.cpp tools/faint_probe.cpp tools/streak_probe.cpp tools/load_probe.cpp)
# The probes include each other as "tools/…", from the repository root.
target_include_directories(SeleneWatchProbe PRIVATE ${CMAKE_CURRENT_SOURCE_DIR} ${CMAKE_CURRENT_BINARY_DIR})
target_include_directories(SeleneWatchProbe SYSTEM PRIVATE ${OpenCV_INCLUDE_DIRS})
target_link_libraries(SeleneWatchProbe PRIVATE selenewatch_core opencv_world)
selenewatch_compile_options(SeleneWatchProbe)

add_library(selenewatch_camera_probe STATIC tools/camera_probe.cpp tools/qhy_probe.cpp)
target_include_directories(selenewatch_camera_probe PUBLIC ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(selenewatch_camera_probe PUBLIC selenewatch_core)
if(WIN32)
    target_link_libraries(selenewatch_camera_probe PRIVATE psapi)
endif()
selenewatch_compile_options(selenewatch_camera_probe)
add_executable(SeleneWatchCameraProbe tools/camera_probe_main.cpp)
target_link_libraries(SeleneWatchCameraProbe PRIVATE selenewatch_camera_probe)
selenewatch_compile_options(SeleneWatchCameraProbe)
add_executable(SeleneWatchQhyProbe tools/qhy_probe_main.cpp)
target_link_libraries(SeleneWatchQhyProbe PRIVATE selenewatch_camera_probe)
selenewatch_compile_options(SeleneWatchQhyProbe)
add_executable(SeleneWatchRuntimeProbe tools/runtime_probe_main.cpp)
target_link_libraries(SeleneWatchRuntimeProbe PRIVATE selenewatch_core)
selenewatch_compile_options(SeleneWatchRuntimeProbe)

add_executable(SeleneWatchCameraProbeTests tests/camera_probe_tests.cpp)
target_link_libraries(SeleneWatchCameraProbeTests PRIVATE selenewatch_camera_probe Qt6::Test)
selenewatch_compile_options(SeleneWatchCameraProbeTests)
add_test(NAME camera_probe COMMAND SeleneWatchCameraProbeTests -o -,tap)
set_tests_properties(camera_probe PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

add_executable(SeleneWatchTimelapseTests tests/timelapse_tests.cpp)
target_include_directories(SeleneWatchTimelapseTests SYSTEM PRIVATE "${_cfitsio_root}/include")
target_compile_definitions(SeleneWatchTimelapseTests PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
target_link_libraries(SeleneWatchTimelapseTests PRIVATE selenewatch_core CFITSIO::cfitsio Qt6::Test)
selenewatch_compile_options(SeleneWatchTimelapseTests)
add_test(NAME timelapse COMMAND SeleneWatchTimelapseTests -o -,tap)
set_tests_properties(timelapse PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Feature-141: a time-lapse with a short and a long exposure in each interval.
add_executable(SeleneWatchTwoExposureTests tests/two_exposure_tests.cpp)
target_link_libraries(SeleneWatchTwoExposureTests PRIVATE selenewatch_core Qt6::Test opencv_world)
selenewatch_compile_options(SeleneWatchTwoExposureTests)
add_test(NAME two_exposures COMMAND SeleneWatchTwoExposureTests -o -,tap)
set_tests_properties(two_exposures PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Feature-96: tile alignment, alignment points and zones, processed folders.
add_executable(SeleneWatchAlignmentTests tests/alignment_tests.cpp)
target_link_libraries(SeleneWatchAlignmentTests PRIVATE selenewatch_core Qt6::Test opencv_world)
selenewatch_compile_options(SeleneWatchAlignmentTests)
add_test(NAME alignment COMMAND SeleneWatchAlignmentTests -o -,tap)

# Feature-99: the Moon's distance and size in the reports, calculated and measured.
add_executable(SeleneWatchMoonReportTests tests/moon_report_tests.cpp)
target_link_libraries(SeleneWatchMoonReportTests PRIVATE selenewatch_core Qt6::Test opencv_world)
selenewatch_compile_options(SeleneWatchMoonReportTests)
add_test(NAME moon_report COMMAND SeleneWatchMoonReportTests -o -,tap)
set_tests_properties(moon_report PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Feature-47: the status page, its server on a free port, and the QR code.
add_executable(SeleneWatchRemoteTests tests/remote_tests.cpp)
target_link_libraries(SeleneWatchRemoteTests PRIVATE selenewatch_remote Qt6::Test)
selenewatch_compile_options(SeleneWatchRemoteTests)
add_test(NAME remote COMMAND SeleneWatchRemoteTests -o -,tap)
set_tests_properties(remote PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Feature-62: offline CLI parsing, discovery, scan-only vs full parity, auto-tune K, and resume.
add_executable(SeleneWatchCliTests tests/cli_tests.cpp)
target_link_libraries(SeleneWatchCliTests PRIVATE selenewatch_cli Qt6::Test)
target_compile_definitions(SeleneWatchCliTests PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
selenewatch_compile_options(SeleneWatchCliTests)
add_test(NAME cli COMMAND SeleneWatchCliTests -o -,tap)
set_tests_properties(cli PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Feature-93: collaborative lunar flash watching client, map, dialog, and live server/test-node integration.
add_executable(SeleneWatchCollabTests tests/collab_tests.cpp)
target_link_libraries(SeleneWatchCollabTests PRIVATE selenewatch_ui Qt6::Test)
target_compile_definitions(SeleneWatchCollabTests PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
if(SELENEWATCH_GO)
    add_dependencies(SeleneWatchCollabTests SeleneWatchServer SeleneWatchTestNode)
    target_compile_definitions(SeleneWatchCollabTests PRIVATE
        SELENEWATCH_SERVER_EXE="${SELENEWATCH_SERVER_EXE}"
        SELENEWATCH_TESTNODE_EXE="${SELENEWATCH_TESTNODE_EXE}")
    add_test(NAME collab_server
        COMMAND ${CMAKE_COMMAND} -E env CGO_ENABLED=0 "${SELENEWATCH_GO}" test -count=1 ./...
        WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/server")
    # The Python client for other people's programs, with the real server (Feature-101).
    find_package(Python3 3.10 QUIET COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME collab_python
            COMMAND ${CMAKE_COMMAND} -E env PYTHONDONTWRITEBYTECODE=1 "SELENEWATCH_SERVER_EXE=${SELENEWATCH_SERVER_EXE}"
                "${Python3_EXECUTABLE}" -m unittest discover -s tests
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/clients/python")
    endif()
    if(WIN32)
        # A notice for every Go module in the server, as the package check asks (Feature-95).
        add_test(NAME go_notices
            COMMAND powershell -NoProfile -ExecutionPolicy Bypass
                -File "${CMAKE_CURRENT_SOURCE_DIR}/packaging/check_go_notices.ps1"
                -Go "${SELENEWATCH_GO}" -Server "${SELENEWATCH_SERVER_EXE}"
                -Notices "${CMAKE_CURRENT_SOURCE_DIR}/packaging/licenses/Go-and-sqlite-LICENSE.txt")
    endif()
endif()
selenewatch_compile_options(SeleneWatchCollabTests)
add_test(NAME collab COMMAND SeleneWatchCollabTests -o -,tap)
set_tests_properties(collab PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")

# Which frames Recover keeps for a partner's flash, and what its search says (Feature-95).
add_executable(SeleneWatchCollabRecoverTests tests/collab_recover_tests.cpp)
target_link_libraries(SeleneWatchCollabRecoverTests PRIVATE selenewatch_core Qt6::Test)
selenewatch_compile_options(SeleneWatchCollabRecoverTests)
add_test(NAME collab_recover COMMAND SeleneWatchCollabRecoverTests -o -,tap)

# What the My Station tab shows (Feature-98).
add_executable(SeleneWatchCollabStationTests tests/collab_station_tests.cpp)
target_link_libraries(SeleneWatchCollabStationTests PRIVATE selenewatch_collab Qt6::Test)
selenewatch_compile_options(SeleneWatchCollabStationTests)
add_test(NAME collab_station COMMAND SeleneWatchCollabStationTests -o -,tap)

# How the group connection handles late, repeated and invalid answers (Feature-95).
add_executable(SeleneWatchCollabClientTests tests/collab_client_tests.cpp)
target_link_libraries(SeleneWatchCollabClientTests PRIVATE selenewatch_ui Qt6::Network Qt6::Test)
selenewatch_compile_options(SeleneWatchCollabClientTests)
add_test(NAME collab_client COMMAND SeleneWatchCollabClientTests -o -,tap)

# Feature-95: how a group watch ends, and what the final report says.
add_executable(SeleneWatchCollabEndTests tests/collab_watch_end_tests.cpp tests/bad_line.h)
target_include_directories(SeleneWatchCollabEndTests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
target_link_libraries(SeleneWatchCollabEndTests PRIVATE selenewatch_ui Qt6::Network Qt6::Test)
if(SELENEWATCH_GO)
    add_dependencies(SeleneWatchCollabEndTests SeleneWatchServer)
    target_compile_definitions(SeleneWatchCollabEndTests PRIVATE SELENEWATCH_SERVER_EXE="${SELENEWATCH_SERVER_EXE}")
endif()
selenewatch_compile_options(SeleneWatchCollabEndTests)
set(COLLAB_END_PARTS report)
if(SELENEWATCH_GO)
    list(APPEND COLLAB_END_PARTS observer last_work host checks window)
endif()
foreach(part IN LISTS COLLAB_END_PARTS)
    add_test(NAME collab_end_${part} COMMAND SeleneWatchCollabEndTests ${part} -o -,tap)
    set_tests_properties(collab_end_${part} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endforeach()

# Feature-97: a whole group watch with several stations. Run by hand; it takes
# minutes and much of the PC, so it is not a CTest suite.
if(SELENEWATCH_GO)
    add_executable(SeleneWatchScenario
        tests/watch_scenario_main.cpp tests/bad_line.h
        tests/watch_scenario_checks.h tests/watch_scenario_checks.cpp
        tests/watch_scenario_recording.h tests/watch_scenario_recording.cpp
        tests/watch_scenario_sky.h tests/watch_scenario_sky.cpp
        tests/watch_scenario_station.h tests/watch_scenario_station.cpp)
    target_include_directories(SeleneWatchScenario PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    target_link_libraries(SeleneWatchScenario PRIVATE selenewatch_ui Qt6::Network Qt6::Test)
    add_dependencies(SeleneWatchScenario SeleneWatchServer SeleneWatchTestNode)
    target_compile_definitions(SeleneWatchScenario PRIVATE SELENEWATCH_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}"
        SELENEWATCH_SERVER_EXE="${SELENEWATCH_SERVER_EXE}" SELENEWATCH_TESTNODE_EXE="${SELENEWATCH_TESTNODE_EXE}")
    selenewatch_compile_options(SeleneWatchScenario)
endif()
