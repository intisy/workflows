# What a run of each day judges, with names.txt and layers.txt out of the folder LISTS:
#   cmake -DLISTS=<folder> -DCORES="<owner>/<repo> ..." [-DBUILD=<folder>] -P daily.cmake   both long-lived branches of core repos
#   cmake -DLISTS=<folder> [-DBUILD=<folder>] -P daily.cmake                                the uses.txt of every repo that has one
if(NOT LISTS)
    message(FATAL_ERROR "name the folder of the lists: cmake -DLISTS=<folder> -P daily.cmake")
endif()
get_filename_component(LISTS ${LISTS} ABSOLUTE)
include(${CMAKE_CURRENT_LIST_DIR}/common.cmake)

list_repos(${LISTS})
if(DEFINED CORES)
    separate_arguments(cores UNIX_COMMAND "${CORES}")
    run_neutral(cores ${LISTS} ${RUN}/listing.txt ${SERVER} ${RUN}/users ${cores})
else()
    run_neutral(users ${LISTS} ${RUN}/listing.txt ${SERVER} ${RUN}/users)
endif()
