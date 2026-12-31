cmake_minimum_required(VERSION 3.21)
include("${CMAKE_CURRENT_LIST_DIR}/SourceRevision.cmake")

datapump_source_revision("${SOURCE_ROOT}" "${GIT_EXECUTABLE}"
  _revision _source_commit _warning)
if(_warning)
  message(WARNING "${_warning}")
endif()

# CONFIGURE preserves the header timestamp on a no-op build.
file(CONFIGURE OUTPUT "${OUTPUT_HEADER}" CONTENT
  "#pragma once\n#define DATAPUMP_BUILD_REVISION \"@_revision@\"\n" @ONLY)
