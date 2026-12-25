tendentia_add_unit(store
  SOURCES connection_pool.cpp database.cpp schema.cpp
  LINK tendentia_support lapilli::sqlite)
tendentia_add_test(store schema)
