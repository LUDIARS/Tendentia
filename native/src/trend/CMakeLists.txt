tendentia_add_unit(trend
  SOURCES crawler_config.cpp default_sources.cpp highlights.cpp interest.cpp interest_shape.cpp json_text.cpp movement.cpp
          symbol_table.cpp trend_key.cpp trend_map.cpp types.cpp view_json.cpp
  LINK portus::portus portus::web)
tendentia_add_test(trend calculation)
tendentia_add_test(trend settings)
