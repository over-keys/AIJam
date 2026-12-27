cmake_minimum_required(VERSION 3.24)
project(AIJam VERSION 0.2.10 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(AIJAM_VERSION_DEFINE "AIJAM_VERSION_STRING=\"${PROJECT_VERSION}\"")
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT WIN32)
  message(FATAL_ERROR "This standalone host targets Windows. See tests/ for portable core tests.")
endif()
set(AUDIOCPP_SOURCE "" CACHE PATH "audio.cpp checkout")
set(AUDIOCPP_BIN "" CACHE PATH "Folder containing audiocpp.dll and audiocpp.lib")
set(AUDIOCPP_INCLUDE "${AUDIOCPP_SOURCE}/include")
set(AUDIOCPP_IMPORT "${AUDIOCPP_BIN}/audiocpp.lib")
set(AUDIOCPP_DLL "${AUDIOCPP_BIN}/audiocpp.dll")
foreach(required "${AUDIOCPP_INCLUDE}/audiocpp.h" "${AUDIOCPP_IMPORT}" "${AUDIOCPP_DLL}")
    if(NOT EXISTS "${required}")
        message(FATAL_ERROR "Missing ${required}. Build audio.cpp with all AI Jam patches using build.ps1.")
    endif()
endforeach()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${AUDIOCPP_DLL}")
execute_process(COMMAND "${CMAKE_LINKER}" /dump /exports "${AUDIOCPP_DLL}"
    RESULT_VARIABLE AUDIOCPP_EXPORT_RESULT OUTPUT_VARIABLE AUDIOCPP_EXPORTS ERROR_QUIET)
if(NOT AUDIOCPP_EXPORTS MATCHES "audiocpp_model_load_utf8" OR NOT AUDIOCPP_EXPORT_RESULT STREQUAL "0" OR NOT AUDIOCPP_EXPORTS MATCHES "[ \t]audiocpp_stream_update_mrt3_controls([ \r\n]|$)")
    message(FATAL_ERROR "The selected audiocpp.dll lacks the UTF-8 model or MRT3 live-controls API or cannot be inspected. Rebuild the engine with build.ps1.")
endif()
include(FetchContent)
FetchContent_Declare(JUCE GIT_REPOSITORY https://github.com/juce-framework/JUCE.git GIT_TAG 8.0.12 GIT_SHALLOW TRUE)
FetchContent_MakeAvailable(JUCE)
juce_add_gui_app(AIJam PRODUCT_NAME "AI Jam" VERSION ${PROJECT_VERSION})
target_sources(AIJam PRIVATE src/Main.cpp)
target_include_directories(AIJam PRIVATE "${AUDIOCPP_INCLUDE}")
target_compile_definitions(AIJam PRIVATE ${AIJAM_VERSION_DEFINE} AUDIOCPP_USE_DLL JUCE_ASIO=1 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0)
target_link_libraries(AIJam PRIVATE "${AUDIOCPP_IMPORT}" juce::juce_audio_utils juce::juce_gui_extra juce::juce_recommended_config_flags)
file(GLOB RUNTIME_DLLS CONFIGURE_DEPENDS "${AUDIOCPP_BIN}/*.dll")
add_custom_command(TARGET AIJam POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RUNTIME_DLLS} "$<TARGET_FILE_DIR:AIJam>" COMMAND_EXPAND_LISTS)

# VST3 audio effect. Runtime DLLs are delay-loaded so scanning does not require CUDA.
juce_add_plugin(AIJamPlugin
    VERSION ${PROJECT_VERSION}
    COMPANY_NAME "AI Jam"
    BUNDLE_ID org.aijam.plugin
    PLUGIN_MANUFACTURER_CODE AjAm
    PLUGIN_CODE Aj04
    FORMATS VST3
    PRODUCT_NAME "AI Jam"
    IS_SYNTH FALSE
    NEEDS_MIDI_INPUT FALSE
    NEEDS_MIDI_OUTPUT FALSE
    COPY_PLUGIN_AFTER_BUILD FALSE
    VST3_CATEGORIES Fx)
target_sources(AIJamPlugin PRIVATE src/Plugin.cpp)
target_include_directories(AIJamPlugin PRIVATE "${AUDIOCPP_INCLUDE}")
target_compile_definitions(AIJamPlugin PRIVATE ${AIJAM_VERSION_DEFINE} AIJAM_PLUGIN_DYNAMIC=1 JUCE_ASIO=0 JUCE_WEB_BROWSER=0 JUCE_USE_CURL=0 JUCE_VST3_CAN_REPLACE_VST2=0 NOMINMAX WIN32_LEAN_AND_MEAN)
target_link_libraries(AIJamPlugin PRIVATE juce::juce_audio_processors juce::juce_gui_extra juce::juce_recommended_config_flags)
add_custom_command(TARGET AIJamPlugin_VST3 POST_BUILD COMMAND ${CMAKE_COMMAND} -E copy_if_different ${RUNTIME_DLLS} "$<TARGET_FILE_DIR:AIJamPlugin_VST3>" COMMAND_EXPAND_LISTS)
