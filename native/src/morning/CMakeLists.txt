tendentia_add_unit(morning
  SOURCES audience_transition.cpp commands.cpp continuity.cpp daily_report.cpp doc_sections.cpp evidence_sites.cpp grid_widget.cpp next_day.cpp report_schedule.cpp report_summary.cpp report_terms.cpp report_text.cpp report_writer.cpp summary_json.cpp
  LINK tendentia_analysis tendentia_store tendentia_support tendentia_trend tendentia_trend_store lapilli::sqlite portus::portus portus::web)
tendentia_add_test(morning summary)
tendentia_add_test(morning audience)
tendentia_add_test(morning report)
