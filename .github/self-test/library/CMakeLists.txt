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
