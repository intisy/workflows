# The one command that judges a checkout, its uncommitted files included:
#   cmake -DREPOSITORY=<checkout> -DNAMES=<owner>/<repo> [-DAGAINST_MAIN=ON] [-DBUILD=<folder>] -P check.cmake
# NAMES is the repo whose main holds names.txt and layers.txt; -DLISTS=<folder> reads them from a folder instead.
if(NOT REPOSITORY)
    message(FATAL_ERROR "name the checkout to judge: cmake -DREPOSITORY=<checkout> -DNAMES=<owner>/<repo> -P check.cmake")
endif()
get_filename_component(REPOSITORY ${REPOSITORY} ABSOLUTE)
include(${CMAKE_CURRENT_LIST_DIR}/common.cmake)

if(NOT LISTS)
    set(LISTS ${RUN}/names)
    execute_process(COMMAND ${NEUTRAL} names "${NAMES}" "$ENV{GITHUB_REPOSITORY}" "$ENV{HEAD_REPOSITORY}" ${SERVER} ${LISTS}
        RESULT_VARIABLE answer)
    if(NOT answer EQUAL 0)
        message(FATAL_ERROR "the neutral check refused, for what stands above")
    endif()
endif()
if(AGAINST_MAIN)
    set(mode --main)
endif()
list_repos(${LISTS} ${REPOSITORY} ${mode})
run_neutral(check ${REPOSITORY} ${LISTS} ${RUN}/listing.txt ${SERVER} ${RUN}/users ${mode})
