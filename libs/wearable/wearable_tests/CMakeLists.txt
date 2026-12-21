project(wearable_tests)

set(SRC
  activity_journal_tests.cpp
  daylight_tests.cpp
  elevation_profile_tests.cpp
  maps_catalog_tests.cpp
  navigation_screen_tests.cpp
  place_info_tests.cpp
  place_search_tests.cpp
  position_mark_tests.cpp
  power_policy_tests.cpp
  personal_pace_tests.cpp
  phone_route_tests.cpp
  route_ahead_tests.cpp
  route_builder_tests.cpp
  route_rebuild_tests.cpp
  gps_simulator.cpp
  gps_simulator.hpp
  guidance_simulation_tests.cpp
  map_matching_tests.cpp
  route_composition_tests.cpp
  route_follower_tests.cpp
  route_generator_tests.cpp
  subway_layer_tests.cpp
  trails_tests.cpp
  user_layer_tests.cpp
  voice_notices_tests.cpp
  wearable_framework_tests.cpp
  workout_analysis_tests.cpp
  workout_metrics_tests.cpp
  workout_energy_tests.cpp
  workout_events_tests.cpp
  workout_route_tests.cpp
  workout_session_tests.cpp
)

omim_add_test(${PROJECT_NAME} ${SRC})

target_link_libraries(${PROJECT_NAME} PRIVATE wearable)

# Positions with the GPS's drift for the watch simulator (simctl location), by the tests' simulation.
omim_add_executable(wearable_gps_simulator gps_simulator.cpp gps_simulator_tool.cpp)
target_link_libraries(wearable_gps_simulator PRIVATE wearable)
