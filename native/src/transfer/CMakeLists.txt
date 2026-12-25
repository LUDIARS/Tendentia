tendentia_add_unit(transfer
  SOURCES bundle_file.cpp commands.cpp data_bundle.cpp
  LINK tendentia_store tendentia_support tendentia_trend_store portus::portus)
tendentia_add_test(transfer transfer)
