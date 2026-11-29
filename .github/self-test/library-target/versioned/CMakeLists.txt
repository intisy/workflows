cmake_minimum_required(VERSION 3.19)
project(self_test_versioned C)
add_library(self_test_versioned SHARED ../target.c)
set_target_properties(self_test_versioned PROPERTIES VERSION 1.2 SOVERSION 1)
