# Native audio and GUI dependencies are constrained at Linux startup. Keep IP
# clients, downloaders and listeners out of the application source on every OS.
# This source check complements the kernel filter and does not inspect binaries.
file(GLOB_RECURSE sources "${ROOT}/src/*" "${ROOT}/include/datapump/*")
foreach(source IN LISTS sources)
  # These implement the native boundary, the stricter pipe worker, and the
  # private local audio-helper handshake respectively.
  if(source STREQUAL "${ROOT}/src/native_offline.cpp"
      OR source STREQUAL "${ROOT}/src/native_offline_policy.hpp"
      OR source STREQUAL "${ROOT}/src/host/sandbox.cpp"
      OR source STREQUAL "${ROOT}/src/audio_entropy_process.cpp")
    continue()
  endif()
  file(READ "${source}" body)
  if(body MATCHES "(sys/socket[.]h|netinet/|arpa/inet[.]h|winsock2?[.]h|ws2tcpip[.]h|netdb[.]h|curl/curl[.]h|boost/asio|winhttp[.]h|wininet[.]h|AF_INET6?|AF_PACKET|AF_NETLINK|WSAStartup|WinHttpOpen|InternetOpen|curl_easy_init)"
      OR body MATCHES "(^|[^a-zA-Z_])(socket|socketpair|getaddrinfo|gethostbyname|sendto|recvfrom)[ \t\n]*[(]")
    message(FATAL_ERROR "Native application IP/network API outside its offline boundary: ${source} [${CMAKE_MATCH_0}]")
  endif()
endforeach()
