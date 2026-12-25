# Tendentia の C++ 版。計画は spec/plan/cpp-port.md
#   cmake --preset verify && cmake --build --preset verify && ctest --preset verify
cmake_minimum_required(VERSION 3.24)

# 版は /health が返す。Node 版の package.json の version と揃える
project(tendentia_native VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
if(WIN32)
  set(LUDIARS_CXX_MSVC_CONFORMANCE ON)
endif()
include(cmake/LudiarsCxxBaseline.cmake)
include(cmake/dependencies.cmake)
include(cmake/TendentiaTargets.cmake)
include(CTest)

if(BUILD_TESTING)
  add_subdirectory(testing)
endif()
add_subdirectory(src/support)
add_subdirectory(src/store)
add_subdirectory(src/trend)
add_subdirectory(src/trend_store)
add_subdirectory(src/trend_source)
add_subdirectory(src/crawl)
add_subdirectory(src/access)
add_subdirectory(src/grok)
add_subdirectory(src/login)
add_subdirectory(src/replica)
add_subdirectory(src/runtime)
add_subdirectory(src/screens)
add_subdirectory(src/transfer)
add_subdirectory(src/app)

ludiars_cxx_check_targets(PREFIX tendentia_ MODE WARNING)
