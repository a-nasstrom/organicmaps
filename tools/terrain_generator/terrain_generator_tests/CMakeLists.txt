project(terrain_generator_tests)

omim_add_test(${PROJECT_NAME} terrain_generator_tests.cpp)

target_link_libraries(${PROJECT_NAME}
  PRIVATE
    terrain_generator
    generator
    platform_tests_support
)
