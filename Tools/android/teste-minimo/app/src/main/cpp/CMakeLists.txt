cmake_minimum_required(VERSION 3.22.1)
project(vertexteste CXX)

add_library(vertexteste SHARED teste.cpp)
target_compile_features(vertexteste PRIVATE cxx_std_20)
target_link_libraries(vertexteste PRIVATE android log)
