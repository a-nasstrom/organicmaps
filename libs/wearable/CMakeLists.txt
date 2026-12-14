project(wearable)

set(SRC
  daylight.cpp
  daylight.hpp
  elevation_profile.cpp
  elevation_profile.hpp
  guidance.cpp
  guidance.hpp
  maps_catalog.cpp
  maps_catalog.hpp
  place_info.cpp
  place_info.hpp
  place_search.cpp
  place_search.hpp
  personal_pace.cpp
  personal_pace.hpp
  power_policy.cpp
  power_policy.hpp
  route_ahead.cpp
  route_ahead.hpp
  route_builder.cpp
  map_matching.cpp
  map_matching.hpp
  route_composition.cpp
  route_composition.hpp
  route_builder.hpp
  route_follower.cpp
  route_follower.hpp
  route_generator.cpp
  route_generator.hpp
  subway_layer.cpp
  subway_layer.hpp
  user_layer.cpp
  user_layer.hpp
  voice_notices.cpp
  voice_notices.hpp
  wearable_framework.cpp
  wearable_framework.hpp
  workout_energy.cpp
  workout_energy.hpp
  workout_events.cpp
  workout_events.hpp
  workout_route.cpp
  workout_route.hpp
  workout_analysis.cpp
  workout_analysis.hpp
  workout_metrics.cpp
  workout_metrics.hpp
  # TODO: move the geometry part of relation tracks out of map (docs/WEARABLES.md, seam 9).
  ${OMIM_ROOT}/libs/map/relation_track.cpp
  ${OMIM_ROOT}/libs/map/relation_track.hpp
)

omim_add_library(${PROJECT_NAME} ${SRC})
target_link_libraries(${PROJECT_NAME}
  PUBLIC
    cpu_render
    routing

  PRIVATE
    descriptions
    search
    # Only ui2oh, for the week of the opening hours.
    editor
    storage
    terrain
    traffic
    transit
    indexer
    platform
    coding
    geometry
    base
)

omim_add_test_subdirectory(wearable_tests)
