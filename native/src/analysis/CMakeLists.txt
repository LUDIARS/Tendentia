tendentia_add_unit(analysis
  SOURCES amount.cpp analysis_store.cpp analysis_worker.cpp cause.cpp cause_store.cpp daily_run.cpp headline.cpp day_list.cpp outlook.cpp
          private_text.cpp source_book.cpp stay.cpp topics.cpp trend_day.cpp
  LINK tendentia_store tendentia_support tendentia_trend tendentia_trend_store lapilli::sqlite portus::portus portus::web)
tendentia_add_test(analysis topics)
tendentia_add_test(analysis forecast)
tendentia_add_test(analysis daily_run)
tendentia_add_test(analysis cause)
