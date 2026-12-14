# HEM Declip Live - VST3 effect (low-latency clip repair, real-time port of CounterWave stage 5b).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
set(target HEM_Declip_Live)
smtg_add_vst3plugin(${target} SOURCES_LIST
  source/DeclipProcessor.cpp
  source/DeclipController.cpp
  source/DeclipEditor.cpp
  source/DeclipFactory.cpp
)
target_include_directories(${target} PRIVATE source)
target_link_libraries(${target} PRIVATE sdk hem_ui hem_declip_core)
target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
smtg_target_add_plugin_resources(${target}
  RESOURCES
    resource/declip_bg.png
    resource/knob_cap.png
    resource/slider_handle.png
    resource/toggle.png
    resource/btn_lock.png
)
if(SMTG_WIN)
  target_sources(${target} PRIVATE resource/declip.rc)
endif()

if(SMTG_LINUX)
  add_executable(declip_editor_shot ${CMAKE_SOURCE_DIR}/tools/declip_editor_shot.cpp source/DeclipEditor.cpp
    source/DeclipController.cpp source/DeclipProcessor.cpp source/DeclipFactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp)
  target_include_directories(declip_editor_shot PRIVATE source)
  target_link_libraries(declip_editor_shot PRIVATE sdk hem_ui hem_declip_core cw_engines)
endif()

add_executable(declip_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  ${CMAKE_SOURCE_DIR}/tests/test_declip_plugin.cpp
  source/DeclipProcessor.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp)
target_include_directories(declip_plugin_tests PRIVATE source)
target_link_libraries(declip_plugin_tests PRIVATE sdk hem_declip_core cw_engines)
add_test(NAME declip_plugin_tests COMMAND declip_plugin_tests)
add_test(NAME declip_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
