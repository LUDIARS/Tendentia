tendentia_add_unit(trend_source
  SOURCES feed.cpp fetch_source.cpp json_rankings.cpp ranking_builder.cpp
  LINK tendentia_support tendentia_trend portus::portus portus::web)
tendentia_add_test(trend_source rankings)
