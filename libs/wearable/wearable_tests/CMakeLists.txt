project(wearable_tests)

set(SRC
  activity_journal_tests.cpp
  barometer_tests.cpp
  compass_cases.hpp
  daylight_tests.cpp
  elevation_profile_tests.cpp
  enum_names_tests.cpp
  glide_picture_tests.cpp
  list_icons_tests.cpp
  loop_cases.hpp
  look_tests.cpp
  map_labels_tests.cpp
  maps_catalog_tests.cpp
  missed_stop_tests.cpp
  navigation_screen_tests.cpp
  other_ways_cases.hpp
  other_ways_tests.cpp
  pick_point_tests.cpp
  place_info_tests.cpp
  place_search_tests.cpp
  point_direction_tests.cpp
  position_heading_tests.cpp
  position_mark_tests.cpp
  power_policy_tests.cpp
  personal_pace_tests.cpp
  phone_route_tests.cpp
  recovery_flow_tests.cpp
  rest_ratio_tests.cpp
  resume_real_map_tests.cpp
  route_ahead_tests.cpp
  route_aside_tests.cpp
  route_builder_tests.cpp
  route_rebuild_tests.cpp
  scale_ring_tests.cpp
  screen_lists_tests.cpp
  side_panel_cases.cpp
  side_panel_cases.hpp
  side_panel_tests.cpp
  start_countdown_tests.cpp
  gps_simulator.cpp
  gps_simulator.hpp
  guidance_simulation_tests.cpp
  map_matching_tests.cpp
  parity_fixtures.cpp
  parity_fixtures.hpp
  parity_tests.cpp
  route_composition_tests.cpp
  route_draft_cases.cpp
  route_draft_cases.hpp
  route_draft_tests.cpp
  route_ends_tests.cpp
  route_follower_tests.cpp
  route_generator_tests.cpp
  tile_plan_tests.cpp
  tilt_tests.cpp
  track_hints_tests.cpp
  trails_tests.cpp
  user_layer_tests.cpp
  voice_notices_tests.cpp
  way_back_tests.cpp
  wearable_framework_tests.cpp
  workout_analysis_tests.cpp
  workout_metrics_tests.cpp
  workout_pace_tests.cpp
  workout_energy_tests.cpp
  workout_events_tests.cpp
  workout_route_tests.cpp
  workout_session_tests.cpp
)

omim_add_test(${PROJECT_NAME} ${SRC})

target_link_libraries(${PROJECT_NAME} PRIVATE wearable)

# The watchOS bridge's Objective-C++ built for the Mac (watch_bridge_tests.mm): its parity with the core without a
# simulator. Foundation and CoreLocation are the same there.
if (APPLE)
  target_sources(${PROJECT_NAME} PRIVATE
    watch_bridge_tests.mm
    ${OMIM_ROOT}/iphone/Watch/WatchCoreApi/MWMWatchMapIcon.mm
    ${OMIM_ROOT}/iphone/Watch/WatchCoreApi/MWMWatchMapLabels.mm
    ${OMIM_ROOT}/iphone/Watch/WatchCoreApi/MWMWatchPosition.mm
    ${OMIM_ROOT}/iphone/Watch/WatchCoreApi/MWMWatchRouteDraft.mm
    ${OMIM_ROOT}/iphone/Watch/WatchCoreApi/MWMWatchRouteEnds.mm
    ${OMIM_ROOT}/iphone/Watch/WatchCoreApi/MWMWatchRouter.mm
    ${OMIM_ROOT}/iphone/Watch/WatchCoreApi/MWMWatchSidePanel.mm
    ${OMIM_ROOT}/iphone/Watch/WatchCoreApi/WatchCanvas.mm
  )
  target_include_directories(${PROJECT_NAME} PRIVATE ${OMIM_ROOT}/iphone/Watch/WatchCoreApi)
  target_link_libraries(${PROJECT_NAME} PRIVATE
    "-framework Foundation" "-framework CoreLocation" "-framework CoreGraphics" "-framework CoreText")
endif()

# The Wear OS bridge's C++ built for the host against the JDK's jni.h (wear_bridge_tests.cpp): the parity of its JNI
# functions with the core without a device. Without a JDK it is left out with a warning, and in CI (the CI variable
# set) the configuration fails.
find_package(JNI QUIET)
if (JAVA_INCLUDE_PATH AND JAVA_INCLUDE_PATH2)
  set(WEAR_CORE ${OMIM_ROOT}/android/wear/src/main/cpp/app/organicmaps/wear/core)
  target_sources(${PROJECT_NAME} PRIVATE
    wear_bridge_tests.cpp
    ${WEAR_CORE}/WearCatalog.cpp
    ${WEAR_CORE}/WearCompassJni.cpp
    ${WEAR_CORE}/WearDraftJni.cpp
    ${WEAR_CORE}/WearGlideJni.cpp
    ${WEAR_CORE}/WearMap.cpp
    ${WEAR_CORE}/WearRouter.cpp
    ${WEAR_CORE}/WearRouterJni.cpp
    ${WEAR_CORE}/WearSessionJni.cpp
    ${WEAR_CORE}/WearSidePanelJni.cpp
  )
  target_include_directories(${PROJECT_NAME} PRIVATE
    ${OMIM_ROOT}/android/wear/src/main/cpp ${JAVA_INCLUDE_PATH} ${JAVA_INCLUDE_PATH2})
  target_link_libraries(${PROJECT_NAME} PRIVATE cpu_render kml ge0)
elseif (DEFINED ENV{CI})
  message(FATAL_ERROR "No JDK headers (jni.h): the Wear OS bridge's parity test (wear_bridge_tests.cpp) must run in CI")
else()
  message(WARNING "No JDK headers (jni.h): the Wear OS bridge's parity test (wear_bridge_tests.cpp) is left out")
endif()

# Positions with the GPS's drift for the watch simulator (simctl location), by the tests' simulation.
omim_add_executable(wearable_gps_simulator gps_simulator.cpp gps_simulator_tool.cpp)
target_link_libraries(wearable_gps_simulator PRIVATE wearable)
