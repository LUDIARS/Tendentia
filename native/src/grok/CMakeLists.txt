tendentia_add_unit(grok
  SOURCES concordia_launcher.cpp grok_job.cpp job_run.cpp
  LINK tendentia_support portus::portus portus::web)
tendentia_add_test(grok grok)
