# PNORDE MIDI CABLE on Windows: PnordeMidiCable.dll, the MIDI port "PNORDE MIDI CABLE" (see PnordeMidiCable.cpp).
# PNORDE builds and works without it. To build it, unpack Microsoft's package Windows.Devices.Midi2 (docs/BUILDING.md) and say where:
#     -DPNORDE_MIDI2=<the folder with ref\ and runtimes\>
# The result is two files in PNORDE_CABLE_OUT: our small DLL and Microsoft's. Both belong beside the plug-in file.
set(_midi2_winmd "${PNORDE_MIDI2}/ref/native/Windows.Devices.Midi2.winmd")
set(_midi2_bin "${PNORDE_MIDI2}/runtimes/win-x64/native")
foreach(_file "${_midi2_winmd}" "${_midi2_bin}/Windows.Devices.Midi2.dll" "${_midi2_bin}/Windows.Devices.Midi2.pri")
    if(NOT EXISTS "${_file}")
        message(FATAL_ERROR "PNORDE MIDI CABLE: this file of Microsoft's package is missing: ${_file}")
    endif()
endforeach()
file(GLOB _cppwinrts "C:/Program Files (x86)/Windows Kits/10/bin/10.*/x64/cppwinrt.exe")
list(SORT _cppwinrts COMPARE NATURAL ORDER DESCENDING)
list(GET _cppwinrts 0 _cppwinrt)      # the newest Windows SDK
set(_gen "${CMAKE_CURRENT_BINARY_DIR}/cppwinrt")
add_custom_command(OUTPUT "${_gen}/winrt/Windows.Devices.Midi2.h"
    COMMAND "${_cppwinrt}" -in "${_midi2_winmd}" -in sdk -out "${_gen}"
    DEPENDS "${_midi2_winmd}" COMMENT "PNORDE MIDI CABLE: headers from Microsoft's package" VERBATIM)
add_library(PnordeMidiCable MODULE PnordeMidiCable.cpp "${_gen}/winrt/Windows.Devices.Midi2.h")
target_include_directories(PnordeMidiCable PRIVATE "${_gen}")
target_compile_features(PnordeMidiCable PRIVATE cxx_std_20)
target_compile_options(PnordeMidiCable PRIVATE /bigobj /utf-8 /EHsc /W4 /O1)
target_link_libraries(PnordeMidiCable PRIVATE windowsapp)
set_target_properties(PnordeMidiCable PROPERTIES MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>"
    RUNTIME_OUTPUT_DIRECTORY "${PNORDE_CABLE_OUT}" LIBRARY_OUTPUT_DIRECTORY "${PNORDE_CABLE_OUT}")
foreach(_config DEBUG RELEASE RELWITHDEBINFO MINSIZEREL)
    set_target_properties(PnordeMidiCable PROPERTIES LIBRARY_OUTPUT_DIRECTORY_${_config} "${PNORDE_CABLE_OUT}")
endforeach()
add_custom_command(TARGET PnordeMidiCable POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${_midi2_bin}/Windows.Devices.Midi2.dll" "${_midi2_bin}/Windows.Devices.Midi2.pri" "${PNORDE_CABLE_OUT}" VERBATIM)
