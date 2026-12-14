# HEM CounterWave Render - VST3 effect (offline clip restoration: capture, Analyze, approve, Render).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
set(target HEM_CounterWave_Render_Private) # PRIVATE BUILD: own bundle name so it sits beside the free Render
smtg_add_vst3plugin(${target} SOURCES_LIST
  source/RenderProcessor.cpp
  source/RenderController.cpp
  source/RenderEditor.cpp
  source/RenderFactory.cpp
)
target_include_directories(${target} PRIVATE source)
target_link_libraries(${target} PRIVATE sdk hem_ui hem_render_core)
target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
smtg_target_add_plugin_resources(${target}
  RESOURCES
    resource/render_bg.png
    resource/knob_cap.png
    resource/slider_handle.png
    resource/toggle.png
    resource/btn_analyze.png
    resource/btn_render.png
)
if(SMTG_WIN)
  target_sources(${target} PRIVATE resource/render.rc)
endif()

# offscreen look check of the real faceplate (Linux only: draws through cairo, no window needed)
if(SMTG_LINUX)
  add_executable(render_editor_shot ${CMAKE_SOURCE_DIR}/tools/render_editor_shot.cpp source/RenderEditor.cpp source/RenderController.cpp
    source/RenderProcessor.cpp source/RenderFactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp)
  target_include_directories(render_editor_shot PRIVATE source)
  target_link_libraries(render_editor_shot PRIVATE sdk hem_ui hem_render_core)
endif()

# host simulation test of the real processor (every control, bypass, gain, monitor, app-engine identity)
add_executable(render_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  ${CMAKE_SOURCE_DIR}/tests/test_render_plugin.cpp
  source/RenderProcessor.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp)
target_include_directories(render_plugin_tests PRIVATE source)
target_link_libraries(render_plugin_tests PRIVATE sdk hem_render_core)
add_test(NAME render_plugin_tests COMMAND render_plugin_tests)
add_test(NAME render_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
