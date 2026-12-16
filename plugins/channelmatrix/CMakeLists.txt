# HEM ChannelMatrix - VST3 effect (modular channel strip: PRE, EQ, DUAL DYNAMICS, COMPRESSOR, GATE and a real VST3
# INSERT slot in any order, plus MASTER; new engine).
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.

# The INSERT slot hosts other VST3 effects with the SDK's own hosting code. Compiled here (not the SDK's sdk_hosting
# library) so its interface ids are not defined twice next to the plug-in's own.
set(HEM_CM_HOSTING
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/module.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/moduleinfo/moduleinfoparser.cpp
  ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp)
if(SMTG_WIN)
  list(APPEND HEM_CM_HOSTING ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/module_win32.cpp)
elseif(SMTG_MAC)
  list(APPEND HEM_CM_HOSTING ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/module_mac.mm)
else()
  list(APPEND HEM_CM_HOSTING ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/module_linux.cpp)
endif()
add_library(hem_cm_host STATIC source/InsertHost.cpp ${HEM_CM_HOSTING})
target_include_directories(hem_cm_host PUBLIC source)
target_link_libraries(hem_cm_host PUBLIC sdk hem_channelmatrix_core)
set_target_properties(hem_cm_host PROPERTIES POSITION_INDEPENDENT_CODE ON)
set_source_files_properties(source/InsertHost.cpp PROPERTIES COMPILE_OPTIONS "${HEM_WARNINGS}")
if(SMTG_WIN)
  target_link_libraries(hem_cm_host PUBLIC ole32 shell32 user32)
elseif(SMTG_LINUX)
  target_link_libraries(hem_cm_host PUBLIC ${CMAKE_DL_LIBS})
endif()

add_executable(channelmatrix_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  ${CMAKE_SOURCE_DIR}/tests/test_channelmatrix_plugin.cpp
  source/ChannelMatrixProcessor.cpp)
target_include_directories(channelmatrix_plugin_tests PRIVATE source ${CW_DIR})
target_link_libraries(channelmatrix_plugin_tests PRIVATE hem_cm_host)
target_compile_definitions(channelmatrix_plugin_tests PRIVATE HEM_VST3_DIR="${CMAKE_BINARY_DIR}/VST3/$<CONFIG>")
add_dependencies(channelmatrix_plugin_tests HEM_GraphicForge HEM_Sibilance_Zero)
add_test(NAME channelmatrix_plugin_tests COMMAND channelmatrix_plugin_tests)
