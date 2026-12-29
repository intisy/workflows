# The token lists repos and may be one that writes, so only that request gets it.
set(token "$ENV{GH_TOKEN}")
unset(ENV{GH_TOKEN})

# Builds the check into BUILD and gives what both entries need: RUN, a new folder for one run, run_neutral() and list_repos().
if(NOT BUILD)
    set(BUILD ${CMAKE_CURRENT_LIST_DIR}/build)
endif()
get_filename_component(BUILD ${BUILD} ABSOLUTE)
if(NOT SERVER)
    set(SERVER $ENV{GITHUB_SERVER_URL})
endif()
if(NOT SERVER)
    set(SERVER https://github.com)
endif()
set(NEUTRAL ${BUILD}/bin/neutral)
set(RUN ${BUILD}/run)

execute_process(COMMAND ${CMAKE_COMMAND} -S ${CMAKE_CURRENT_LIST_DIR} -B ${BUILD}
    OUTPUT_QUIET COMMAND_ERROR_IS_FATAL ANY)
execute_process(COMMAND ${CMAKE_COMMAND} --build ${BUILD} --config Release --target neutral
    COMMAND_ERROR_IS_FATAL ANY)
file(REMOVE_RECURSE ${RUN})
file(MAKE_DIRECTORY ${RUN})
file(WRITE ${RUN}/listing.txt "")

# Runs the check with the arguments and stops the script where it refuses.
macro(run_neutral)
    execute_process(COMMAND ${NEUTRAL} ${ARGN} RESULT_VARIABLE answer)
    if(NOT answer EQUAL 0)
        message(FATAL_ERROR "the neutral check refused, for what stands above")
    endif()
endmacro()

# Lists the public repos of the organizations to look in, none where a checkout is given that offers nothing new. An organization
# whose listing fails is left out, and the check refuses a listing without it.
function(list_repos)
    execute_process(COMMAND ${NEUTRAL} organizations ${ARGN}
        OUTPUT_VARIABLE organizations RESULT_VARIABLE answer)
    if(NOT answer EQUAL 0)
        message(FATAL_ERROR "the neutral check refused, for what stands above")
    endif()
    separate_arguments(organizations UNIX_COMMAND "${organizations}")
    foreach(organization IN LISTS organizations)
        set(ENV{GH_TOKEN} "${token}")
        execute_process(COMMAND gh api --paginate "orgs/${organization}/repos?type=public&per_page=100"
            --jq ".[] | [.full_name, .archived, .fork] | @tsv" OUTPUT_VARIABLE repos RESULT_VARIABLE answer)
        unset(ENV{GH_TOKEN})
        if(answer EQUAL 0)
            file(APPEND ${RUN}/listing.txt "${repos}")
        endif()
    endforeach()
endfunction()
