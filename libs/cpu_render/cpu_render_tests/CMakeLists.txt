project(cpu_render_tests)

set(SRC
  overlay_placer_tests.cpp
  tile_renderer_tests.cpp
)

omim_add_test(${PROJECT_NAME} ${SRC})

target_link_libraries(${PROJECT_NAME} PRIVATE cpu_render)
