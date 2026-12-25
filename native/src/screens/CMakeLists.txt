tendentia_add_unit(screens
  SOURCES list_screen.cpp look.cpp map_layout.cpp map_presets.cpp map_screen.cpp outlook_screen.cpp page.cpp settings_screen.cpp tendency_screen.cpp treemap.cpp
  LINK tendentia_analysis tendentia_audience tendentia_research tendentia_support tendentia_trend tendentia_trend_store tendentia_x_sample portus::portus portus::web)
tendentia_add_test(screens screens)
