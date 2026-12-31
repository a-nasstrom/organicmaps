project(cpu_render_tests)

set(SRC
  bent_text_tests.cpp
  hillshade_tests.cpp
  overlay_placer_tests.cpp
  tile_renderer_tests.cpp
)

omim_add_test(${PROJECT_NAME} ${SRC})

target_link_libraries(${PROJECT_NAME} PRIVATE cpu_render terrain)
