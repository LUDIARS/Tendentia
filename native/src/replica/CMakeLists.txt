tendentia_add_unit(replica
  SOURCES puller.cpp sync_export.cpp sync_import.cpp
  LINK tendentia_store tendentia_support tendentia_trend_store portus::portus)
tendentia_add_test(replica replica)
