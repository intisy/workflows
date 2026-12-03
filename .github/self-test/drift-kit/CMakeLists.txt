cmake_minimum_required(VERSION 3.19)
project(self_test_drift_kit NONE)

foreach(program weivel-names weivel-parity)
    file(COPY ${CMAKE_CURRENT_SOURCE_DIR}/programs/${program} DESTINATION ${CMAKE_BINARY_DIR}/bin
         FILE_PERMISSIONS OWNER_READ OWNER_WRITE OWNER_EXECUTE GROUP_READ GROUP_EXECUTE WORLD_READ WORLD_EXECUTE)
endforeach()
