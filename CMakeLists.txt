cmake_minimum_required(VERSION 3.15)
project(esfm4v VERSION 1.0.5 LANGUAGES C CXX)
if(MSVC)
  # Standalone deployment, without a separate Visual C++ runtime install.
  set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
endif()
# Generate the embedded arrays directly from the bank files supplied in this
# repository. No Python, resource compiler or external download is required.
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_CURRENT_SOURCE_DIR}/esfm_banks/bnk_common.bin"
    "${CMAKE_CURRENT_SOURCE_DIR}/esfm_banks/bnk_NT4.bin")
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/esfm_banks/bnk_common.bin" ESFM_COMMON_BANK HEX)
file(READ "${CMAKE_CURRENT_SOURCE_DIR}/esfm_banks/bnk_NT4.bin" ESFM_NT4_BANK HEX)
string(REGEX REPLACE "(..)" "0x\\1," ESFM_COMMON_BANK "${ESFM_COMMON_BANK}")
string(REGEX REPLACE "(..)" "0x\\1," ESFM_NT4_BANK "${ESFM_NT4_BANK}")
configure_file(esfm/embedded_banks.h.in generated/embedded_banks.h @ONLY)
set(ESFM_ENGINE_SOURCES esfm/ESFMu/esfm.c esfm/ESFMu/esfm_registers.c
    esfm/ESFMSynth.cpp esfm/natv.cpp)
add_library(esfm4v SHARED ${ESFM_ENGINE_SOURCES} esfm/c_interface.cpp)
target_compile_definitions(esfm4v PRIVATE ESFM4V_BUILD)
target_compile_features(esfm4v PRIVATE c_std_99 cxx_std_11)
target_include_directories(esfm4v PUBLIC esfm)
target_include_directories(esfm4v PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
if(MSVC)
  # Stable, undecorated cdecl names for the Delphi loader in x86 and x64.
  target_sources(esfm4v PRIVATE esfm/esfm4v.def)
endif()
include(CTest)
if(BUILD_TESTING)
  add_executable(esfm4v_tests tests/esfm4v_tests.cpp)
  target_compile_features(esfm4v_tests PRIVATE cxx_std_11)
  target_link_libraries(esfm4v_tests PRIVATE esfm4v)
  set(ESFM_TEST_BANK_DIR "${CMAKE_CURRENT_SOURCE_DIR}/esfm_banks" CACHE PATH "Directory containing the ESS reference banks")
  add_test(NAME esfm4v_tests COMMAND esfm4v_tests "${ESFM_TEST_BANK_DIR}")
  # Test internal allocation/pitch invariants without exporting C++ DLL symbols.
  add_executable(esfm4v_state_tests tests/esfm4v_state_tests.cpp ${ESFM_ENGINE_SOURCES})
  target_compile_features(esfm4v_state_tests PRIVATE c_std_99 cxx_std_11)
  target_include_directories(esfm4v_state_tests PRIVATE esfm "${CMAKE_CURRENT_BINARY_DIR}/generated")
  add_test(NAME esfm4v_state_tests COMMAND esfm4v_state_tests)
endif()
install(TARGETS esfm4v RUNTIME DESTINATION . LIBRARY DESTINATION .)
install(FILES esfm/esfm4v.h DESTINATION include)
