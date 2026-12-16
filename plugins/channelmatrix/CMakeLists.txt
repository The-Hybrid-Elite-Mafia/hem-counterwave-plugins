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

set(target HEM_ChannelMatrix)
smtg_add_vst3plugin(${target} SOURCES_LIST
  source/ChannelMatrixProcessor.cpp
  source/ChannelMatrixController.cpp
  source/ChannelMatrixEditor.cpp
  source/ChannelMatrixFactory.cpp
)
target_include_directories(${target} PRIVATE source)
target_link_libraries(${target} PRIVATE sdk hem_ui hem_cm_host)
target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
smtg_target_add_plugin_resources(${target}
  RESOURCES
    resource/btn_b1comp.png
    resource/btn_b1expand.png
    resource/btn_b1limit.png
    resource/btn_b1listen.png
    resource/btn_b2comp.png
    resource/btn_b2expand.png
    resource/btn_b2limit.png
    resource/btn_b2listen.png
    resource/btn_bumpoff.png
    resource/btn_bumpp2.png
    resource/btn_bumpp4.png
    resource/btn_charfet.png
    resource/btn_charopt.png
    resource/btn_charsoft.png
    resource/btn_charvca.png
    resource/btn_compdualmode.png
    resource/btn_compenable.png
    resource/btn_compexpand.png
    resource/btn_complisten.png
    resource/btn_compms.png
    resource/btn_comppower.png
    resource/btn_compstereo.png
    resource/btn_dualdualmode.png
    resource/btn_dualenable.png
    resource/btn_dualexpand.png
    resource/btn_dualms.png
    resource/btn_dualpower.png
    resource/btn_dualstereo.png
    resource/btn_eqdualmode.png
    resource/btn_eqenable.png
    resource/btn_eqexpand.png
    resource/btn_eqms.png
    resource/btn_eqpower.png
    resource/btn_eqstereo.png
    resource/btn_focusall.png
    resource/btn_focuscurrent.png
    resource/btn_gatedualmode.png
    resource/btn_gateenable.png
    resource/btn_gateexpand.png
    resource/btn_gatelink.png
    resource/btn_gatelisten.png
    resource/btn_gatems.png
    resource/btn_gatepower.png
    resource/btn_gateschp.png
    resource/btn_gatesclp.png
    resource/btn_gatestereo.png
    resource/btn_gtexpand.png
    resource/btn_gtgate.png
    resource/btn_hibell.png
    resource/btn_hishelf.png
    resource/btn_hmnarrow.png
    resource/btn_hmparam.png
    resource/btn_hmwide.png
    resource/btn_insdrywet.png
    resource/btn_insdualmode.png
    resource/btn_insenable.png
    resource/btn_insexpand.png
    resource/btn_inslisten.png
    resource/btn_insms.png
    resource/btn_inspower.png
    resource/btn_insstereo.png
    resource/btn_keyhp.png
    resource/btn_keylp.png
    resource/btn_limiter.png
    resource/btn_linkgroup.png
    resource/btn_linkoff.png
    resource/btn_linkon.png
    resource/btn_lmnarrow.png
    resource/btn_lmparam.png
    resource/btn_lmwide.png
    resource/btn_lowbell.png
    resource/btn_lowshelf.png
    resource/btn_master.png
    resource/btn_monl.png
    resource/btn_monm.png
    resource/btn_monmono.png
    resource/btn_monr.png
    resource/btn_mons.png
    resource/btn_monstereo.png
    resource/btn_polarity.png
    resource/btn_predualmode.png
    resource/btn_preenable.png
    resource/btn_preexpand.png
    resource/btn_prems.png
    resource/btn_prepower.png
    resource/btn_prestereo.png
    resource/btn_satdense.png
    resource/btn_sateven.png
    resource/btn_satextreme.png
    resource/btn_satodd.png
    resource/btn_scbell.png
    resource/btn_schp.png
    resource/btn_sclowshelf.png
    resource/btn_tabcopy.png
    resource/btn_tabextsc.png
    resource/btn_tabguide.png
    resource/btn_tablink.png
    resource/btn_vugr.png
    resource/btn_vuin.png
    resource/btn_vuout.png
    resource/channelmatrix_bg.png
    resource/fader_cap.png
    resource/tab_0.png
    resource/tab_1.png
    resource/tab_2.png
    resource/tab_3.png
    resource/tab_4.png
    resource/tab_5.png
)
if(SMTG_WIN)
  target_sources(${target} PRIVATE resource/channelmatrix.rc)
endif()

if(SMTG_LINUX)
  add_executable(channelmatrix_editor_shot ${CMAKE_SOURCE_DIR}/tools/channelmatrix_editor_shot.cpp source/ChannelMatrixEditor.cpp
    source/ChannelMatrixController.cpp source/ChannelMatrixProcessor.cpp source/ChannelMatrixFactory.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/linuxmain.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/moduleinit.cpp
    ${vst3sdk_SOURCE_DIR}/public.sdk/source/main/pluginfactory.cpp)
  target_include_directories(channelmatrix_editor_shot PRIVATE source)
  target_link_libraries(channelmatrix_editor_shot PRIVATE sdk hem_ui hem_cm_host)
  # the real panel builds, every parameter has a control on the plate, and it draws
  add_test(NAME channelmatrix_editor_check COMMAND channelmatrix_editor_shot ${CMAKE_CURRENT_SOURCE_DIR}/resource
    ${CMAKE_CURRENT_BINARY_DIR}/cm_default.png ${CMAKE_CURRENT_BINARY_DIR}/cm_live.png)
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
add_test(NAME channelmatrix_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
