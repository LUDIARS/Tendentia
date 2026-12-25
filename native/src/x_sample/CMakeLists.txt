tendentia_add_unit(x_sample
  SOURCES estimate.cpp profile_words.cpp tally.cpp x_client.cpp x_desk.cpp x_settings.cpp x_store.cpp x_worker.cpp
  LINK tendentia_analysis tendentia_audience tendentia_support lapilli::sqlite portus::portus portus::web)
tendentia_add_test(x_sample profiles)
tendentia_add_test(x_sample taking)
