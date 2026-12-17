# HEM Elite Rack - every Plate Vault plate as its own VST3, all on Steve's blank crown frame.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
#
# framework/      shared processor / controller / faceplate kit + DSP blocks (written from scratch for the rack)
# plugins/<name>/ <Name>Params.* (parameter table, presets), <Name>Engine.* (DSP), <Name>Plugin.cpp (ids + faceplate)
# tests/          engine tests per plugin + one generic VST3-level test every plugin runs

set(RACK_DIR ${CMAKE_CURRENT_SOURCE_DIR})
set(HEM_RACK_PLUGINS "" CACHE INTERNAL "")
set(HEM_RACK_TESTS "" CACHE INTERNAL "")

add_library(hem_rack_dsp INTERFACE)
target_include_directories(hem_rack_dsp INTERFACE ${RACK_DIR}/framework ${RACK_DIR}/framework/dsp)
target_link_libraries(hem_rack_dsp INTERFACE hem_rt)

# hem_rack_plugin(<Name> <dir> CORE <engine sources...> [EXTRA_TEST <test.cpp>])
#   builds hem_rack_<dir>_core (engine, no VST3), <dir>_tests (engine tests + generic plugin test), and the VST3 HEM_<Name>
function(hem_rack_plugin NAME DIR)
  cmake_parse_arguments(A "" "TEST" "CORE" ${ARGN})
  set(core hem_rack_${DIR}_core)
  add_library(${core} STATIC ${A_CORE})
  target_include_directories(${core} PUBLIC ${RACK_DIR}/plugins/${DIR})
  target_link_libraries(${core} PUBLIC hem_rack_dsp)
  target_compile_options(${core} PRIVATE ${HEM_WARNINGS} ${HEM_ARCH_FLAGS})

  add_executable(${DIR}_engine_tests ${CW_DIR}/tests/TestMain.cpp ${RACK_DIR}/tests/RackTestUtil.cpp ${A_TEST})
  target_include_directories(${DIR}_engine_tests PRIVATE ${RACK_DIR}/tests ${CW_DIR})
  target_compile_definitions(${DIR}_engine_tests PRIVATE HEM_TEST_DATA="${CW_DIR}/tests/data")
  target_link_libraries(${DIR}_engine_tests PRIVATE ${core})
  target_compile_options(${DIR}_engine_tests PRIVATE ${HEM_WARNINGS})
  add_test(NAME ${DIR}_engine_tests COMMAND ${DIR}_engine_tests)
  set_tests_properties(${DIR}_engine_tests PROPERTIES LABELS rack)
  set(HEM_RACK_TESTS ${HEM_RACK_TESTS} ${DIR}_engine_tests CACHE INTERNAL "")

  if(HEM_BUILD_PLUGINS)
    set(target HEM_${NAME})
    smtg_add_vst3plugin(${target} SOURCES_LIST
      ${RACK_DIR}/plugins/${DIR}/${NAME}Plugin.cpp
      ${RACK_DIR}/framework/RackEditor.cpp)
    target_link_libraries(${target} PRIVATE sdk hem_rack_framework hem_rack_ui ${core})
    target_compile_options(${target} PRIVATE ${HEM_WARNINGS})
    # the SDK copies a resource with a custom command keyed on the source file, and a source file can drive only one
    # such command per directory: give every plugin its own copy of the shared art or only the first gets it
    set(res ${CMAKE_CURRENT_BINARY_DIR}/res_${DIR})
    configure_file(${RACK_DIR}/resources/rack_frame.png ${res}/rack_frame.png COPYONLY)
    configure_file(${RACK_DIR}/resources/rack_knob.png ${res}/rack_knob.png COPYONLY)
    # rendered control parts (tools/rack/render_parts.py): knob filmstrips, fader tracks/caps, buttons, LEDs, meters
    file(GLOB ui_parts CONFIGURE_DEPENDS ${RACK_DIR}/resources/ui/*.png)
    set(ui_copies)
    foreach(part ${ui_parts})
      get_filename_component(pn ${part} NAME)
      configure_file(${part} ${res}/${pn} COPYONLY)
      list(APPEND ui_copies ${res}/${pn})
    endforeach()
    smtg_target_add_plugin_resources(${target} RESOURCES ${res}/rack_frame.png ${res}/rack_knob.png ${ui_copies})
    set(HEM_RACK_PLUGINS ${HEM_RACK_PLUGINS} ${target} CACHE INTERNAL "")

    # VST3-level test: processor/controller from this plugin's own factory code
    add_executable(${DIR}_plugin_tests ${CW_DIR}/tests/TestMain.cpp ${RACK_DIR}/tests/test_rack_plugin.cpp
      ${RACK_DIR}/tests/NoEditor.cpp
      ${RACK_DIR}/plugins/${DIR}/${NAME}Plugin.cpp
      ${vst3sdk_SOURCE_DIR}/public.sdk/source/common/memorystream.cpp
      ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/parameterchanges.cpp
      ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/hostclasses.cpp
      ${vst3sdk_SOURCE_DIR}/public.sdk/source/vst/hosting/pluginterfacesupport.cpp)
    target_include_directories(${DIR}_plugin_tests PRIVATE ${RACK_DIR}/tests ${CW_DIR})
    target_compile_definitions(${DIR}_plugin_tests PRIVATE HEM_RACK_NO_FACTORY=1)
    target_link_libraries(${DIR}_plugin_tests PRIVATE sdk hem_rack_framework hem_rack_ui ${core})
    add_test(NAME ${DIR}_plugin_tests COMMAND ${DIR}_plugin_tests)
    add_test(NAME ${DIR}_vst3_validator COMMAND validator -e "${CMAKE_BINARY_DIR}/VST3/$<CONFIG>/${target}.vst3")
    set_tests_properties(${DIR}_plugin_tests ${DIR}_vst3_validator PROPERTIES LABELS rack)
    set(HEM_RACK_TESTS ${HEM_RACK_TESTS} ${DIR}_plugin_tests CACHE INTERNAL "")

    if(SMTG_LINUX)
      add_executable(${DIR}_shot ${RACK_DIR}/framework/RackShot.cpp ${RACK_DIR}/plugins/${DIR}/${NAME}Plugin.cpp)
      target_compile_definitions(${DIR}_shot PRIVATE HEM_RACK_NO_FACTORY=1)
      target_link_libraries(${DIR}_shot PRIVATE sdk hem_rack_ui ${core})
    endif()
  endif()
endfunction()

if(HEM_BUILD_PLUGINS)
  # processor + controller (no window): plugins and VST3-level tests
  add_library(hem_rack_framework STATIC
    ${RACK_DIR}/framework/RackProcessor.cpp
    ${RACK_DIR}/framework/RackController.cpp)
  target_include_directories(hem_rack_framework PUBLIC ${RACK_DIR}/framework)
  target_link_libraries(hem_rack_framework PUBLIC sdk hem_rack_dsp)
  target_compile_options(hem_rack_framework PRIVATE ${HEM_WARNINGS})
  # faceplate toolkit (VSTGUI): plugins and the screenshot tool
  add_library(hem_rack_ui STATIC ${RACK_DIR}/framework/RackUi.cpp)
  target_include_directories(hem_rack_ui PUBLIC ${RACK_DIR}/framework)
  target_link_libraries(hem_rack_ui PUBLIC vstgui_support hem_rack_dsp)
  target_compile_options(hem_rack_ui PRIVATE ${HEM_WARNINGS})
endif()

hem_rack_plugin(ParamEq parametric_eq
  CORE ${RACK_DIR}/plugins/parametric_eq/ParamEqParams.cpp ${RACK_DIR}/plugins/parametric_eq/ParamEqEngine.cpp
  TEST ${RACK_DIR}/tests/test_parametric_eq.cpp)

hem_rack_plugin(MasterLimiter master_limiter
  CORE ${RACK_DIR}/plugins/master_limiter/MasterLimiterParams.cpp ${RACK_DIR}/plugins/master_limiter/MasterLimiterEngine.cpp
  TEST ${RACK_DIR}/tests/test_master_limiter.cpp)

hem_rack_plugin(Sub808Architect sub808
  CORE ${RACK_DIR}/plugins/sub808/Sub808Params.cpp ${RACK_DIR}/plugins/sub808/Sub808Engine.cpp
  TEST ${RACK_DIR}/tests/test_sub808.cpp)

hem_rack_plugin(TransientShaper transient
  CORE ${RACK_DIR}/plugins/transient/TransientParams.cpp ${RACK_DIR}/plugins/transient/TransientEngine.cpp
  TEST ${RACK_DIR}/tests/test_transient.cpp)
hem_rack_plugin(MixBond mixbond
  CORE ${RACK_DIR}/plugins/mixbond/MixBondParams.cpp ${RACK_DIR}/plugins/mixbond/MixBondEngine.cpp
  TEST ${RACK_DIR}/tests/test_mixbond.cpp)
hem_rack_plugin(TapeSaturator tape
  CORE ${RACK_DIR}/plugins/tape/TapeParams.cpp ${RACK_DIR}/plugins/tape/TapeEngine.cpp
  TEST ${RACK_DIR}/tests/test_tape.cpp)
hem_rack_plugin(LevelPilot levelpilot
  CORE ${RACK_DIR}/plugins/levelpilot/LevelPilotParams.cpp ${RACK_DIR}/plugins/levelpilot/LevelPilotEngine.cpp
  TEST ${RACK_DIR}/tests/test_levelpilot.cpp)

# ---- batch 2: the compressors share plugins/compshared (RackComp engine + faceplate meters)
hem_rack_plugin(Compressor compressor
  CORE ${RACK_DIR}/plugins/compressor/CompressorParams.cpp ${RACK_DIR}/plugins/compshared/RackComp.cpp
  TEST ${RACK_DIR}/tests/test_compressor.cpp)
target_include_directories(hem_rack_compressor_core PUBLIC ${RACK_DIR}/plugins/compshared)

hem_rack_plugin(VcaCompressor vcacomp
  CORE ${RACK_DIR}/plugins/vcacomp/VcaCompressorParams.cpp ${RACK_DIR}/plugins/compshared/RackComp.cpp
  TEST ${RACK_DIR}/tests/test_vcacomp.cpp)
target_include_directories(hem_rack_vcacomp_core PUBLIC ${RACK_DIR}/plugins/compshared)

hem_rack_plugin(OpticalCompressor opticalcomp
  CORE ${RACK_DIR}/plugins/opticalcomp/OpticalCompressorParams.cpp ${RACK_DIR}/plugins/compshared/RackComp.cpp
  TEST ${RACK_DIR}/tests/test_opticalcomp.cpp)
target_include_directories(hem_rack_opticalcomp_core PUBLIC ${RACK_DIR}/plugins/compshared)

hem_rack_plugin(TubeCompressor tubecomp
  CORE ${RACK_DIR}/plugins/tubecomp/TubeCompressorParams.cpp ${RACK_DIR}/plugins/compshared/RackComp.cpp
  TEST ${RACK_DIR}/tests/test_tubecomp.cpp)
target_include_directories(hem_rack_tubecomp_core PUBLIC ${RACK_DIR}/plugins/compshared)

hem_rack_plugin(AnalogTubeSaturator tubesat
  CORE ${RACK_DIR}/plugins/tubesat/TubeSaturatorParams.cpp ${RACK_DIR}/plugins/tubesat/TubeSaturatorEngine.cpp
  TEST ${RACK_DIR}/tests/test_tubesat.cpp)

hem_rack_plugin(StereoDelay stereodelay
  CORE ${RACK_DIR}/plugins/stereodelay/StereoDelayParams.cpp ${RACK_DIR}/plugins/stereodelay/StereoDelayEngine.cpp
  TEST ${RACK_DIR}/tests/test_stereodelay.cpp)

hem_rack_plugin(Reverb reverb
  CORE ${RACK_DIR}/plugins/reverb/ReverbParams.cpp ${RACK_DIR}/plugins/reverb/ReverbEngine.cpp
  TEST ${RACK_DIR}/tests/test_reverb.cpp)

# ---- batch 3: the equalisers share plugins/eqshared (band design, dynamic bands, linear phase, the curve screen)
hem_rack_plugin(Eq6Band eq6
  CORE ${RACK_DIR}/plugins/eq6/Eq6BandParams.cpp ${RACK_DIR}/plugins/eq6/Eq6BandEngine.cpp
  TEST ${RACK_DIR}/tests/test_eq6.cpp)
target_include_directories(hem_rack_eq6_core PUBLIC ${RACK_DIR}/plugins/eqshared)

hem_rack_plugin(DynEq6 dyneq6
  CORE ${RACK_DIR}/plugins/dyneq6/DynEq6Params.cpp ${RACK_DIR}/plugins/dyneq6/DynEq6Engine.cpp
  TEST ${RACK_DIR}/tests/test_dyneq6.cpp)
target_include_directories(hem_rack_dyneq6_core PUBLIC ${RACK_DIR}/plugins/eqshared)

hem_rack_plugin(DynEq8 dyneq8
  CORE ${RACK_DIR}/plugins/dyneq8/DynEq8Params.cpp ${RACK_DIR}/plugins/dyneq8/DynEq8Engine.cpp
  TEST ${RACK_DIR}/tests/test_dyneq8.cpp)
target_include_directories(hem_rack_dyneq8_core PUBLIC ${RACK_DIR}/plugins/eqshared)

hem_rack_plugin(TubePreamp tubepre
  CORE ${RACK_DIR}/plugins/tubepre/TubePreampParams.cpp ${RACK_DIR}/plugins/tubepre/TubePreampEngine.cpp
  TEST ${RACK_DIR}/tests/test_tubepre.cpp)

# Vocal Doubler and ThroatShift share plugins/voiceshared (pitch shifter, formant shifter, pitch tracker)
hem_rack_plugin(VocalDoubler vdoubler
  CORE ${RACK_DIR}/plugins/vdoubler/VocalDoublerParams.cpp ${RACK_DIR}/plugins/vdoubler/VocalDoublerEngine.cpp
  TEST ${RACK_DIR}/tests/test_vdoubler.cpp)
target_include_directories(hem_rack_vdoubler_core PUBLIC ${RACK_DIR}/plugins/voiceshared)
hem_rack_plugin(ThroatShift throatshift
  CORE ${RACK_DIR}/plugins/throatshift/ThroatShiftParams.cpp ${RACK_DIR}/plugins/throatshift/ThroatShiftEngine.cpp
  TEST ${RACK_DIR}/tests/test_throatshift.cpp)
target_include_directories(hem_rack_throatshift_core PUBLIC ${RACK_DIR}/plugins/voiceshared)
hem_rack_plugin(LeadSuite leadsuite
  CORE ${RACK_DIR}/plugins/leadsuite/LeadSuiteParams.cpp ${RACK_DIR}/plugins/leadsuite/LeadSuiteEngine.cpp
  TEST ${RACK_DIR}/tests/test_leadsuite.cpp)
target_include_directories(hem_rack_leadsuite_core PUBLIC ${RACK_DIR}/plugins/eqshared)
hem_rack_plugin(PhaseLab phaselab
  CORE ${RACK_DIR}/plugins/phaselab/PhaseLabParams.cpp ${RACK_DIR}/plugins/phaselab/PhaseLabEngine.cpp
  TEST ${RACK_DIR}/tests/test_phaselab.cpp)
target_include_directories(hem_rack_phaselab_core PUBLIC ${RACK_DIR}/plugins/stereoshared)
hem_rack_plugin(Sipa sipa
  CORE ${RACK_DIR}/plugins/sipa/SipaParams.cpp ${RACK_DIR}/plugins/sipa/SipaEngine.cpp
  TEST ${RACK_DIR}/tests/test_sipa.cpp)
target_include_directories(hem_rack_sipa_core PUBLIC ${RACK_DIR}/plugins/stereoshared)
hem_rack_plugin(Vpra vpra
  CORE ${RACK_DIR}/plugins/vpra/VpraParams.cpp ${RACK_DIR}/plugins/vpra/VpraEngine.cpp
  TEST ${RACK_DIR}/tests/test_vpra.cpp)
target_include_directories(hem_rack_vpra_core PUBLIC ${RACK_DIR}/plugins/stereoshared ${RACK_DIR}/plugins/eqshared)
hem_rack_plugin(VcChannel vcchannel
  CORE ${RACK_DIR}/plugins/vcchannel/VcChannelParams.cpp ${RACK_DIR}/plugins/vcchannel/VcChannelEngine.cpp
  TEST ${RACK_DIR}/tests/test_vcchannel.cpp)
target_include_directories(hem_rack_vcchannel_core PUBLIC ${RACK_DIR}/plugins/voiceshared ${RACK_DIR}/plugins/eqshared)
hem_rack_plugin(VcResynth vcresynth
  CORE ${RACK_DIR}/plugins/vcresynth/VcResynthParams.cpp ${RACK_DIR}/plugins/vcresynth/VcResynthEngine.cpp
  TEST ${RACK_DIR}/tests/test_vcresynth.cpp)
target_include_directories(hem_rack_vcresynth_core PUBLIC ${RACK_DIR}/plugins/voiceshared ${RACK_DIR}/plugins/eqshared ${RACK_DIR}/plugins/fxshared)
hem_rack_plugin(BassBeacon bassbeacon
  CORE ${RACK_DIR}/plugins/bassbeacon/BassBeaconParams.cpp ${RACK_DIR}/plugins/bassbeacon/BassBeaconEngine.cpp
  TEST ${RACK_DIR}/tests/test_bassbeacon.cpp)
hem_rack_plugin(EchoForge echoforge
  CORE ${RACK_DIR}/plugins/echoforge/EchoForgeParams.cpp ${RACK_DIR}/plugins/echoforge/EchoForgeEngine.cpp
  TEST ${RACK_DIR}/tests/test_echoforge.cpp)
hem_rack_plugin(BusFoundry busfoundry
  CORE ${RACK_DIR}/plugins/busfoundry/BusFoundryParams.cpp ${RACK_DIR}/plugins/busfoundry/BusFoundryEngine.cpp
  TEST ${RACK_DIR}/tests/test_busfoundry.cpp)
hem_rack_plugin(DrumKey drumkey
  CORE ${RACK_DIR}/plugins/drumkey/DrumKeyParams.cpp ${RACK_DIR}/plugins/drumkey/DrumKeyEngine.cpp
  TEST ${RACK_DIR}/tests/test_drumkey.cpp)
target_include_directories(hem_rack_drumkey_core PUBLIC ${RACK_DIR}/plugins/voiceshared ${RACK_DIR}/plugins/eqshared)
hem_rack_plugin(BandMotion bandmotion
  CORE ${RACK_DIR}/plugins/bandmotion/BandMotionParams.cpp ${RACK_DIR}/plugins/bandmotion/BandMotionEngine.cpp
  TEST ${RACK_DIR}/tests/test_bandmotion.cpp)
target_include_directories(hem_rack_bandmotion_core PUBLIC ${RACK_DIR}/plugins/eqshared)
hem_rack_plugin(ChamberPlate chamberplate
  CORE ${RACK_DIR}/plugins/chamberplate/ChamberPlateParams.cpp ${RACK_DIR}/plugins/chamberplate/ChamberPlateEngine.cpp
  TEST ${RACK_DIR}/tests/test_chamberplate.cpp)
hem_rack_plugin(ChoirForge choirforge
  CORE ${RACK_DIR}/plugins/choirforge/ChoirForgeParams.cpp ${RACK_DIR}/plugins/choirforge/ChoirForgeEngine.cpp
  TEST ${RACK_DIR}/tests/test_choirforge.cpp)
target_include_directories(hem_rack_choirforge_core PUBLIC ${RACK_DIR}/plugins/voiceshared)
hem_rack_plugin(EmberStrip emberstrip
  CORE ${RACK_DIR}/plugins/emberstrip/EmberStripParams.cpp ${RACK_DIR}/plugins/emberstrip/EmberStripEngine.cpp
  TEST ${RACK_DIR}/tests/test_emberstrip.cpp)
hem_rack_plugin(GlowLevel glowlevel
  CORE ${RACK_DIR}/plugins/glowlevel/GlowLevelParams.cpp ${RACK_DIR}/plugins/glowlevel/GlowLevelEngine.cpp
  TEST ${RACK_DIR}/tests/test_glowlevel.cpp)
hem_rack_plugin(HitContour hitcontour
  CORE ${RACK_DIR}/plugins/hitcontour/HitContourParams.cpp ${RACK_DIR}/plugins/hitcontour/HitContourEngine.cpp
  TEST ${RACK_DIR}/tests/test_hitcontour.cpp)
hem_rack_plugin(ImpactCrown impactcrown
  CORE ${RACK_DIR}/plugins/impactcrown/ImpactCrownParams.cpp ${RACK_DIR}/plugins/impactcrown/ImpactCrownEngine.cpp
  TEST ${RACK_DIR}/tests/test_impactcrown.cpp)
hem_rack_plugin(ImpactGuide impactguide
  CORE ${RACK_DIR}/plugins/impactguide/ImpactGuideParams.cpp ${RACK_DIR}/plugins/impactguide/ImpactGuideEngine.cpp
  TEST ${RACK_DIR}/tests/test_impactguide.cpp)
target_include_directories(hem_rack_impactguide_core PUBLIC ${RACK_DIR}/plugins/eqshared)
hem_rack_plugin(MasterCouncil mastercouncil
  CORE ${RACK_DIR}/plugins/mastercouncil/MasterCouncilParams.cpp ${RACK_DIR}/plugins/mastercouncil/MasterCouncilEngine.cpp
  TEST ${RACK_DIR}/tests/test_mastercouncil.cpp)
hem_rack_plugin(MonitorSphere monitorsphere
  CORE ${RACK_DIR}/plugins/monitorsphere/MonitorSphereParams.cpp ${RACK_DIR}/plugins/monitorsphere/MonitorSphereEngine.cpp
  TEST ${RACK_DIR}/tests/test_monitorsphere.cpp)
target_include_directories(hem_rack_monitorsphere_core PUBLIC ${RACK_DIR}/plugins/fxshared)
hem_rack_plugin(StrikeClamp strikeclamp
  CORE ${RACK_DIR}/plugins/strikeclamp/StrikeClampParams.cpp ${RACK_DIR}/plugins/strikeclamp/StrikeClampEngine.cpp
  TEST ${RACK_DIR}/tests/test_strikeclamp.cpp)
hem_rack_plugin(VoicePress voicepress
  CORE ${RACK_DIR}/plugins/voicepress/VoicePressParams.cpp ${RACK_DIR}/plugins/voicepress/VoicePressEngine.cpp
  TEST ${RACK_DIR}/tests/test_voicepress.cpp)
hem_rack_plugin(SilkContour silkcontour
  CORE ${RACK_DIR}/plugins/silkcontour/SilkContourParams.cpp ${RACK_DIR}/plugins/silkcontour/SilkContourEngine.cpp
  TEST ${RACK_DIR}/tests/test_silkcontour.cpp)
hem_rack_plugin(MotionField motionfield
  CORE ${RACK_DIR}/plugins/motionfield/MotionFieldParams.cpp ${RACK_DIR}/plugins/motionfield/MotionFieldEngine.cpp
  TEST ${RACK_DIR}/tests/test_motionfield.cpp)
hem_rack_plugin(ReelAura reelaura
  CORE ${RACK_DIR}/plugins/reelaura/ReelAuraParams.cpp ${RACK_DIR}/plugins/reelaura/ReelAuraEngine.cpp
  TEST ${RACK_DIR}/tests/test_reelaura.cpp)
# the magnetic core is the rack's own Tape Saturator model
target_include_directories(hem_rack_reelaura_core PUBLIC ${RACK_DIR}/plugins/tape)
target_link_libraries(hem_rack_reelaura_core PUBLIC hem_rack_tape_core)
hem_rack_plugin(PeakCitadel peakcitadel
  CORE ${RACK_DIR}/plugins/peakcitadel/PeakCitadelParams.cpp ${RACK_DIR}/plugins/peakcitadel/PeakCitadelEngine.cpp
  TEST ${RACK_DIR}/tests/test_peakcitadel.cpp)
target_include_directories(hem_rack_peakcitadel_core PUBLIC ${RACK_DIR}/plugins/eqshared)
hem_rack_plugin(ToneCompass tonecompass
  CORE ${RACK_DIR}/plugins/tonecompass/ToneCompassParams.cpp ${RACK_DIR}/plugins/tonecompass/ToneCompassEngine.cpp
  TEST ${RACK_DIR}/tests/test_tonecompass.cpp)
target_include_directories(hem_rack_tonecompass_core PUBLIC ${RACK_DIR}/plugins/eqshared)
hem_rack_plugin(StemCouncil stemcouncil
  CORE ${RACK_DIR}/plugins/stemcouncil/StemCouncilParams.cpp ${RACK_DIR}/plugins/stemcouncil/StemCouncilEngine.cpp
  TEST ${RACK_DIR}/tests/test_stemcouncil.cpp)
hem_rack_plugin(StackLock stacklock
  CORE ${RACK_DIR}/plugins/stacklock/StackLockParams.cpp ${RACK_DIR}/plugins/stacklock/StackLockCore.cpp
       ${RACK_DIR}/plugins/stacklock/StackLockEngine.cpp
  TEST ${RACK_DIR}/tests/test_stacklock.cpp)
target_include_directories(hem_rack_stacklock_core PUBLIC ${RACK_DIR}/plugins/voiceshared)
find_package(Threads REQUIRED)
target_link_libraries(hem_rack_stacklock_core PUBLIC Threads::Threads)
hem_rack_plugin(AirEmber airember
  CORE ${RACK_DIR}/plugins/airember/AirEmberParams.cpp ${RACK_DIR}/plugins/airember/AirEmberEngine.cpp
  TEST ${RACK_DIR}/tests/test_airember.cpp)
hem_rack_plugin(BandCouncil bandcouncil
  CORE ${RACK_DIR}/plugins/bandcouncil/BandCouncilParams.cpp ${RACK_DIR}/plugins/bandcouncil/BandCouncilEngine.cpp
  TEST ${RACK_DIR}/tests/test_bandcouncil.cpp)
target_include_directories(hem_rack_bandcouncil_core PUBLIC ${RACK_DIR}/plugins/eqshared)

# everything the rack CI builds and tests (the CounterWave / mixing plugins are not part of it)
if(HEM_BUILD_PLUGINS)
  add_custom_target(hem_rack_all DEPENDS ${HEM_RACK_PLUGINS} ${HEM_RACK_TESTS} validator)
else()
  add_custom_target(hem_rack_all DEPENDS ${HEM_RACK_TESTS})
endif()

