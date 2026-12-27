cmake_minimum_required(VERSION 3.20)
project(psl_embedding_example LANGUAGES CXX)

find_package(PSL CONFIG REQUIRED)
add_executable(embed_psl main.cpp)
target_compile_features(embed_psl PRIVATE cxx_std_20)
target_link_libraries(embed_psl PRIVATE PSL::psl_core)

