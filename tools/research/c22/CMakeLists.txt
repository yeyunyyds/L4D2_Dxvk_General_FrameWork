cmake_minimum_required(VERSION 3.20)
project(C22 LANGUAGES CXX)
add_executable(check check.cpp)
target_compile_features(check PRIVATE cxx_std_17)
