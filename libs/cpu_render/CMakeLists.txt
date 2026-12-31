project(cpu_render)

set(SRC
  bent_text.cpp
  bent_text.hpp
  display_list.hpp
  hillshade.cpp
  hillshade.hpp
  outdoor_places.cpp
  outdoor_places.hpp
  overlay_placer.cpp
  overlay_placer.hpp
  tile_renderer.cpp
  tile_renderer.hpp
  # TODO: move to indexer/feature_stylist.* (docs/WEARABLES.md, seam 1).
  ${OMIM_ROOT}/libs/drape_frontend/stylist.cpp
  ${OMIM_ROOT}/libs/drape_frontend/stylist.hpp
  # TODO: move with the stylist (docs/WEARABLES.md, seam 1).
  ${OMIM_ROOT}/libs/drape_frontend/relations_draw_info.cpp
  ${OMIM_ROOT}/libs/drape_frontend/relations_draw_info.hpp
  # Plain C++ color helpers of relations_draw_info, no GPU code.
  ${OMIM_ROOT}/libs/drape/color.cpp
  ${OMIM_ROOT}/libs/drape/color.hpp
)

omim_add_library(${PROJECT_NAME} ${SRC})
# NaN is "not known" in the watches' code, but the global -ffast-math lets std::isnan fold to false. PUBLIC, so that
# libs/wearable, the Wear OS bridge and the tests get it too; Watch.xcodeproj sets the same.
target_compile_options(${PROJECT_NAME} PUBLIC $<$<NOT:$<CXX_COMPILER_ID:MSVC>>:-fno-finite-math-only>)
target_link_libraries(${PROJECT_NAME}
  PUBLIC
    indexer
    geometry

  PRIVATE
    terrain
    base
    coding
    platform
)

omim_add_test_subdirectory(cpu_render_tests)
