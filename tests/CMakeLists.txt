include(GoogleTest)

function(holonight_add_test_exe name)
  add_executable(${name} ${ARGN})
  set_target_properties(${name} PROPERTIES AUTOMOC ON)
  target_compile_features(${name} PRIVATE cxx_std_23)
  target_compile_definitions(${name} PRIVATE TEST_SOURCE_DIR="${CMAKE_SOURCE_DIR}" HOLONIGHT_TESTS)
  gtest_discover_tests(${name}
    DISCOVERY_MODE PRE_TEST
    TEST_FILTER "-ProfileModelTest.AvatarPickerKeyboardAndCancellation"
    PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QML_IMPORT_PATH=${SETTINGS_DEPENDENCY_QML_DIR};QML2_IMPORT_PATH=${SETTINGS_DEPENDENCY_QML_DIR}")
endfunction()

if(BUILD_APP)
  holonight_add_test_exe(test_holonight_settings
    main.cpp
    test_display_arrangement.cpp
    ../apps/settings/src/DisplayArrangementModel.cpp
    ../apps/settings/src/CalendarEditModel.cpp
    test_weather_location_search.cpp
    ../apps/settings/src/WeatherLocationSearch.cpp
    test_settings_session_context.cpp
    ../apps/settings/src/SettingsSessionContext.cpp
    test_configuration_documents.cpp
    test_keyboard_layout.cpp
    test_file_types.cpp
    ../apps/settings/src/FileTypesModel.cpp
    test_trash_settings.cpp
    test_acf005.cpp
    test_acf005_qml_contract.cpp
    test_audio_page.cpp
    ../apps/settings/src/AudioControllerQml.cpp
    ../apps/settings/src/AudioSession.cpp
    ../apps/settings/src/AudioInspection.cpp
    ../apps/settings/src/AudioRecovery.cpp
    test_settings_activation.cpp
    test_wallpaper.cpp
    test_portal_folder_chooser.cpp
    test_profile_model.cpp
    test_password_change.cpp
    ../apps/settings/src/PasswordChangeController.cpp
    ../apps/settings/src/ProfileModel.cpp
    ../apps/settings/src/ProfileAvatar.cpp
    ../apps/settings/src/PortalFolderChooser.cpp
    ../apps/settings/src/WallpaperController.cpp
    ../apps/settings/src/WallpaperModel.cpp
    ../apps/settings/src/DocumentEditSession.cpp
    ../apps/settings/src/AppearanceEditModel.cpp
    ../apps/settings/src/ShellSettingsEditModel.cpp
    ../apps/settings/src/AppearanceFileService.cpp
    ../apps/settings/src/AppearanceAdapterClient.cpp
    ../apps/settings/src/ShellConfigFileService.cpp
    ../apps/settings/src/LabwcTitlebarModel.cpp
    ../apps/settings/src/SettingsSaveCoordinator.cpp
    ../apps/settings/src/KeyboardLayoutEditModel.cpp
    ../apps/settings/src/ShortcutEditModel.cpp
    test_shortcuts.cpp
    ../apps/settings/src/TrashSettingsModel.cpp
    ../apps/settings/src/FileRevision.cpp
    ../apps/settings/src/theme_swatch_tokens.cpp
    ../apps/settings/src/ShellStatusService.cpp
    ../apps/settings/src/FontListModel.cpp
    ../apps/settings/src/SettingsActivationService.cpp
  )
  foreach(style IN ITEMS Holonight Fusion)
    add_test(NAME settings_profile_${style}
      COMMAND dbus-run-session -- $<TARGET_FILE:test_holonight_settings>
        --gtest_filter=ProfileModelTest.AvatarPickerKeyboardAndCancellation)
    set_tests_properties(settings_profile_${style} PROPERTIES
      ENVIRONMENT "QT_QUICK_BACKEND=software;QT_QUICK_CONTROLS_STYLE=${style};QML_IMPORT_PATH=${SETTINGS_DEPENDENCY_QML_DIR}"
      TIMEOUT 25)
  endforeach()
  target_include_directories(test_holonight_settings PRIVATE ${CMAKE_SOURCE_DIR}/apps/settings/src)
  target_link_libraries(test_holonight_settings PRIVATE
    PkgConfig::GIO Qt6::Xml
    HoloNightSystem::Audio Qt6::Concurrent PkgConfig::ALSA PkgConfig::PIPEWIRE PkgConfig::PULSE
    Holonight::Trash HoloNightSystem::Compositor PkgConfig::XKBREGISTRY shortcut_recorder HoloNight::Config HoloNightShellConfig::Config HoloNightCalendar::Client HolonightQt::Appearance HolonightQt::Theme
    HolonightSearch::Search
    GTest::gtest GTest::gmock Qt6::Gui Qt6::DBus
    Qt6::Qml Qt6::Quick Qt6::Test Qt6::Network)
endif()

add_test(NAME acf005_package_consumer
  COMMAND ${CMAKE_COMMAND}
    -DSOURCE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/package-consumer
    -DBINARY_DIR=${CMAKE_CURRENT_BINARY_DIR}/package-consumer-build
    "-DPROVIDER_PREFIX=${CMAKE_PREFIX_PATH}"
    -P ${CMAKE_CURRENT_SOURCE_DIR}/run_package_consumer.cmake)

add_test(NAME acf005_clean_break
  COMMAND ${CMAKE_COMMAND}
    -DPROJECT_ROOT=${CMAKE_SOURCE_DIR}
    -P ${CMAKE_CURRENT_SOURCE_DIR}/check_acf005_clean_break.cmake)

if(ENABLE_COVERAGE)
  foreach(test_exe IN ITEMS test_holonight_settings)
    if(TARGET ${test_exe})
      target_compile_options(${test_exe} PRIVATE --coverage)
      target_link_options(${test_exe} PRIVATE --coverage)
    endif()
  endforeach()
  add_custom_target(coverage
    COMMAND ${CMAKE_COMMAND} -E rm -rf ${CMAKE_BINARY_DIR}/coverage
    COMMAND ${CMAKE_COMMAND} -E make_directory ${CMAKE_BINARY_DIR}/coverage
    COMMAND ${CMAKE_CTEST_COMMAND} --output-on-failure
    COMMAND ${GCOVR} --root ${CMAKE_SOURCE_DIR}
      --filter "${CMAKE_SOURCE_DIR}/apps/settings/"
      --filter "${CMAKE_SOURCE_DIR}/libs/holonight-config/"
      --html-details ${CMAKE_BINARY_DIR}/coverage/index.html
      --exclude-unreachable-branches --print-summary
    WORKING_DIRECTORY ${CMAKE_BINARY_DIR}
    DEPENDS test_holonight_settings)
endif()
add_test(
  NAME settings_activation_prefix_system
  COMMAND ${CMAKE_COMMAND}
    -DSETTINGS_SOURCE_DIR=${PROJECT_SOURCE_DIR}
    -DTEST_PREFIX=/usr
    -DEXPECTED_EXEC=/usr/bin/holonight-settings
    -P ${CMAKE_CURRENT_SOURCE_DIR}/test_settings_activation_prefix.cmake)

add_test(
  NAME settings_activation_prefix_custom
  COMMAND ${CMAKE_COMMAND}
    -DSETTINGS_SOURCE_DIR=${PROJECT_SOURCE_DIR}
    -DTEST_PREFIX=/opt/holonight-test
    -DEXPECTED_EXEC=/opt/holonight-test/bin/holonight-settings
    -P ${CMAKE_CURRENT_SOURCE_DIR}/test_settings_activation_prefix.cmake)

find_package(Python3 REQUIRED COMPONENTS Interpreter)
add_test(NAME settings_qml_import_policy
  COMMAND ${Python3_EXECUTABLE} ${PROJECT_SOURCE_DIR}/scripts/check-qml-import-policy.py)
add_test(NAME settings_qml_import_policy_fixtures
  COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/test_qml_import_policy.py)
if(BUILD_APP)
  foreach(style IN ITEMS default environment)
    add_test(NAME settings_controls_${style}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_settings_startup.py
        $<TARGET_FILE:settings_controls_acceptance> ${SETTINGS_DEPENDENCY_QML_DIR} ${style} --acceptance)
    set_tests_properties(settings_controls_${style} PROPERTIES TIMEOUT 45)
  endforeach()
  foreach(mode IN ITEMS default environment command-line configuration)
    add_test(NAME settings_startup_${mode}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_settings_startup.py
        $<TARGET_FILE:holonight-settings> ${SETTINGS_DEPENDENCY_QML_DIR} ${mode})
    set_tests_properties(settings_startup_${mode} PROPERTIES TIMEOUT 15)
  endforeach()
endif()

if(BUILD_APP)
  foreach(order IN ITEMS settings wallpaper)
    set(wallpaper_args)
    if(order STREQUAL "wallpaper")
      set(wallpaper_args --wallpaper)
    endif()
    add_test(NAME wallpaper_opening_order_${order}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_wallpaper_startup.py
        $<TARGET_FILE:wallpaper_acceptance> ${wallpaper_args})
    set_tests_properties(wallpaper_opening_order_${order} PROPERTIES TIMEOUT 30)
  endforeach()
  foreach(action IN ITEMS wallpaper settings)
    set(action_args)
    if(action STREQUAL "settings")
      set(action_args --settings-action)
    endif()
    add_test(NAME settings_cold_activation_${action}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_wallpaper_startup.py
        $<TARGET_FILE:wallpaper_acceptance> --dbus-activated ${action_args})
    set_tests_properties(settings_cold_activation_${action} PROPERTIES TIMEOUT 30)
  endforeach()
endif()

if(BUILD_APP)
  add_test(NAME settings_calendar_save_reload
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_settings_startup.py
      $<TARGET_FILE:settings_controls_acceptance> ${SETTINGS_DEPENDENCY_QML_DIR} default --acceptance --calendar)
  set_tests_properties(settings_calendar_save_reload PROPERTIES TIMEOUT 45)
  add_test(NAME settings_weather_save_reload
    COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_settings_startup.py
      $<TARGET_FILE:settings_controls_acceptance> ${SETTINGS_DEPENDENCY_QML_DIR} default --acceptance --weather)
  set_tests_properties(settings_weather_save_reload PROPERTIES TIMEOUT 45)
endif()

if(BUILD_APP)
  foreach(compositor IN ITEMS hyprland sway unknown)
    add_test(NAME settings_session_${compositor}
      COMMAND ${Python3_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/check_settings_startup.py
        $<TARGET_FILE:settings_controls_acceptance> ${SETTINGS_DEPENDENCY_QML_DIR} default --acceptance --compositor ${compositor})
    set_tests_properties(settings_session_${compositor} PROPERTIES TIMEOUT 45)
  endforeach()
endif()

if(BUILD_APP)
add_executable(test_bluetooth_presentation bluetooth_main.cpp test_bluetooth_presentation.cpp
  ../apps/settings/src/BluetoothControllerQml.cpp ../apps/settings/src/BluetoothControllerQml.h)
target_include_directories(test_bluetooth_presentation PRIVATE ${PROJECT_SOURCE_DIR}/apps/settings/src)
target_link_libraries(test_bluetooth_presentation PRIVATE HoloNightSystem::Bluetooth Qt6::Qml Qt6::Gui Qt6::Quick Qt6::Test GTest::gtest GTest::gmock)
target_compile_definitions(test_bluetooth_presentation PRIVATE TEST_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
add_test(NAME bluetooth_presentation COMMAND test_bluetooth_presentation)
set_tests_properties(bluetooth_presentation PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen;QT_QUICK_CONTROLS_STYLE=Holonight;QML_IMPORT_PATH=${SETTINGS_DEPENDENCY_QML_DIR}")
file(GLOB bluetooth_icons CONFIGURE_DEPENDS "${PROJECT_SOURCE_DIR}/assets/settings-navigation/*.svg")
qt6_add_resources(test_bluetooth_presentation "bluetooth_icons"
    PREFIX "/HolonightSettings" BASE "${PROJECT_SOURCE_DIR}/assets" FILES ${bluetooth_icons})
endif()
