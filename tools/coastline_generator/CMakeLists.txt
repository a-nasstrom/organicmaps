project(coastline_generator)

omim_add_library(${PROJECT_NAME} coastline_builder.cpp coastline_builder.hpp)

target_link_libraries(${PROJECT_NAME}
  PUBLIC
    geometry
  PRIVATE
    generator
)

omim_add_executable(coastline_generator_tool main.cpp)
target_link_libraries(coastline_generator_tool
  PRIVATE
    coastline_generator
    generator
    gflags::gflags
)

omim_add_test_subdirectory(coastline_generator_tests)
