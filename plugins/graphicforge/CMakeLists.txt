# HEM GraphicForge - VST3 effect (ten-band graphic equalizer, new engine).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
set(target HEM_GraphicForge)
smtg_add_vst3plugin(${target} SOURCES_LIST
  source/GraphicForgeProcessor.cpp
  source/GraphicForgeController.cpp
  source/GraphicForgeEditor.cpp
  source/GraphicForgeFactory.cpp
)
target_include_directories(${target} PRIVATE source)
target_link_libraries(${target} PRIVATE sdk hem_ui hem_graphicforge_core)
target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
smtg_target_add_plugin_resources(${target}
  RESOURCES
    resource/graphicforge_bg.png
    resource/fader_cap.png
    resource/output_knob.png
    resource/btn_eqin.png
    resource/btn_eqout.png
    resource/btn_analogon.png
    resource/btn_analogoff.png
    resource/btn_poll.png
    resource/btn_polr.png
    resource/btn_master.png
)
if(SMTG_WIN)
  target_sources(${target} PRIVATE resource/graphicforge.rc)
endif()

if(SMTG_LINUX)
  add_executable(graphicforge_editor_shot ${CMAKE_SOURCE_DIR}/tools/graphicforge_editor_shot.cpp source/GraphicForgeEditor.cpp
    source/GraphicForgeController.cpp source/GraphicForgeProcessor.cpp source/GraphicForgeFactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp)
  target_include_directories(graphicforge_editor_shot PRIVATE source)
  target_link_libraries(graphicforge_editor_shot PRIVATE sdk hem_ui hem_graphicforge_core)
endif()

add_executable(graphicforge_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  ${CMAKE_SOURCE_DIR}/tests/test_graphicforge_plugin.cpp
  source/GraphicForgeProcessor.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp)
target_include_directories(graphicforge_plugin_tests PRIVATE source ${CW_DIR})
target_link_libraries(graphicforge_plugin_tests PRIVATE sdk hem_graphicforge_core)
add_test(NAME graphicforge_plugin_tests COMMAND graphicforge_plugin_tests)
add_test(NAME graphicforge_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
