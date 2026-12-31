# Exactly one shared application is linked by every adapter and by its tests.
# Native GUI profiles contain only their toolkit translation/platform sources.
if(NOT TARGET datapump_gui_application)
  # Enforce the facade even in production builds with BUILD_TESTING=OFF.
  add_custom_target(datapump_gui_boundary
    COMMAND "${CMAKE_COMMAND}" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/tests/gui_adapter_boundary.cmake"
    COMMENT "Checking the shared GUI/native adapter boundary" VERBATIM)
  add_library(datapump_local_access STATIC EXCLUDE_FROM_ALL src/gui/local_access.cpp)
  target_include_directories(datapump_local_access PRIVATE include)
  target_link_libraries(datapump_local_access PRIVATE Threads::Threads)
  # The independent download script and the app use the same offline codec.
  add_library(datapump_orbital_files STATIC EXCLUDE_FROM_ALL
    third_party/sgp4/SGP4.cpp src/satellite/orbit.cpp src/satellite/gp.cpp src/satellite/orbital_files.cpp)
  target_include_directories(datapump_orbital_files PUBLIC include PRIVATE third_party/sgp4)
  add_library(datapump_satellite STATIC EXCLUDE_FROM_ALL
    src/satellite/station_time.cpp src/satellite/terrain.cpp src/satellite/passes.cpp src/satellite/catalog.cpp src/satellite/elements.cpp
    src/satellite/storage.cpp src/satellite/observed.cpp src/satellite/fitting.cpp src/satellite/recovery.cpp src/satellite/relay_tracking.cpp src/satellite/rig.cpp
    src/satellite/health.cpp src/satellite/illumination.cpp
    src/satellite/monitor.cpp src/satellite/region.cpp src/satellite/simulation.cpp
    src/gui/satellite_detector.cpp src/gui/satellite_cw.cpp src/gui/satellite_traffic.cpp)
  add_custom_target(datapump_satellite_offline
    COMMAND "${CMAKE_COMMAND}" "-DROOT=${CMAKE_CURRENT_SOURCE_DIR}"
      -P "${CMAKE_CURRENT_SOURCE_DIR}/cmake/SatelliteOffline.cmake"
    COMMENT "Checking offline satellite and serial control boundary" VERBATIM)
  add_dependencies(datapump_orbital_files datapump_satellite_offline)
  target_include_directories(datapump_satellite PUBLIC include PRIVATE third_party/sgp4)
  target_link_libraries(datapump_satellite PRIVATE datapump_orbital_files datapump_legacy datapump_local_access OpenSSL::Crypto)
  # Only this modem owns a packet generator. The audio receiver links the
  # fixed symbol templates and native search FFT, with no packet decoder.
  add_library(datapump_tunnel STATIC EXCLUDE_FROM_ALL
    src/tunnel/security.cpp src/tunnel/transmit.cpp src/tunnel/symbols.cpp
    src/tunnel/receiver.cpp src/tunnel/sideband.cpp src/tunnel/tracking.cpp src/tunnel/stream.cpp src/tunnel/mission.cpp src/tunnel/simulation.cpp
    src/tunnel/sonate.cpp src/tunnel/sonate_signal.cpp src/tunnel/sonate_page.cpp
    src/tunnel/sonate_projection.cpp src/tunnel/sonate_receiver.cpp)
  target_include_directories(datapump_tunnel PUBLIC include)
  target_link_libraries(datapump_tunnel PRIVATE datapump_fast datapump_satellite datapump_fft datapump OpenSSL::Crypto)
  add_library(datapump_gui_application STATIC EXCLUDE_FROM_ALL
    src/virtual_radio/transport.cpp src/virtual_radio/station.cpp src/virtual_radio/scene.cpp
    src/virtual_radio/packet_relay.cpp src/virtual_radio/speaker.cpp
    src/virtual_radio/archive.cpp src/virtual_radio/flac.cpp src/gui/virtual_replay.cpp src/virtual_radio/satellite.cpp
    src/gui/virtual_recording.cpp src/gui/screen_virtual_recording.cpp src/gui/virtual_settings.cpp src/gui/virtual_pass.cpp
    src/gui/tunnel/screen.cpp src/gui/tunnel/plots.cpp src/gui/tunnel/controller.cpp
    src/gui/tunnel/session.cpp src/gui/tunnel/coverage.cpp src/gui/tunnel/sonate_schedule.cpp src/gui/tunnel/radio.cpp src/gui/tunnel/observation.cpp src/gui/tunnel/packet_carrier.cpp
    src/gui/tunnel/time_scan.cpp src/gui/tunnel/probe.cpp
    src/gui/application.cpp src/gui/prediction_manager.cpp src/gui/controller.cpp src/gui/executable_checksum.cpp src/gui/gui_smoke.cpp src/gui/launch_command.cpp
    src/gui/screen_console.cpp src/gui/plot_render.cpp src/gui/resource_monitor.cpp src/gui/state.cpp
    src/gui/fast/controller.cpp src/gui/fast/screen.cpp src/gui/fast/plots.cpp
    src/gui/fast/clock_control.cpp src/gui/fast/clock_command.cpp
    src/gui/audio_loopback.cpp src/gui/legacy/morse_simulation.cpp src/gui/legacy/morse_suite.cpp
    src/gui/legacy/controller.cpp src/gui/legacy/keys.cpp src/gui/legacy/traffic.cpp src/gui/legacy/screen.cpp src/gui/legacy/plots.cpp
    src/gui/legacy/qth.cpp src/gui/legacy/stations.cpp src/gui/legacy/world_map.cpp src/gui/legacy/radio.cpp
    src/gui/legacy/gnss.cpp src/gui/legacy/gnss_file.cpp src/gui/legacy/ft_catalog.cpp src/gui/legacy/ft_motion.cpp
    src/gui/recovery/beacon.cpp src/gui/recovery/relay.cpp src/gui/recovery/recurrence.cpp
    src/gui/satellite_clock.cpp src/gui/satellite_clock_evidence.cpp src/gui/satellite_clock_receipt.cpp
    src/gui/satellite_passive.cpp src/gui/recovery/cold_track.cpp src/gui/recovery/association.cpp
    src/gui/recovery/discovery.cpp src/gui/recovery/discovery_sim.cpp src/gui/recovery/discovery_fit.cpp src/gui/recovery/discovery_store.cpp src/gui/recovery/orbit_export.cpp
    src/gui/recovery/plan.cpp src/gui/recovery/radio.cpp src/gui/recovery/simulation.cpp
    src/gui/recovery/tracker.cpp src/gui/recovery/controller.cpp src/gui/recovery/run.cpp src/gui/recovery/outlook.cpp
    src/gui/legacy/satellite_panel.cpp src/gui/legacy/satellite_map.cpp src/gui/legacy/satellite_passes.cpp
    src/gui/legacy/console_rig.cpp src/gui/satellite_scale.cpp src/gui/transceiver.cpp
    src/gui/matrix/satellite_map.cpp src/gui/matrix/satellite_panel.cpp src/gui/matrix/satellite_link.cpp src/gui/matrix/satellite_transfer.cpp
    src/gui/matrix/controller.cpp src/gui/matrix/screen.cpp src/gui/matrix/tone_scope.cpp src/gui/matrix/waterfall.cpp)
  add_dependencies(datapump_gui_application datapump_gui_boundary)
  target_include_directories(datapump_gui_application PUBLIC src/gui)
  # Static-library link dependencies still reach the executable, but modem
  # headers and other domain compile requirements stop at this implementation.
  target_link_libraries(datapump_gui_application PRIVATE datapump_tunnel datapump_satellite datapump datapump_native_offline datapump_fast datapump_fft datapump_legacy datapump_matrix ${CMAKE_DL_LIBS})
  if(DATAPUMP_SANITIZERS AND NOT MSVC)
    # Keep native adapters instrumented without exporting domain include paths.
    target_compile_options(datapump_gui_application INTERFACE
      -O1 -fsanitize=address,undefined -fno-omit-frame-pointer)
  endif()
  target_compile_definitions(datapump_gui_application PRIVATE DATAPUMP_VERSION="${DATAPUMP_VERSION}")
endif()
