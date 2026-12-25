# The one command that judges the last commit of a checkout by its released.txt:
#   cmake -DREPOSITORY=<checkout> [-DCOMMAND=check|against|record] [-DRELEASE=<file>] [-DBUILD=<folder>] -P check.cmake
if(NOT REPOSITORY)
    message(FATAL_ERROR "name the checkout to judge: cmake -DREPOSITORY=<checkout> -P check.cmake")
endif()
if(NOT COMMAND)
    set(COMMAND check)
endif()
if(NOT BUILD)
    set(BUILD ${CMAKE_CURRENT_LIST_DIR}/build)
endif()
get_filename_component(REPOSITORY ${REPOSITORY} ABSOLUTE)

execute_process(COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_LIST_DIR} -B ${BUILD}
    OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} --build ${BUILD} --config Release --target released-numbers
    COMMAND_ERROR_IS_FATAL ANY)

execute_process(COMMAND ${BUILD}/bin/released-numbers ${COMMAND} ${REPOSITORY} ${RELEASE} RESULT_VARIABLE answer)
if(NOT answer EQUAL 0)
    message(FATAL_ERROR "released-numbers refused ${REPOSITORY}")
endif()
