tendentia_add_unit(support
  SOURCES command_options.cpp environment.cpp file_text.cpp json_row.cpp path_text.cpp utc_time.cpp
  LINK portus::portus)
tendentia_add_test(support expected)
tendentia_add_test(support support_concepts)
tendentia_add_test(support command_options)
