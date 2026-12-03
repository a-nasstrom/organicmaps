project(wearable)

set(SRC
  route_builder.cpp
  route_builder.hpp
  route_follower.cpp
  route_follower.hpp
  user_layer.cpp
  user_layer.hpp
  wearable_framework.cpp
  wearable_framework.hpp
)

omim_add_library(${PROJECT_NAME} ${SRC})
target_link_libraries(${PROJECT_NAME}
  PUBLIC
    cpu_render
    routing

  PRIVATE
    storage
    traffic
    indexer
    platform
    coding
    geometry
    base
)

omim_add_test_subdirectory(wearable_tests)
