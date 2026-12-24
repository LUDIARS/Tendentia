tendentia_add_unit(app
  SOURCES service.cpp
  LINK tendentia_runtime tendentia_store)
tendentia_add_test(app service)

add_executable(tendentia_server main.cpp)
set_target_properties(tendentia_server PROPERTIES OUTPUT_NAME tendentia-server)
tendentia_configure(tendentia_server)
target_link_libraries(tendentia_server PRIVATE tendentia_app)
target_compile_definitions(tendentia_server PRIVATE TENDENTIA_APP_VERSION="${PROJECT_VERSION}")
