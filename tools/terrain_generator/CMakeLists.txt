project(terrain_generator)

set(SRC
  geometry_encoder.cpp
  geometry_encoder.hpp
  heights.cpp
  heights.hpp
  raster_encoder.cpp
  raster_encoder.hpp
  sea_mask.cpp
  sea_mask.hpp
  tin_builder.cpp
  tin_builder.hpp
  twm_builder.cpp
  twm_builder.hpp
)

omim_add_library(${PROJECT_NAME} ${SRC})
# The same as for terrain/sz3_decoder.cpp.
set_source_files_properties(raster_encoder.cpp PROPERTIES COMPILE_OPTIONS
  "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:-fno-fast-math;-ffp-contract=off>;$<$<CXX_COMPILER_ID:MSVC>:/fp:strict>")
set_property(SOURCE raster_encoder.cpp APPEND PROPERTY COMPILE_DEFINITIONS
  "$<$<CXX_COMPILER_ID:GNU,Clang,AppleClang>:SZ3_ASSUME_STRICT_FP>")

target_link_libraries(${PROJECT_NAME}
  PUBLIC
    terrain
  PRIVATE
    generator
    sz3::sz3
)

omim_add_executable(terrain_generator_tool main.cpp)
target_link_libraries(terrain_generator_tool
  PRIVATE
    terrain_generator
    gflags::gflags
)

omim_add_test_subdirectory(terrain_generator_tests)
