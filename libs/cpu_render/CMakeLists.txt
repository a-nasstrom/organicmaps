project(cpu_render)

set(SRC
  display_list.hpp
  overlay_placer.cpp
  overlay_placer.hpp
  tile_renderer.cpp
  tile_renderer.hpp
  # TODO: move to indexer/feature_stylist.* (docs/WEARABLES.md, seam 1).
  ${OMIM_ROOT}/libs/drape_frontend/stylist.cpp
  ${OMIM_ROOT}/libs/drape_frontend/stylist.hpp
)

omim_add_library(${PROJECT_NAME} ${SRC})
target_link_libraries(${PROJECT_NAME}
  PUBLIC
    indexer
    geometry

  PRIVATE
    base
    coding
    platform
)

omim_add_test_subdirectory(cpu_render_tests)
