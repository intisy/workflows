cmake_minimum_required(VERSION 3.19)
project(self_test_library C)

if(NOT EXISTS ${CMAKE_CURRENT_SOURCE_DIR}/siblings/workflows/.github/actions/checkout-siblings/action.yml)
    message(FATAL_ERROR "siblings/workflows is missing: the dependency repo.json declares was not checked out")
endif()

add_library(self_test_library_support STATIC src/support.c)
set_target_properties(self_test_library_support PROPERTIES POSITION_INDEPENDENT_CODE ON)

add_library(self_test_library SHARED src/library.c)
target_link_libraries(self_test_library PRIVATE self_test_library_support)

add_subdirectory(nested)

add_custom_target(self_test_library_tests ALL
    COMMAND ${CMAKE_COMMAND} -E echo "a test target the release must not build"
    COMMAND ${CMAKE_COMMAND} -E false)
