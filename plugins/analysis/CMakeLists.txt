# HEM Analysis Meters - VST3 analyser (read-only: Artifact Map, Musical DNA, Correction Budget, loudness meters).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
set(target HEM_Analysis_Meters)
smtg_add_vst3plugin(${target} SOURCES_LIST
  source/AnalysisProcessor.cpp
  source/AnalysisController.cpp
  source/AnalysisEditor.cpp
  source/AnalysisFactory.cpp
)
target_include_directories(${target} PRIVATE source)
target_link_libraries(${target} PRIVATE sdk hem_ui hem_analysis_core)
target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
smtg_target_add_plugin_resources(${target}
  RESOURCES
    resource/analysis_bg.png
    resource/knob_cap.png
    resource/slider_handle.png
    resource/toggle.png
    resource/btn_reset.png
)
if(SMTG_WIN)
  target_sources(${target} PRIVATE resource/analysis.rc)
endif()

if(SMTG_LINUX)
  add_executable(analysis_editor_shot ${CMAKE_SOURCE_DIR}/tools/analysis_editor_shot.cpp source/AnalysisEditor.cpp
    source/AnalysisController.cpp source/AnalysisProcessor.cpp source/AnalysisFactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp)
  target_include_directories(analysis_editor_shot PRIVATE source)
  target_link_libraries(analysis_editor_shot PRIVATE sdk hem_ui hem_analysis_core cw_engines)
endif()

add_executable(analysis_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  ${CMAKE_SOURCE_DIR}/tests/test_analysis_plugin.cpp
  ${CMAKE_SOURCE_DIR}/tests/AllocCounter.cpp
  source/AnalysisProcessor.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp)
target_include_directories(analysis_plugin_tests PRIVATE source ${CMAKE_SOURCE_DIR}/tests)
target_link_libraries(analysis_plugin_tests PRIVATE sdk hem_analysis_core cw_engines)
add_test(NAME analysis_plugin_tests COMMAND analysis_plugin_tests)
add_test(NAME analysis_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
