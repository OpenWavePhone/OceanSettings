cmake_minimum_required(VERSION 3.21)
project(SettingsMobileDataModuleTests LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
find_package(Qt6 6.10 REQUIRED COMPONENTS Core Gui Qml Quick Test)
qt_standard_project_setup(REQUIRES 6.10)
set(settings_sources "${CMAKE_CURRENT_LIST_DIR}/../..")
set_source_files_properties("${settings_sources}/SettingsModuleHost.qml"
    PROPERTIES QT_RESOURCE_ALIAS SettingsModuleHost.qml)
qt_add_qml_module(mobiledata-tests-settings-module
    STATIC
    URI OpenWave.Settings
    VERSION 1.0
    QML_FILES "${settings_sources}/SettingsModuleHost.qml"
    SOURCES
        "${settings_sources}/SettingsModuleRegistry.cpp"
        "${settings_sources}/SettingsModuleRegistry.h"
        "${settings_sources}/SettingsModuleLoader.cpp"
        "${settings_sources}/SettingsModuleLoader.h")
target_link_libraries(mobiledata-tests-settings-module PUBLIC Qt6::Qml Qt6::Quick)
target_include_directories(mobiledata-tests-settings-module PUBLIC "${settings_sources}")
qt_add_executable(settings-mobiledata-module-tests tst_mobiledatamodule.cpp)
target_link_libraries(settings-mobiledata-module-tests PRIVATE
    mobiledata-tests-settings-moduleplugin mobiledata-tests-settings-module Qt6::Test Qt6::Quick Qt6::Gui)
target_compile_definitions(settings-mobiledata-module-tests PRIVATE
    MODULES_DIR="${settings_sources}/resources/Modules"
    STUB_IMPORT_DIR="${CMAKE_CURRENT_LIST_DIR}/../stubs/imports"
    MOCK_DIR="${CMAKE_CURRENT_LIST_DIR}/mocks"
    PROMPTS_DIR="${CMAKE_CURRENT_LIST_DIR}/../wifi/mocks")
enable_testing()
add_test(NAME settings-mobiledata-module COMMAND settings-mobiledata-module-tests)
set_tests_properties(settings-mobiledata-module PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
