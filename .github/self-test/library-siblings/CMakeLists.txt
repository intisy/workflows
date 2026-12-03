cmake_minimum_required(VERSION 3.19)
project(self_test_library_siblings C)

set(marker ${CMAKE_CURRENT_SOURCE_DIR}/siblings/probe/marker.txt)
if(NOT EXISTS ${marker})
    message(FATAL_ERROR "siblings/probe/marker.txt is missing: the siblings artifact was not unpacked under source_dir")
endif()
file(STRINGS ${marker} unpacked)
if(NOT unpacked STREQUAL "run-$ENV{GITHUB_RUN_ID}")
    message(FATAL_ERROR "siblings/probe/marker.txt reads '${unpacked}', not the marker this run uploaded")
endif()

add_library(self_test_library_siblings SHARED src/library.c)
