# Keep radio control and orbit acquisition local even on hosts that permit
# networking. This is a source boundary check, not an OS sandbox.
file(GLOB_RECURSE sources "${ROOT}/src/satellite/*" "${ROOT}/include/datapump/satellite/*"
     "${ROOT}/tools/orbit_update.cpp"
     "${ROOT}/src/gui/recovery/*" "${ROOT}/src/legacy/ft4_recovery.cpp"
     "${ROOT}/include/datapump/legacy/ft4_recovery.hpp" "${ROOT}/tests/test_gui_recovery*.cpp"
     "${ROOT}/tests/test_legacy_ft4_recovery.cpp"
     "${ROOT}/src/gui/legacy/satellite*" "${ROOT}/src/gui/legacy/console_rig*" "${ROOT}/src/gui/matrix/ic7100*"
     "${ROOT}/src/gui/matrix/satellite*" "${ROOT}/src/gui/satellite*"
     "${ROOT}/third_party/sgp4/*.cpp" "${ROOT}/third_party/sgp4/*.h"
     "${ROOT}/tests/test_satellite*.cpp")
foreach(source IN LISTS sources)
  file(READ "${source}" body)
  if(body MATCHES "(sys/socket|netinet/|arpa/inet|winsock|ws2tcpip|netdb[.]h|asio[./]|curl[./]|winhttp|wininet|rigctld|\"https?://|127[.]0[.]0[.]1|AF_INET|AF_UNIX)"
     OR body MATCHES "(^|[^a-zA-Z_])(socket|connect|listen|accept4|bind|getaddrinfo|sendto|recvfrom|popen|system|CreateProcess[A-Z]?|ShellExecute[A-Z]?)[ \t\n]*[(]")
    message(FATAL_ERROR "Satellite features must use only local data and direct serial control: ${source} [${CMAKE_MATCH_0}]")
  endif()
endforeach()
