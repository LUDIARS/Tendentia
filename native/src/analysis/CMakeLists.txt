tendentia_add_unit(analysis
  SOURCES amount.cpp analysis_store.cpp analysis_worker.cpp daily_run.cpp headline.cpp day_list.cpp outlook.cpp
          stay.cpp topics.cpp trend_day.cpp
  LINK tendentia_store tendentia_support tendentia_trend tendentia_trend_store lapilli::sqlite portus::web)
tendentia_add_test(analysis topics)
tendentia_add_test(analysis forecast)
tendentia_add_test(analysis daily_run)
