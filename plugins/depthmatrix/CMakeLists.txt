# HEM DepthMatrix - VST3 effect (layered delay & reverb: 4 delays, 4 reverbs, routing matrix, 8-strip mixer; new engine).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
set(target HEM_DepthMatrix)
smtg_add_vst3plugin(${target} SOURCES_LIST
  source/DepthMatrixProcessor.cpp
  source/DepthMatrixController.cpp
  source/DepthMatrixEditor.cpp
  source/DepthMatrixFactory.cpp
)
target_include_directories(${target} PRIVATE source)
target_link_libraries(${target} PRIVATE sdk hem_ui hem_depthmatrix_core)
target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
smtg_target_add_plugin_resources(${target}
  RESOURCES
    resource/depthmatrix_bg.png
    resource/fader_cap.png
    resource/tab_delay0.png
    resource/tab_delay1.png
    resource/tab_delay2.png
    resource/tab_delay3.png
    resource/tab_reverb0.png
    resource/tab_reverb1.png
    resource/tab_reverb2.png
    resource/tab_reverb3.png
    resource/btn_on.png
    resource/btn_auto.png
    resource/btn_manual.png
    resource/btn_75ips.png
    resource/btn_15ips.png
    resource/btn_30ips.png
    resource/btn_en.png
    resource/btn_solo.png
    resource/btn_mute.png
    resource/btn_sync.png
    resource/btn_lock.png
    resource/btn_master.png
)
if(SMTG_WIN)
  target_sources(${target} PRIVATE resource/depthmatrix.rc)
endif()

if(SMTG_LINUX)
  add_executable(depthmatrix_editor_shot ${CMAKE_SOURCE_DIR}/tools/depthmatrix_editor_shot.cpp source/DepthMatrixEditor.cpp
    source/DepthMatrixController.cpp source/DepthMatrixProcessor.cpp source/DepthMatrixFactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp)
  target_include_directories(depthmatrix_editor_shot PRIVATE source)
  target_link_libraries(depthmatrix_editor_shot PRIVATE sdk hem_ui hem_depthmatrix_core)
endif()

add_executable(depthmatrix_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  ${CMAKE_SOURCE_DIR}/tests/test_depthmatrix_plugin.cpp
  source/DepthMatrixProcessor.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp)
target_include_directories(depthmatrix_plugin_tests PRIVATE source ${CW_DIR})
target_link_libraries(depthmatrix_plugin_tests PRIVATE sdk hem_depthmatrix_core)
add_test(NAME depthmatrix_plugin_tests COMMAND depthmatrix_plugin_tests)
add_test(NAME depthmatrix_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
