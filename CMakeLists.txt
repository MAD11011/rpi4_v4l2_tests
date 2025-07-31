cmake_minimum_required(VERSION 3.15...4.0)


project(
  pi_v4l2
  LANGUAGES CXX)

add_executable(v4l2pi src/main.cpp)

target_link_libraries(v4l2pi PRIVATE v4l2 mediactl)






