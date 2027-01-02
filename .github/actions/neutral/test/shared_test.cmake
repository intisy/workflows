# Proves what the shared workflow's entry judges: cmake -DBUILD=<the build> -DWORK=<folder> -P shared_test.cmake
get_filename_component(entry ${CMAKE_CURRENT_LIST_DIR}/../shared.cmake ABSOLUTE)
set(repository ${WORK}/judged)
set(lists ${WORK}/served/acme/lists.git)

function(git_in folder)
    execute_process(COMMAND git -C ${folder} -c user.name=test -c user.email=test@example.invalid -c core.hooksPath=none
        -c core.autocrlf=false -c commit.gpgsign=false ${ARGN}
        OUTPUT_VARIABLE printed OUTPUT_STRIP_TRAILING_WHITESPACE COMMAND_ERROR_IS_FATAL ANY)
    set(printed "${printed}" PARENT_SCOPE)
endfunction()

function(start_repository folder)
    file(MAKE_DIRECTORY ${folder})
    git_in(${folder} init -q -b main)
endfunction()

function(commit_file folder name text)
    file(WRITE ${folder}/${name} "${text}")
    git_in(${folder} add -A)
    git_in(${folder} commit -q -m change)
endfunction()

function(expect_judged wanted label)
    execute_process(COMMAND ${CMAKE_COMMAND} -E env --unset=GH_TOKEN GITHUB_SERVER_URL=${WORK}/served NAULA_CI_LOGIN=made-up
        ${CMAKE_COMMAND} -DBUILD=${BUILD}/shared -P ${entry} acme/lists
        WORKING_DIRECTORY ${repository} RESULT_VARIABLE answer OUTPUT_VARIABLE said ERROR_VARIABLE said)
    if((wanted STREQUAL "passes" AND NOT answer EQUAL 0) OR (wanted STREQUAL "is refused" AND NOT said MATCHES "than on main"))
        message(FATAL_ERROR "${label} ${wanted}, and this was said:\n${said}")
    endif()
endfunction()

file(REMOVE_RECURSE ${WORK})
start_repository(${repository})
file(WRITE ${repository}/repo.json "{}\n")
commit_file(${repository} code.txt "one acmebot\n")
git_in(${repository} rev-parse HEAD)
start_repository(${lists})
file(WRITE ${lists}/names.txt "base letters acmebot\n")
commit_file(${lists} layers.txt "layer base\nrepo base git:${printed} acme/core core\nlook one\n")

git_in(${repository} branch development)
git_in(${repository} branch topic)
commit_file(${repository} code.txt "one\n")
git_in(${repository} update-ref refs/remotes/origin/main HEAD)
expect_judged("passes" "main as it is")
git_in(${repository} checkout -q topic)
expect_judged("passes" "a branch that holds what it was cut from")
git_in(${repository} checkout -q development)
expect_judged("is refused" "a development that brings back what main gave up")
git_in(${repository} checkout -q main)
file(WRITE ${repository}/code.txt "one acmebot\n")
expect_judged("is refused" "a file a job wrote and nobody committed")
