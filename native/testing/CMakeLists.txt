# 単体テストの枠 (testing.h と main)
add_library(tendentia_testing STATIC main.cpp)
tendentia_configure(tendentia_testing)
target_include_directories(tendentia_testing PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}")
