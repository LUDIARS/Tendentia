tendentia_add_unit(access
  SOURCES cf_access.cpp entrance.cpp gate.cpp rsa_signature.cpp same_machine.cpp
  LINK tendentia_support portus::portus portus::web OpenSSL::Crypto)
if(WIN32)
  target_link_libraries(tendentia_access PRIVATE ws2_32)
endif()
tendentia_add_test(access gate)
tendentia_add_test(access cf_access)
