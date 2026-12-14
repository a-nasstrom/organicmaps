project(wearable_tests)

set(SRC
  elevation_profile_tests.cpp
  maps_catalog_tests.cpp
  place_info_tests.cpp
  place_search_tests.cpp
  power_policy_tests.cpp
  route_builder_tests.cpp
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
  wearable_framework_tests.cpp
  workout_analysis_tests.cpp
  workout_energy_tests.cpp
  workout_route_tests.cpp
)

omim_add_test(${PROJECT_NAME} ${SRC})

target_link_libraries(${PROJECT_NAME} PRIVATE wearable)
