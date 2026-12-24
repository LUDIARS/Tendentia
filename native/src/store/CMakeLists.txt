tendentia_add_unit(store
  SOURCES database.cpp schema.cpp
  LINK tendentia_support lapilli::sqlite)
tendentia_add_test(store schema)
