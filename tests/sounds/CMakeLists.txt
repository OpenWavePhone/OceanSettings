cmake_minimum_required(VERSION 3.21)
project(SettingsSoundsTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.10 REQUIRED COMPONENTS Core Gui Qml Quick Test)
qt_standard_project_setup(REQUIRES 6.10)
set(settings_sources "${CMAKE_CURRENT_LIST_DIR}/../..")
set_source_files_properties("${settings_sources}/SettingsModuleHost.qml"
    PROPERTIES QT_RESOURCE_ALIAS SettingsModuleHost.qml)
qt_add_qml_module(sounds-tests-settings-module
    STATIC
    URI OpenWave.Settings
    VERSION 1.0
    QML_FILES "${settings_sources}/SettingsModuleHost.qml"
    SOURCES
        "${settings_sources}/SettingsModuleRegistry.cpp"
        "${settings_sources}/SettingsModuleRegistry.h"
        "${settings_sources}/SettingsModuleLoader.cpp"
        "${settings_sources}/SettingsModuleLoader.h")
target_link_libraries(sounds-tests-settings-module PUBLIC Qt6::Qml Qt6::Quick)
target_include_directories(sounds-tests-settings-module PUBLIC "${settings_sources}")
qt_add_executable(settings-sounds-module-tests tst_soundsmodule.cpp)
target_link_libraries(settings-sounds-module-tests PRIVATE
    sounds-tests-settings-moduleplugin sounds-tests-settings-module Qt6::Test Qt6::Quick Qt6::Gui)
target_compile_definitions(settings-sounds-module-tests PRIVATE
    MODULES_DIR="${settings_sources}/resources/Modules"
    STUB_IMPORT_DIR="${CMAKE_CURRENT_LIST_DIR}/../stubs/imports"
    MOCK_DIR="${CMAKE_CURRENT_LIST_DIR}/mocks"
    PROMPTS_DIR="${CMAKE_CURRENT_LIST_DIR}/../wifi/mocks")
set(FFMPEG_AUDIO_DIR "${CMAKE_SYSROOT}/usr/lib/ffmpeg-audio" CACHE PATH "The small FFmpeg for ringtones")
qt_add_executable(settings-ringtone-file-tests tst_ringtonefile.cpp
    "${settings_sources}/RingtoneFile.cpp" "${settings_sources}/RingtoneFile.h")
target_include_directories(settings-ringtone-file-tests PRIVATE "${settings_sources}" "${FFMPEG_AUDIO_DIR}/include")
target_link_libraries(settings-ringtone-file-tests PRIVATE Qt6::Test
    "${FFMPEG_AUDIO_DIR}/lib/libavformat.a" "${FFMPEG_AUDIO_DIR}/lib/libavcodec.a"
    "${FFMPEG_AUDIO_DIR}/lib/libswresample.a" "${FFMPEG_AUDIO_DIR}/lib/libavutil.a" m)
target_compile_definitions(settings-ringtone-file-tests PRIVATE
    SAMPLES_DIR="${settings_sources}/../../third_party/gstreamer/subprojects")
enable_testing()
add_test(NAME settings-ringtone-file COMMAND settings-ringtone-file-tests)
add_test(NAME settings-sounds-module COMMAND settings-sounds-module-tests)
set_tests_properties(settings-sounds-module PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
