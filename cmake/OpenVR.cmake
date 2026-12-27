set(OPENVR_ROOT "" CACHE PATH "Local checkout of Valve OpenVR 2.15.6 (optional)")
if(NOT OPENVR_ROOT)
  include(FetchContent)
  FetchContent_Declare(valve_openvr
    GIT_REPOSITORY https://github.com/ValveSoftware/openvr.git
    GIT_TAG 0924064316de3effbcd1acf1e309182a2deb1c05
    GIT_SUBMODULES ""
    SOURCE_SUBDIR no-cmake-build)
  FetchContent_MakeAvailable(valve_openvr)
  set(OPENVR_ROOT "${valve_openvr_SOURCE_DIR}")
endif()

string(TOLOWER "${CMAKE_SYSTEM_PROCESSOR}" cpu)
if(cpu MATCHES "^(aarch64|arm64)$" AND CMAKE_SIZEOF_VOID_P EQUAL 8)
  set(abi linuxarm64)
elseif(cpu MATCHES "^(x86_64|amd64|i.86|x86)$")
  if(CMAKE_SIZEOF_VOID_P EQUAL 8)
    set(abi linux64)
  else()
    set(abi linux32)
  endif()
else()
  message(FATAL_ERROR "Unsupported Linux target ${cpu}")
endif()
set(loader "${OPENVR_ROOT}/bin/${abi}/libopenvr_api.so")
add_library(openvr SHARED IMPORTED)
set_target_properties(openvr PROPERTIES IMPORTED_LOCATION "${loader}"
  IMPORTED_NO_SONAME TRUE INTERFACE_INCLUDE_DIRECTORIES "${OPENVR_ROOT}/headers")
