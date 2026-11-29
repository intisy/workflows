cmake_minimum_required(VERSION 3.19)
project(self_test_two_shared C)
add_library(self_test_first SHARED ../target.c)
add_library(self_test_second SHARED ../target.c)
