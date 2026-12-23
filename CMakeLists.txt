cmake_minimum_required(VERSION 3.25)
project(HEMCounterWavePlugins VERSION 0.1.0 LANGUAGES C CXX)

# HEM CounterWave Plugins - Hybrid Elite Mafia
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
# engine_kit/   read-only copy of the CounterWave engines (commit 959786ce, v1.1.1)
# plugins/      one folder per VST3 plugin
# tests/        plugin verification (bit-identity, app engine vs plugin, real-time safety)
#
# 100% offline at run time. Third-party code (Steinberg VST3 SDK) is downloaded once at configure time.

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
  set(CMAKE_BUILD_TYPE Release CACHE STRING "Build type" FORCE)
endif()
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(HEM_BUILD_PLUGINS "Build the VST3 plugins (needs the Steinberg VST3 SDK)" ON)
option(HEM_ENABLE_AVX2 "AVX2 code generation" OFF)
set(HEM_VST3SDK_DIR "" CACHE PATH "Use a local VST3 SDK checkout instead of downloading it")

# warnings for our code only
set(HEM_WARNINGS)
if(MSVC)
  set(HEM_WARNINGS /W4 /permissive- /utf-8 /EHsc /wd4100)
  add_compile_options(/utf-8 /EHsc)
else()
  set(HEM_WARNINGS -Wall -Wextra -Wpedantic -Wshadow -Wno-unused-parameter)
endif()

# AVX2 only for our DSP libraries. Never global: with /arch:AVX2 MSVC emits aligned 16-byte loads (vmovaps) on
# Steinberg::FUID, which is only 8-byte aligned, and the SDK validator crashed in "Scan Editor Classes" (CI, 2026-12-14).
set(HEM_ARCH_FLAGS)
if(HEM_ENABLE_AVX2)
  if(MSVC)
    set(HEM_ARCH_FLAGS /arch:AVX2)
  else()
    set(HEM_ARCH_FLAGS -mavx2 -mfma)
  endif()
endif()

# ---------------------------------------------------------------- CounterWave engines (unchanged copy)
set(CW_DIR ${CMAKE_CURRENT_SOURCE_DIR}/engine_kit)
add_library(cw_engines STATIC
  ${CW_DIR}/core/analysis/SongAnalyzer.cpp
  ${CW_DIR}/core/audio/WavFile.cpp
  ${CW_DIR}/core/benchmark/Benchmark.cpp
  ${CW_DIR}/core/budget/CorrectionBudget.cpp
  ${CW_DIR}/core/competition/Competition.cpp
  ${CW_DIR}/core/continuum/Continuum.cpp
  ${CW_DIR}/core/continuum/RestorationPlan.cpp
  ${CW_DIR}/core/diagnostics/Diagnostics.cpp
  ${CW_DIR}/core/engine/Engine.cpp
  ${CW_DIR}/core/lab/DegradationLab.cpp
  ${CW_DIR}/core/lab/ImpulseLab.cpp
  ${CW_DIR}/core/lab/SpectralDefects.cpp
  ${CW_DIR}/core/listening/ListeningTest.cpp
  ${CW_DIR}/core/numerics/AutoRegressive.cpp
  ${CW_DIR}/core/numerics/Fft.cpp
  ${CW_DIR}/core/numerics/Linalg.cpp
  ${CW_DIR}/core/numerics/Stft.cpp
  ${CW_DIR}/core/numerics/StreamingStft.cpp
  ${CW_DIR}/core/preservation/MusicalDna.cpp
  ${CW_DIR}/core/project/Sha256.cpp
  ${CW_DIR}/core/residual/CounterWave.cpp
  ${CW_DIR}/core/validation/Metrics.cpp
  ${CW_DIR}/core/validation/RealSong.cpp
  ${CW_DIR}/core/validation/Validation.cpp
  ${CW_DIR}/core/validation/ValidationSuite.cpp
  ${CW_DIR}/engines/air/Air.cpp
  ${CW_DIR}/engines/clean/AutoChain.cpp
  ${CW_DIR}/engines/clean/CleanStages.cpp
  ${CW_DIR}/engines/declick/ArInterpolators.cpp
  ${CW_DIR}/engines/declick/ClickDetector.cpp
  ${CW_DIR}/engines/declick/DeclickEngine.cpp
  ${CW_DIR}/engines/declick/GapArbiter.cpp
  ${CW_DIR}/engines/declick/GapCandidates.cpp
  ${CW_DIR}/engines/declick/OutlierDetectors.cpp
  ${CW_DIR}/engines/declick/ZeroCrossTicks.cpp
  ${CW_DIR}/engines/declip/Declip.cpp
  ${CW_DIR}/engines/decrackle/Decrackle.cpp
  ${CW_DIR}/engines/defizz/Defizz.cpp
  ${CW_DIR}/engines/denoise/Denoise.cpp
  ${CW_DIR}/engines/dereverb/Dereverb.cpp
  ${CW_DIR}/engines/dethump/Dethump.cpp
  ${CW_DIR}/engines/hum/HumNull.cpp
  ${CW_DIR}/engines/stereo/StereoPhase.cpp
  ${CW_DIR}/engines/warble/Warble.cpp
)
target_include_directories(cw_engines PUBLIC ${CW_DIR})
target_compile_definitions(cw_engines PUBLIC CW_VERSION="1.1.1")
set_source_files_properties(${CW_DIR}/core/competition/Competition.cpp PROPERTIES COMPILE_DEFINITIONS
  "CW_GIT_COMMIT=\"959786ce4758\";CW_BUILD_TYPE=\"${CMAKE_BUILD_TYPE}\"")
find_package(Threads REQUIRED)
target_link_libraries(cw_engines PUBLIC Threads::Threads ${CMAKE_DL_LIBS})
if(MSVC)
  target_compile_options(cw_engines PRIVATE /W3)
else()
  target_compile_options(cw_engines PRIVATE -w)
endif()

# ---------------------------------------------------------------- plugin cores (no VST3 / GUI: testable everywhere)
add_library(hem_render_core STATIC plugins/render/source/RenderCore.cpp)
target_include_directories(hem_render_core PUBLIC plugins/render/source)
target_link_libraries(hem_render_core PUBLIC cw_engines)
target_compile_options(hem_render_core PRIVATE ${HEM_WARNINGS})

add_executable(hem_render_tool plugins/render/tool/RenderTool.cpp)
target_link_libraries(hem_render_tool PRIVATE hem_render_core)
target_compile_options(hem_render_tool PRIVATE ${HEM_WARNINGS})
set_target_properties(hem_render_tool PROPERTIES OUTPUT_NAME "HEM_CounterWave_Render_Tool")

add_library(hem_rt STATIC shared/rt/RtFft.cpp)
target_include_directories(hem_rt PUBLIC shared/rt)
target_compile_options(hem_rt PRIVATE ${HEM_WARNINGS})

add_library(hem_sibilance_core STATIC plugins/sibilance/source/SibilanceCore.cpp)
target_include_directories(hem_sibilance_core PUBLIC plugins/sibilance/source)
target_link_libraries(hem_sibilance_core PUBLIC hem_rt)
target_compile_options(hem_sibilance_core PRIVATE ${HEM_WARNINGS})

add_library(hem_hum_core STATIC plugins/humnull/source/HumCore.cpp)
target_include_directories(hem_hum_core PUBLIC plugins/humnull/source ${CW_DIR})
target_compile_options(hem_hum_core PRIVATE ${HEM_WARNINGS})

# ---------------------------------------------------------------- tests
enable_testing()
add_executable(hem_plugin_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_render_core.cpp
)
target_link_libraries(hem_plugin_tests PRIVATE hem_render_core)
target_include_directories(hem_plugin_tests PRIVATE tests)
target_compile_options(hem_plugin_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME hem_plugin_tests COMMAND hem_plugin_tests)

# Render's cleaners (De-Hum, De-Noise, Space Reclaim) against music whose clean version is known
add_executable(render_cleaning_tests tests/test_render_cleaning.cpp)
target_link_libraries(render_cleaning_tests PRIVATE cw_engines)
foreach(cleaner IN ITEMS hum denoise dereverb clean)
  add_test(NAME render_cleaning_${cleaner} COMMAND render_cleaning_tests ${cleaner})
endforeach()

# ... and what they must leave alone: held bass on a mains frequency, quiet breaths, cymbals, tails and air
add_executable(render_keeps_music_tests tests/test_render_keeps_music.cpp)
target_link_libraries(render_keeps_music_tests PRIVATE cw_engines)
foreach(kept IN ITEMS "bass 60" "bass 100" "bass 120" "hum 50" "hum 60" "loud 50" "loud 60" "gap 60" "gap 100" "gap 120" "rests 60" "rests 120" "air 3" "air 6" "flip")
  string(REPLACE " " ";" kept_args "${kept}")
  string(REPLACE " " "_" kept_name "${kept}")
  add_test(NAME render_keeps_music_${kept_name} COMMAND render_keeps_music_tests ${kept_args})
endforeach()

add_executable(sibilance_core_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_sibilance_core.cpp
)
target_link_libraries(sibilance_core_tests PRIVATE hem_sibilance_core cw_engines)
target_include_directories(sibilance_core_tests PRIVATE tests)
target_compile_options(sibilance_core_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME sibilance_core_tests COMMAND sibilance_core_tests)

add_library(hem_resonance_core STATIC plugins/resonance/source/ResonanceCore.cpp)
target_include_directories(hem_resonance_core PUBLIC plugins/resonance/source)
target_link_libraries(hem_resonance_core PUBLIC hem_rt)
target_compile_options(hem_resonance_core PRIVATE ${HEM_WARNINGS})

add_executable(resonance_core_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_resonance_core.cpp)
target_link_libraries(resonance_core_tests PRIVATE hem_resonance_core cw_engines)
target_include_directories(resonance_core_tests PRIVATE tests)
target_compile_options(resonance_core_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME resonance_core_tests COMMAND resonance_core_tests)

add_library(hem_haze_core STATIC plugins/haze/source/HazeCore.cpp)
target_include_directories(hem_haze_core PUBLIC plugins/haze/source)
target_link_libraries(hem_haze_core PUBLIC hem_rt)
target_compile_options(hem_haze_core PRIVATE ${HEM_WARNINGS})

add_executable(haze_core_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_haze_core.cpp)
target_link_libraries(haze_core_tests PRIVATE hem_haze_core cw_engines)
target_include_directories(haze_core_tests PRIVATE tests)
target_compile_options(haze_core_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME haze_core_tests COMMAND haze_core_tests)

add_library(hem_declip_core STATIC plugins/declip/source/DeclipCore.cpp)
target_include_directories(hem_declip_core PUBLIC plugins/declip/source)
target_link_libraries(hem_declip_core PUBLIC hem_rt)
target_compile_options(hem_declip_core PRIVATE ${HEM_WARNINGS})

add_executable(declip_core_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_declip_core.cpp)
target_link_libraries(declip_core_tests PRIVATE hem_declip_core cw_engines)
target_include_directories(declip_core_tests PRIVATE tests)
target_compile_options(declip_core_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME declip_core_tests COMMAND declip_core_tests)

add_library(hem_analysis_core STATIC plugins/analysis/source/AnalysisCore.cpp)
target_include_directories(hem_analysis_core PUBLIC plugins/analysis/source)
target_link_libraries(hem_analysis_core PUBLIC cw_engines Threads::Threads)
target_compile_options(hem_analysis_core PRIVATE ${HEM_WARNINGS})

add_executable(analysis_core_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_analysis_core.cpp)
target_link_libraries(analysis_core_tests PRIVATE hem_analysis_core cw_engines)
target_include_directories(analysis_core_tests PRIVATE tests)
target_compile_options(analysis_core_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME analysis_core_tests COMMAND analysis_core_tests)

add_executable(hum_core_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_hum_core.cpp
)
target_link_libraries(hum_core_tests PRIVATE hem_hum_core cw_engines)
target_include_directories(hum_core_tests PRIVATE tests)
target_compile_options(hum_core_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME hum_core_tests COMMAND hum_core_tests)

# ---------------------------------------------------------------- HEM mixing plugins (new engines, not CounterWave)
add_library(hem_graphicforge_core STATIC plugins/graphicforge/source/GraphicForgeCore.cpp)
target_include_directories(hem_graphicforge_core PUBLIC plugins/graphicforge/source)
target_compile_options(hem_graphicforge_core PRIVATE ${HEM_WARNINGS})

add_executable(graphicforge_core_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_graphicforge_core.cpp)
target_link_libraries(graphicforge_core_tests PRIVATE hem_graphicforge_core)
target_include_directories(graphicforge_core_tests PRIVATE tests ${CW_DIR})
target_compile_options(graphicforge_core_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME graphicforge_core_tests COMMAND graphicforge_core_tests)

add_library(hem_depthmatrix_core STATIC plugins/depthmatrix/source/DepthMatrixCore.cpp)
target_include_directories(hem_depthmatrix_core PUBLIC plugins/depthmatrix/source)
target_compile_options(hem_depthmatrix_core PRIVATE ${HEM_WARNINGS})

add_executable(depthmatrix_core_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_depthmatrix_core.cpp)
target_link_libraries(depthmatrix_core_tests PRIVATE hem_depthmatrix_core)
target_include_directories(depthmatrix_core_tests PRIVATE tests ${CW_DIR})
target_compile_options(depthmatrix_core_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME depthmatrix_core_tests COMMAND depthmatrix_core_tests)

add_library(hem_consolecore_core STATIC plugins/consolecore/source/ConsoleCoreEngine.cpp)
target_include_directories(hem_consolecore_core PUBLIC plugins/consolecore/source)
target_compile_options(hem_consolecore_core PRIVATE ${HEM_WARNINGS})

add_executable(consolecore_core_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_consolecore_core.cpp)
target_link_libraries(consolecore_core_tests PRIVATE hem_consolecore_core)
target_include_directories(consolecore_core_tests PRIVATE tests ${CW_DIR})
target_compile_options(consolecore_core_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME consolecore_core_tests COMMAND consolecore_core_tests)

add_library(hem_channelmatrix_core STATIC plugins/channelmatrix/source/ChannelMatrixEngine.cpp)
target_include_directories(hem_channelmatrix_core PUBLIC plugins/channelmatrix/source)
target_compile_options(hem_channelmatrix_core PRIVATE ${HEM_WARNINGS})

add_executable(channelmatrix_core_tests
  ${CW_DIR}/tests/TestMain.cpp
  tests/AllocCounter.cpp
  tests/test_channelmatrix_core.cpp)
target_link_libraries(channelmatrix_core_tests PRIVATE hem_channelmatrix_core)
target_include_directories(channelmatrix_core_tests PRIVATE tests ${CW_DIR})
target_compile_options(channelmatrix_core_tests PRIVATE ${HEM_WARNINGS})
add_test(NAME channelmatrix_core_tests COMMAND channelmatrix_core_tests)

# ---------------------------------------------------------------- VST3 plugins
if(HEM_BUILD_PLUGINS)
  include(cmake/Vst3Sdk.cmake)
  add_subdirectory(plugins/render)
  add_subdirectory(plugins/sibilance)
  add_subdirectory(plugins/humnull)
  add_subdirectory(plugins/resonance)
  add_subdirectory(plugins/haze)
  add_subdirectory(plugins/declip)
  add_subdirectory(plugins/analysis)
  add_subdirectory(plugins/graphicforge)
  add_subdirectory(plugins/depthmatrix)
  add_subdirectory(plugins/consolecore)
  add_subdirectory(plugins/channelmatrix)
endif()

# ---------------------------------------------------------------- AVX2 for the DSP libraries only (see HEM_ARCH_FLAGS)
foreach(t cw_engines hem_rt hem_render_core hem_sibilance_core hem_hum_core hem_resonance_core hem_haze_core hem_declip_core hem_analysis_core hem_graphicforge_core hem_depthmatrix_core hem_consolecore_core hem_channelmatrix_core)
  if(TARGET ${t})
    target_compile_options(${t} PRIVATE ${HEM_ARCH_FLAGS})
  endif()
endforeach()
