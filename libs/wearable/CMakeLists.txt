project(wearable)

set(SRC
  elevation_profile.cpp
  elevation_profile.hpp
  maps_catalog.cpp
  maps_catalog.hpp
  route_builder.cpp
  route_builder.hpp
  route_follower.cpp
  route_follower.hpp
  user_layer.cpp
  user_layer.hpp
  wearable_framework.cpp
  wearable_framework.hpp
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
    storage
    terrain
    traffic
    indexer
    platform
    coding
    geometry
    base
)

omim_add_test_subdirectory(wearable_tests)
