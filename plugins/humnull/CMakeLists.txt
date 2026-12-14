# HEM Hum Null - VST3 effect (real-time mains hum + whine removal, streaming port of the CounterWave hum engine).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
set(target HEM_Hum_Null)
smtg_add_vst3plugin(${target} SOURCES_LIST
  source/HumProcessor.cpp
  source/HumController.cpp
  source/HumEditor.cpp
  source/HumFactory.cpp
)
target_include_directories(${target} PRIVATE source)
target_link_libraries(${target} PRIVATE sdk hem_ui hem_hum_core hem_rt)
target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
smtg_target_add_plugin_resources(${target}
  RESOURCES
    resource/humnull_bg.png
    resource/knob_cap.png
    resource/slider_handle.png
    resource/toggle.png
    resource/btn_lock.png
)
if(SMTG_WIN)
  target_sources(${target} PRIVATE resource/humnull.rc)
endif()

if(SMTG_LINUX)
  add_executable(humnull_editor_shot ${CMAKE_SOURCE_DIR}/tools/humnull_editor_shot.cpp source/HumEditor.cpp
    source/HumController.cpp source/HumProcessor.cpp source/HumFactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp)
  target_include_directories(humnull_editor_shot PRIVATE source)
  target_link_libraries(humnull_editor_shot PRIVATE sdk hem_ui hem_hum_core hem_rt cw_engines)
endif()

add_executable(humnull_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  ${CMAKE_SOURCE_DIR}/tests/test_humnull_plugin.cpp
  source/HumProcessor.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp)
target_include_directories(humnull_plugin_tests PRIVATE source)
target_link_libraries(humnull_plugin_tests PRIVATE sdk hem_hum_core hem_rt cw_engines)
add_test(NAME humnull_plugin_tests COMMAND humnull_plugin_tests)
add_test(NAME humnull_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
