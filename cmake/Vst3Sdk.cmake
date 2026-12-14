# HEM CounterWave Plugins - Steinberg VST3 SDK (pinned), fetched once at configure time.
# Copyright (c) 2026 Steven Reliford / The Hybrid Elite Mafia. All rights reserved.
include(FetchContent)
set(SMTG_ENABLE_VST3_PLUGIN_EXAMPLES OFF CACHE BOOL "" FORCE)
set(SMTG_ENABLE_VST3_HOSTING_EXAMPLES ON CACHE BOOL "" FORCE)   # builds the validator
set(SMTG_ENABLE_VSTGUI_SUPPORT ON CACHE BOOL "" FORCE)
set(SMTG_RUN_VST_VALIDATOR OFF CACHE BOOL "" FORCE)             # run explicitly by ctest (see below)
set(SMTG_CREATE_PLUGIN_LINK OFF CACHE BOOL "" FORCE)            # never write into the user's VST3 folder while building
set(SMTG_USE_STATIC_CRT ON CACHE BOOL "" FORCE)
set(SMTG_ENABLE_USE_OF_JACK OFF CACHE BOOL "" FORCE)
if(HEM_VST3SDK_DIR)
  set(vst3sdk_SOURCE_DIR ${HEM_VST3SDK_DIR})
else()
  FetchContent_Declare(vst3sdk
    GIT_REPOSITORY https://github.com/steinbergmedia/vst3sdk.git
    GIT_TAG v3.8.1_build_84
    GIT_SHALLOW TRUE
    GIT_SUBMODULES_RECURSE TRUE
    SOURCE_SUBDIR hem_download_only)
  FetchContent_MakeAvailable(vst3sdk)
endif()
set(vst3sdk_SOURCE_DIR ${vst3sdk_SOURCE_DIR} CACHE INTERNAL "")
add_subdirectory(${vst3sdk_SOURCE_DIR} ${CMAKE_BINARY_DIR}/vst3sdk EXCLUDE_FROM_ALL)
smtg_enable_vst3_sdk()

# shared faceplate controls (VSTGUI)
add_library(hem_ui STATIC ${CMAKE_SOURCE_DIR}/shared/hemui/HemViews.cpp)
target_include_directories(hem_ui PUBLIC ${CMAKE_SOURCE_DIR}/shared/hemui ${CMAKE_SOURCE_DIR}/shared/common)
target_link_libraries(hem_ui PUBLIC vstgui_support)
target_compile_options(hem_ui PRIVATE ${HEM_WARNINGS})

# treat the SDK's headers as system headers so our strict warning set only reports our own code
foreach(t sdk sdk_common base pluginterfaces vstgui vstgui_support vstgui_uidescription sdk_hosting)
  if(TARGET ${t})
    set_target_properties(${t} PROPERTIES SYSTEM TRUE)
  endif()
endforeach()
