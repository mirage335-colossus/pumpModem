# Keep radio control and orbit acquisition local even on hosts that permit
# networking. This is a source boundary check, not an OS sandbox.
file(GLOB_RECURSE sources "${ROOT}/src/tunnel/*" "${ROOT}/include/datapump/tunnel/*"
     "${ROOT}/src/gui/tunnel/*" "${ROOT}/tests/test_tunnel*.cpp"
     "${ROOT}/src/satellite/*" "${ROOT}/include/datapump/satellite/*"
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

# The digipeater writer is unique to Tunnel. The raw analog receiver and
# reassembly modules must not depend on an outer frame or packet library.
file(GLOB_RECURSE production "${ROOT}/src/*.cpp" "${ROOT}/src/*.hpp"
     "${ROOT}/include/datapump/*.hpp")
foreach(source IN LISTS production)
  if(source MATCHES "/src/(tunnel/(transmit|simulation)|gui/tunnel/session)[.]cpp$")
    continue()
  endif()
  file(READ "${source}" body)
  if(body MATCHES "tunnel/transmit[.]hpp|tunnel::transmit[ \t\n]*[(]")
    message(FATAL_ERROR "Tunnel framing must stay in the TX and simulated regeneration paths: ${source}")
  endif()
  if(source MATCHES "/tunnel/(receiver|sideband|tracking|symbols|stream|security)[.](hpp|cpp)$"
      AND body MATCHES "(#include[^\n]*(ax25|aprs|hdlc|kiss)|framed_bits[(]|parse_frame[(]|decode_frame[(]|[.]fcs[(])")
    message(FATAL_ERROR "Tunnel reception must use only fixed analog payload symbols: ${source}")
  endif()
endforeach()
