# The double-click installer (v0.19.0). A small project of its own: it is built AFTER the plug-in was
# tested, by scripts/Make-Installer.ps1, and it never compiles or changes the plug-in.
cmake_minimum_required(VERSION 3.22)
project(PnordeSetup LANGUAGES CXX RC)
foreach(needed PNORDE_SETUP_BINARY PNORDE_SETUP_INFO PNORDE_SETUP_NOTICES PNORDE_SETUP_SHA256 PNORDE_SETUP_VERSION
        PNORDE_SETUP_APP PNORDE_SETUP_APP_SHA256 PNORDE_SETUP_LV2 PNORDE_SETUP_LV2_SHA256)
    if(NOT ${needed})
        message(FATAL_ERROR "${needed} is missing. Please use scripts/Make-Installer.ps1.")
    endif()
endforeach()
# PNORDE MIDI CABLE: the folder with the three files of its MIDI port. May be empty.
set(PNORDE_SETUP_PORT_LINES "")
set(_port_hashes "nullptr, nullptr, nullptr")
if(PNORDE_SETUP_PORT)
    set(PNORDE_SETUP_PORT_LINES "9 RCDATA \"${PNORDE_SETUP_PORT}/PnordeMidiCable.dll\"\n10 RCDATA \"${PNORDE_SETUP_PORT}/Windows.Devices.Midi2.dll\"\n11 RCDATA \"${PNORDE_SETUP_PORT}/Windows.Devices.Midi2.pri\"")
    set(_port_hashes "")
    foreach(_file PnordeMidiCable.dll Windows.Devices.Midi2.dll Windows.Devices.Midi2.pri)
        file(SHA256 "${PNORDE_SETUP_PORT}/${_file}" _hash)
        string(TOUPPER "${_hash}" _hash)
        string(APPEND _port_hashes "\"${_hash}\", ")
    endforeach()
endif()
string(REPLACE "." "," PNORDE_SETUP_VERSION_COMMAS "${PNORDE_SETUP_VERSION}.0")
configure_file(PnordeSetup.rc.in "${CMAKE_BINARY_DIR}/PnordeSetup.rc" @ONLY)
file(WRITE "${CMAKE_BINARY_DIR}/PnordeSetupInfo.h.new"
    "#pragma once\nconstexpr const wchar_t* pnordeVersion = L\"${PNORDE_SETUP_VERSION}\";\nconstexpr const char* pnordeSha256 = \"${PNORDE_SETUP_SHA256}\";\nconstexpr const char* pnordeAppSha256 = \"${PNORDE_SETUP_APP_SHA256}\";\nconstexpr const char* pnordeLv2Sha256 = \"${PNORDE_SETUP_LV2_SHA256}\";\nconstexpr const char* pnordePortSha256[3] { ${_port_hashes} };\n")
configure_file("${CMAKE_BINARY_DIR}/PnordeSetupInfo.h.new" "${CMAKE_BINARY_DIR}/PnordeSetupInfo.h" COPYONLY)
add_executable(PnordeSetup WIN32 PnordeSetup.cpp "${CMAKE_BINARY_DIR}/PnordeSetup.rc" PnordeSetup.manifest)
target_compile_definitions(PnordeSetup PRIVATE UNICODE _UNICODE)
target_compile_features(PnordeSetup PRIVATE cxx_std_17)
target_include_directories(PnordeSetup PRIVATE "${CMAKE_BINARY_DIR}")
set_property(TARGET PnordeSetup PROPERTY MSVC_RUNTIME_LIBRARY "MultiThreaded")      # needs nothing else on the computer
set_source_files_properties("${CMAKE_BINARY_DIR}/PnordeSetup.rc" PROPERTIES
    OBJECT_DEPENDS "${PNORDE_SETUP_BINARY};${PNORDE_SETUP_INFO};${PNORDE_SETUP_NOTICES};${PNORDE_SETUP_APP};${PNORDE_SETUP_LV2}/manifest.ttl;${PNORDE_SETUP_PORT}")
target_compile_options(PnordeSetup PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/utf-8 /W4>)
# For trying out the window without touching this computer: -DPNORDE_SETUP_TEST_FOLDER=<an empty folder>
if(PNORDE_SETUP_TEST_FOLDER)
    target_compile_definitions(PnordeSetup PRIVATE "PNORDE_SETUP_TEST_FOLDER=L\"${PNORDE_SETUP_TEST_FOLDER}\"")
endif()
target_link_libraries(PnordeSetup PRIVATE comctl32 shell32 ole32 advapi32 user32 bcrypt)
# DEPENDENTLOADFLAG 0x800: Windows takes its own libraries only from its own folder.
target_link_options(PnordeSetup PRIVATE /DEPENDENTLOADFLAG:0x800 /MANIFESTUAC:NO)
