# The one command that judges a checkout: cmake -DREPOSITORY=<checkout> [-DRECORD=ON] [-DBUILD=<folder>] -P check.cmake
if(NOT REPOSITORY)
    message(FATAL_ERROR "name the checkout to judge: cmake -DREPOSITORY=<checkout> -P check.cmake")
endif()
if(NOT BUILD)
    set(BUILD ${CMAKE_CURRENT_LIST_DIR}/build)
endif()
get_filename_component(REPOSITORY ${REPOSITORY} ABSOLUTE)

execute_process(COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_LIST_DIR} -B ${BUILD}
    OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} --build ${BUILD} --config Release --target neutral-core
    COMMAND_ERROR_IS_FATAL ANY)

if(RECORD)
    set(mode --record)
endif()
execute_process(COMMAND ${BUILD}/bin/neutral-core ${REPOSITORY} ${CMAKE_CURRENT_LIST_DIR} ${mode}
    RESULT_VARIABLE answer)
if(NOT answer EQUAL 0)
    message(FATAL_ERROR "neutral-core refused ${REPOSITORY}")
endif()
