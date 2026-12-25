cmake_minimum_required(VERSION 3.15)
project(released_numbers C)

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

set(shared ${PROJECT_SOURCE_DIR}/../neutral-core/src)
add_library(released_numbers_parts STATIC ${shared}/text.c ${shared}/git.c src/version.c src/record.c src/pins.c
    src/changes.c src/judge.c src/release.c)
target_include_directories(released_numbers_parts PUBLIC src ${shared})

add_executable(released-numbers src/main.c)
target_link_libraries(released-numbers PRIVATE released_numbers_parts)

enable_testing()
add_executable(released_numbers_test test/released_numbers_test.c)
target_link_libraries(released_numbers_test PRIVATE released_numbers_parts)
add_test(NAME work_folder_removed COMMAND ${CMAKE_COMMAND} -E rm -rf ${PROJECT_BINARY_DIR}/work)
add_test(NAME work_folder_made COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_BINARY_DIR}/work)
add_test(NAME released_numbers_test COMMAND released_numbers_test $<TARGET_FILE:released-numbers>
    ${PROJECT_BINARY_DIR}/work)
set_tests_properties(work_folder_made PROPERTIES DEPENDS work_folder_removed FIXTURES_SETUP work_folder)
set_tests_properties(work_folder_removed PROPERTIES FIXTURES_SETUP work_folder)
set_tests_properties(released_numbers_test PROPERTIES FIXTURES_REQUIRED work_folder)
