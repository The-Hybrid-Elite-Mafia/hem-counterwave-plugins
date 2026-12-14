# HEM Sibilance Zero - VST3 effect (real-time shaped sibilance control, streaming port of CounterWave stage 3).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
set(target HEM_Sibilance_Zero)
smtg_add_vst3plugin(${target} SOURCES_LIST
  source/SibilanceProcessor.cpp
  source/SibilanceController.cpp
  source/SibilanceEditor.cpp
  source/SibilanceFactory.cpp
)
target_include_directories(${target} PRIVATE source)
target_link_libraries(${target} PRIVATE sdk hem_ui hem_sibilance_core)
target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
smtg_target_add_plugin_resources(${target}
  RESOURCES
    resource/sibilance_bg.png
    resource/knob_cap.png
    resource/slider_handle.png
    resource/toggle.png
    resource/btn_auto.png
)
if(SMTG_WIN)
  target_sources(${target} PRIVATE resource/sibilance.rc)
endif()

if(SMTG_LINUX)
  add_executable(sibilance_editor_shot ${CMAKE_SOURCE_DIR}/tools/sibilance_editor_shot.cpp source/SibilanceEditor.cpp
    source/SibilanceController.cpp source/SibilanceProcessor.cpp source/SibilanceFactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp)
  target_include_directories(sibilance_editor_shot PRIVATE source)
  target_link_libraries(sibilance_editor_shot PRIVATE sdk hem_ui hem_sibilance_core cw_engines)
endif()

add_executable(sibilance_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  ${CMAKE_SOURCE_DIR}/tests/test_sibilance_plugin.cpp
  source/SibilanceProcessor.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp)
target_include_directories(sibilance_plugin_tests PRIVATE source)
target_link_libraries(sibilance_plugin_tests PRIVATE sdk hem_sibilance_core cw_engines)
add_test(NAME sibilance_plugin_tests COMMAND sibilance_plugin_tests)
add_test(NAME sibilance_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
