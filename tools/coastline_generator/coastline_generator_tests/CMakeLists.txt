project(coastline_generator_tests)

omim_add_test(${PROJECT_NAME} coastline_generator_tests.cpp)

target_link_libraries(${PROJECT_NAME}
  PRIVATE
    coastline_generator
    generator
    platform_tests_support
)
