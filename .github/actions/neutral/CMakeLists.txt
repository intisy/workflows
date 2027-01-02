cmake_minimum_required(VERSION 3.15)
project(neutral C)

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

add_library(neutral_parts STATIC src/text.c src/say.c src/git.c src/checkout.c src/names.c src/layers.c src/lists.c src/code.c src/offers.c
    src/json.c src/releases.c src/novelty.c src/surface.c src/foreign.c src/pinned.c src/answered.c src/uses.c src/users.c src/passing.c src/check.c src/daily.c
    src/source.c)
target_include_directories(neutral_parts PUBLIC src)

add_executable(neutral src/main.c)
target_link_libraries(neutral PRIVATE neutral_parts)

enable_testing()
add_executable(neutral_test test/neutral_test.c test/harness.c test/reading_test.c test/judging_test.c test/daily_test.c
    test/answering_test.c test/failing_git.c)
target_link_libraries(neutral_test PRIVATE neutral_parts)
add_test(NAME work_folder_removed COMMAND ${CMAKE_COMMAND} -E rm -rf ${PROJECT_BINARY_DIR}/work)
add_test(NAME work_folder_made COMMAND ${CMAKE_COMMAND} -E make_directory ${PROJECT_BINARY_DIR}/work)
add_test(NAME neutral_test COMMAND neutral_test $<TARGET_FILE:neutral> ${PROJECT_BINARY_DIR}/work)
set_tests_properties(work_folder_made PROPERTIES DEPENDS work_folder_removed FIXTURES_SETUP work_folder)
set_tests_properties(work_folder_removed PROPERTIES FIXTURES_SETUP work_folder)
set_tests_properties(neutral_test PROPERTIES FIXTURES_REQUIRED work_folder)
add_test(NAME token_test COMMAND ${CMAKE_COMMAND} -DBUILD=${PROJECT_BINARY_DIR} -DWORK=${PROJECT_BINARY_DIR}/token
    -P ${PROJECT_SOURCE_DIR}/test/token_test.cmake)
add_test(NAME shared_test COMMAND ${CMAKE_COMMAND} -DBUILD=${PROJECT_BINARY_DIR} -DWORK=${PROJECT_BINARY_DIR}/shared-work
    -P ${PROJECT_SOURCE_DIR}/test/shared_test.cmake)
