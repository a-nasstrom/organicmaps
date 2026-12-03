project(wearable)

set(SRC
  wearable_framework.cpp
  wearable_framework.hpp
)

omim_add_library(${PROJECT_NAME} ${SRC})
target_link_libraries(${PROJECT_NAME}
  PUBLIC
    cpu_render

  PRIVATE
    indexer
    platform
    coding
    geometry
    base
)

omim_add_test_subdirectory(wearable_tests)
