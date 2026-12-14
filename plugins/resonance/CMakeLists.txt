# HEM Resonance Guard - VST3 effect (real-time dynamic resonance suppression, streaming port of CounterWave stage 4).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
set(target HEM_Resonance_Guard)
smtg_add_vst3plugin(${target} SOURCES_LIST
  source/ResonanceProcessor.cpp
  source/ResonanceController.cpp
  source/ResonanceEditor.cpp
  source/ResonanceFactory.cpp
)
target_include_directories(${target} PRIVATE source)
target_link_libraries(${target} PRIVATE sdk hem_ui hem_resonance_core)
target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
smtg_target_add_plugin_resources(${target}
  RESOURCES
    resource/resonance_bg.png
    resource/knob_cap.png
    resource/slider_handle.png
    resource/toggle.png
    resource/btn_lock.png
)
if(SMTG_WIN)
  target_sources(${target} PRIVATE resource/resonance.rc)
endif()

if(SMTG_LINUX)
  add_executable(resonance_editor_shot ${CMAKE_SOURCE_DIR}/tools/resonance_editor_shot.cpp source/ResonanceEditor.cpp
    source/ResonanceController.cpp source/ResonanceProcessor.cpp source/ResonanceFactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp)
  target_include_directories(resonance_editor_shot PRIVATE source)
  target_link_libraries(resonance_editor_shot PRIVATE sdk hem_ui hem_resonance_core cw_engines)
endif()

add_executable(resonance_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  ${CMAKE_SOURCE_DIR}/tests/test_resonance_plugin.cpp
  source/ResonanceProcessor.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp)
target_include_directories(resonance_plugin_tests PRIVATE source)
target_link_libraries(resonance_plugin_tests PRIVATE sdk hem_resonance_core cw_engines)
add_test(NAME resonance_plugin_tests COMMAND resonance_plugin_tests)
add_test(NAME resonance_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
