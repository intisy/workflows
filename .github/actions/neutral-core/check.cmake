# The one command that judges a checkout, its uncommitted files included:
#   cmake -DREPOSITORY=<checkout> [-DAGAINST_MAIN=ON] [-DBUILD=<folder>] [-DLISTS=<folder>] -P check.cmake
if(NOT REPOSITORY)
    message(FATAL_ERROR "name the checkout to judge: cmake -DREPOSITORY=<checkout> -P check.cmake")
endif()
if(NOT BUILD)
    set(BUILD ${CMAKE_CURRENT_LIST_DIR}/build)
endif()
if(NOT LISTS)
    set(LISTS ${CMAKE_CURRENT_LIST_DIR})
endif()
get_filename_component(REPOSITORY ${REPOSITORY} ABSOLUTE)

execute_process(COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_LIST_DIR} -B ${BUILD}
    OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} --build ${BUILD} --config Release --target neutral-core
    COMMAND_ERROR_IS_FATAL ANY)

if(AGAINST_MAIN)
    set(mode --main)
endif()
execute_process(COMMAND ${BUILD}/bin/neutral-core check ${REPOSITORY} ${LISTS} ${mode} RESULT_VARIABLE answer)
if(NOT answer EQUAL 0)
    message(FATAL_ERROR "neutral-core refused ${REPOSITORY}")
endif()
