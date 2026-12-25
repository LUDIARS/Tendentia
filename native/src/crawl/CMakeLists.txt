tendentia_add_unit(crawl
  SOURCES crawl.cpp crawl_worker.cpp host_pacer.cpp
  LINK tendentia_store tendentia_trend_source tendentia_trend_store)
tendentia_add_test(crawl crawl)
