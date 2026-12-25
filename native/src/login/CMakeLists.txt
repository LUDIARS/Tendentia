tendentia_add_unit(login
  SOURCES cernere_client.cpp login_config.cpp pending_logins.cpp sessions.cpp
  LINK tendentia_access tendentia_support portus::portus portus::web)
