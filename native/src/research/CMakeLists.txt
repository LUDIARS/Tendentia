tendentia_add_unit(research
  SOURCES answer_check.cpp claude_writer.cpp context_note.cpp desk.cpp page_proof.cpp plan.cpp research_settings.cpp research_store.cpp research_worker.cpp
  LINK Lapilli::one_shot tendentia_analysis tendentia_grok tendentia_support tendentia_trend tendentia_x_sample lapilli::sqlite portus::portus portus::web)
tendentia_add_test(research answers)
tendentia_add_test(research desk)
tendentia_add_test(research worker)
