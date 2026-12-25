# The one command that builds released-numbers and runs it:
#   cmake -DREPOSITORY=<checkout> [-DBUILD=<folder>] -P check.cmake
#   cmake -DBEFORE=<last release> "-DREPOSITORIES=<checkout>;<checkout>" [-DVERDICTS=<file>] [-DBUILD=<folder>] -P check.cmake
#   cmake -DAFTER=<release> "-DREPOSITORIES=<checkout>;<checkout>" [-DBUILD=<folder>] -P check.cmake
if(BEFORE AND REPOSITORIES)
    set(arguments before ${BEFORE} ${REPOSITORIES})
elseif(AFTER AND REPOSITORIES)
    set(arguments after ${AFTER} ${REPOSITORIES})
elseif(REPOSITORY)
    set(arguments check ${REPOSITORY})
else()
    message(FATAL_ERROR "name the checkout to judge: cmake -DREPOSITORY=<checkout> -P check.cmake")
endif()
if(NOT BUILD)
    set(BUILD ${CMAKE_CURRENT_LIST_DIR}/build)
endif()

execute_process(COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_LIST_DIR} -B ${BUILD}
    OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} --build ${BUILD} --config Release --target released-numbers
    OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)

if(VERDICTS)
    set(output OUTPUT_FILE ${VERDICTS})
endif()
execute_process(COMMAND ${BUILD}/bin/released-numbers ${arguments} RESULT_VARIABLE answer ${output})
if(NOT answer EQUAL 0)
    message(FATAL_ERROR "released-numbers refused")
endif()
