cmake_minimum_required(VERSION 3.19)
project(self_test_no_shared C)
add_library(self_test_static STATIC ../target.c)
