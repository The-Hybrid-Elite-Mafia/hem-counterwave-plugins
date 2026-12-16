# HEM ConsoleCore - VST3 effect (console channel strip: preamp, filters, compressor + gate, 4-band EQ, width, VU; new engine).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
set(target HEM_ConsoleCore)
smtg_add_vst3plugin(${target} SOURCES_LIST
  source/ConsoleCoreProcessor.cpp
  source/ConsoleCoreController.cpp
  source/ConsoleCoreEditor.cpp
  source/ConsoleCoreFactory.cpp
)
target_include_directories(${target} PRIVATE source)
target_link_libraries(${target} PRIVATE sdk hem_ui hem_consolecore_core)
target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
smtg_target_add_plugin_resources(${target}
  RESOURCES
    resource/btn_chara.png
    resource/btn_charb.png
    resource/btn_classic.png
    resource/btn_clipreset.png
    resource/btn_compfastoff.png
    resource/btn_compfaston.png
    resource/btn_dynenable.png
    resource/btn_eqenable.png
    resource/btn_eqsolo.png
    resource/btn_eqtosc.png
    resource/btn_expand.png
    resource/btn_extended.png
    resource/btn_extsc.png
    resource/btn_gate.png
    resource/btn_gatefastoff.png
    resource/btn_gatefaston.png
    resource/btn_hfbell.png
    resource/btn_hfshelf.png
    resource/btn_lfbell.png
    resource/btn_lfshelf.png
    resource/btn_master.png
    resource/btn_maxwidth.png
    resource/btn_pad.png
    resource/btn_polarity.png
    resource/btn_posteq.png
    resource/btn_reverse.png
    resource/btn_routeins.png
    resource/btn_routepost.png
    resource/btn_routepre.png
    resource/btn_scext.png
    resource/btn_scint.png
    resource/btn_splitoff.png
    resource/btn_spliton.png
    resource/btn_vuin.png
    resource/btn_vuout.png
    resource/consolecore_bg.png
    resource/fader_cap.png
    resource/tile_0.png
    resource/tile_1.png
    resource/tile_2.png
    resource/tile_3.png
)
if(SMTG_WIN)
  target_sources(${target} PRIVATE resource/consolecore.rc)
endif()

if(SMTG_LINUX)
  add_executable(consolecore_editor_shot ${CMAKE_SOURCE_DIR}/tools/consolecore_editor_shot.cpp source/ConsoleCoreEditor.cpp
    source/ConsoleCoreController.cpp source/ConsoleCoreProcessor.cpp source/ConsoleCoreFactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp)
  target_include_directories(consolecore_editor_shot PRIVATE source)
  target_link_libraries(consolecore_editor_shot PRIVATE sdk hem_ui hem_consolecore_core)
endif()

add_executable(consolecore_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  ${CMAKE_SOURCE_DIR}/tests/test_consolecore_plugin.cpp
  source/ConsoleCoreProcessor.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp)
target_include_directories(consolecore_plugin_tests PRIVATE source ${CW_DIR})
target_link_libraries(consolecore_plugin_tests PRIVATE sdk hem_consolecore_core)
add_test(NAME consolecore_plugin_tests COMMAND consolecore_plugin_tests)
add_test(NAME consolecore_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
