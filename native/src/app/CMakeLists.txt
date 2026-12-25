tendentia_add_unit(app
  SOURCES pages.cpp personal.cpp reply.cpp screen_api.cpp service.cpp session_api.cpp sync_export_route.cpp trend_api.cpp view_cache.cpp
  LINK tendentia_access tendentia_analysis tendentia_crawl tendentia_login tendentia_replica tendentia_research tendentia_runtime tendentia_screens tendentia_store tendentia_trend tendentia_trend_store)
tendentia_add_test(app service)
tendentia_add_test(app login)

add_executable(tendentia_server main.cpp)
set_target_properties(tendentia_server PROPERTIES OUTPUT_NAME tendentia-server)
tendentia_configure(tendentia_server)
target_link_libraries(tendentia_server PRIVATE tendentia_app tendentia_morning tendentia_transfer)
if(WIN32)
  target_sources(tendentia_server PRIVATE windows/utf8_code_page.manifest)
endif()
target_compile_definitions(tendentia_server PRIVATE TENDENTIA_APP_VERSION="${PROJECT_VERSION}")
