tendentia_add_unit(trend_store
  SOURCES clicks.cpp overview.cpp settings.cpp snapshots.cpp stored_rows.cpp tendency.cpp
  LINK tendentia_support tendentia_trend lapilli::sqlite)
tendentia_add_test(trend_store trend_store LINK tendentia_store)
