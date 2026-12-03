project(wearable_tests)

set(SRC
  wearable_framework_tests.cpp
)

omim_add_test(${PROJECT_NAME} ${SRC})

target_link_libraries(${PROJECT_NAME} PRIVATE wearable)
