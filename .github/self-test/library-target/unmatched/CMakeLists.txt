cmake_minimum_required(VERSION 3.19)
project(self_test_unmatched C)
add_library(self_test_unmatched SHARED ../target.c)
set_target_properties(self_test_unmatched PROPERTIES SUFFIX .bin)
