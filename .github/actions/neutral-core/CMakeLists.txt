cmake_minimum_required(VERSION 3.15)
project(neutral_core C)

set(CMAKE_C_STANDARD 11)
set(CMAKE_C_STANDARD_REQUIRED ON)
set(CMAKE_C_EXTENSIONS OFF)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release)
endif()
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY $<1:${PROJECT_BINARY_DIR}/bin>)

if(MSVC)
    add_compile_options(/W4 /WX /utf-8)
    add_compile_definitions(_CRT_SECURE_NO_WARNINGS)
else()
    add_compile_options(-Wall -Wextra -Wpedantic -Werror)
endif()

option(SANITIZED "Build with the address sanitizer" OFF)
if(SANITIZED AND MSVC)
    add_compile_options(/fsanitize=address /wd5072)
elseif(SANITIZED)
    add_compile_options(-fsanitize=address,undefined -fno-sanitize-recover=all -g)
    add_link_options(-fsanitize=address,undefined)
endif()

add_library(neutral_core_parts STATIC src/text.c src/json.c src/git.c src/names.c src/layers.c src/code.c src/offers.c src/releases.c src/novelty.c
    src/users.c src/answers.c src/tree.c src/through.c src/lists.c src/surface.c src/check.c src/totals.c
    src/outlived.c)
target_include_directories(neutral_core_parts PUBLIC src)

add_executable(neutral-core src/main.c)
target_link_libraries(neutral-core PRIVATE neutral_core_parts)

enable_testing()
add_executable(neutral_core_test test/neutral_core_test.c)
target_link_libraries(neutral_core_test PRIVATE neutral_core_parts)
add_test(NAME work_folder_removed COMMAND ${CMAKE_COMMAND} -E rm -rf ${PROJECT_BINARY_DIR}/work)
add_test(NAME work_folder_made COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_BINARY_DIR}/work)
add_test(NAME neutral_core_test COMMAND neutral_core_test $<TARGET_FILE:neutral-core> ${PROJECT_SOURCE_DIR}
    ${PROJECT_BINARY_DIR}/work)
set_tests_properties(work_folder_made PROPERTIES DEPENDS work_folder_removed FIXTURES_SETUP work_folder)
set_tests_properties(work_folder_removed PROPERTIES FIXTURES_SETUP work_folder)
set_tests_properties(neutral_core_test PROPERTIES FIXTURES_REQUIRED work_folder)
