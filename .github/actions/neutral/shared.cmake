# What the shared workflow runs in the checkout to judge: cmake -P shared.cmake <owner>/<repo that holds the lists>
math(EXPR last "${CMAKE_ARGC} - 1")
set(NAMES "${CMAKE_ARGV${last}}")
set(REPOSITORY ${CMAKE_CURRENT_BINARY_DIR})
set(ENV{GH_TOKEN} "$ENV{NAULA_CI_LOGIN}")
unset(ENV{NAULA_CI_LOGIN})

# On the two long-lived branches the change replaces what main is now, elsewhere only what it was cut from.
execute_process(COMMAND git -C ${REPOSITORY} symbolic-ref --quiet --short HEAD
    OUTPUT_VARIABLE branch OUTPUT_STRIP_TRAILING_WHITESPACE)
if(branch STREQUAL "development" OR branch STREQUAL "main")
    set(AGAINST_MAIN ON)
endif()
include(${CMAKE_CURRENT_LIST_DIR}/check.cmake)
