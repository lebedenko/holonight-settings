set(SETTINGS_QML_FILES
    qml/SettingsDialog.qml
    qml/SettingsWindow.qml
    qml/WallpaperWindow.qml
    qml/NavPanel.qml
    qml/ContentStack.qml
    qml/PlaceholderPage.qml
    qml/OverridePanel.qml
    qml/FooterBar.qml
    qml/AppearancePage.qml
    qml/TitlebarEditor.qml
    qml/ColorSchemeSwatchCard.qml
    qml/EdgeFadeOverlay.qml
    qml/KeyboardPage.qml
    qml/ShortcutComparison.qml
    qml/ShortcutDialogs.qml
    qml/ShortcutKeys.qml
    qml/ShortcutList.qml
    qml/ShortcutMenu.qml
    qml/ShortcutRecording.qml
    qml/ShortcutSheet.qml
    qml/ShortcutsPage.qml
    qml/ShortcutFormat.js
    qml/BarPage.qml
    qml/CalendarPage.qml
    qml/NotificationsPage.qml
    qml/WeatherPage.qml
    qml/IntegrationsPage.qml
    qml/BluetoothPage.qml
    qml/BluetoothAdapterCard.qml
    qml/BluetoothDeviceIcon.qml
    qml/BluetoothDeviceList.qml
    qml/BluetoothDeviceDetails.qml
    qml/BluetoothStatus.qml
    qml/BluetoothPairing.qml
    qml/AudioPage.qml
    qml/DisplaysPage.qml
    qml/FileTypesPage.qml
    qml/TrashPage.qml
    qml/ProfilePage.qml
)

foreach(qml_file IN LISTS SETTINGS_QML_FILES)
  cmake_path(ABSOLUTE_PATH qml_file
        BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}"
        NORMALIZE
        OUTPUT_VARIABLE qml_absolute)
  cmake_path(RELATIVE_PATH qml_absolute
        BASE_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/qml"
        OUTPUT_VARIABLE qml_alias)
  set_source_files_properties("${qml_file}" PROPERTIES QT_RESOURCE_ALIAS "${qml_alias}")
endforeach()

set_source_files_properties(qml/ShortcutFormat.js PROPERTIES QT_QML_SKIP_QMLDIR_ENTRY TRUE)

function(add_settings_application target main_source)
  qt_add_executable(${target}
      ${main_source}
      src/SettingsApplication.h
      src/SettingsApplication.cpp
      src/SettingsActivationService.h
      src/SettingsActivationService.cpp
  )

  qt_add_qml_module(${target}
      OUTPUT_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}/qml/${target}/HolonightSettings"
      URI HolonightSettings
      VERSION 1.0
      RESOURCE_PREFIX "/qt/qml"
      NO_IMPORT_SCAN
      QML_FILES ${SETTINGS_QML_FILES}
      SOURCES
          src/PortalFolderChooser.h
          src/PortalFolderChooser.cpp
          src/WallpaperController.h
          src/WallpaperController.cpp
          src/WallpaperModel.h
          src/WallpaperModel.cpp
          src/SettingsSessionContext.h
          src/SettingsSessionContext.cpp
          src/DocumentEditSession.h
          src/DocumentEditSession.cpp
          src/AppearanceEditModel.h
          src/AppearanceEditModel.cpp
          src/CalendarEditModel.cpp
          src/CalendarEditModel.h
          src/NotificationSettingsClient.h
          src/NotificationSettingsClient.cpp
          src/WeatherLocationSearch.h
          src/WeatherLocationSearch.cpp
          src/ShellSettingsEditModel.h
          src/ShellSettingsEditModel.cpp
          src/AppearanceFileService.h
          src/AppearanceFileService.cpp
          src/AppearanceAdapterClient.h
          src/AppearanceAdapterClient.cpp
          src/ShellConfigFileService.h
          src/ShellConfigFileService.cpp
          src/LabwcTitlebarModel.h
          src/LabwcTitlebarModel.cpp
          src/SettingsSaveCoordinator.h
          src/SettingsSaveCoordinator.cpp
          src/ProfileModel.h
          src/DisplayArrangementModel.h
          src/DisplayArrangementModel.cpp
          src/ProfileAvatar.h
          src/ProfileAvatar.cpp
          src/ProfileModel.cpp
          src/PasswordChangeController.h
          src/PasswordChangeController.cpp
          src/FileTypesModel.h
          src/FileTypesModel.cpp
          src/TrashSettingsModel.h
          src/KeyboardLayoutEditModel.h
          src/KeyboardLayoutEditModel.cpp
          src/ShortcutEditModel.cpp
          src/ShortcutEditModel.h
          src/TrashSettingsModel.cpp
          src/FileRevision.h
          src/FileRevision.cpp
          src/theme_swatch_tokens.h
          src/theme_swatch_tokens.cpp
          src/FontListModel.h
          src/FontListModel.cpp
          src/ShellStatusService.h
          src/ShellStatusService.cpp
          src/BluetoothControllerQml.h
          src/BluetoothControllerQml.cpp
          src/AudioControllerQml.h
          src/AudioControllerQml.cpp
          src/AudioSession.h
          src/AudioSession.cpp
          src/AudioInspection.cpp
          src/AudioRecovery.cpp
  )

  file(GLOB SETTINGS_NAVIGATION_ICONS CONFIGURE_DEPENDS
      "${PROJECT_SOURCE_DIR}/assets/settings-navigation/*.svg"
  )
  qt6_add_resources(${target} "settings_navigation_icons"
      PREFIX "/HolonightSettings"
      BASE "${PROJECT_SOURCE_DIR}/assets"
      FILES
          ${SETTINGS_NAVIGATION_ICONS}
          "${PROJECT_SOURCE_DIR}/assets/wallpaper-navigation/display.svg"
          "${PROJECT_SOURCE_DIR}/assets/wallpaper-navigation/displays.svg"
          "${PROJECT_SOURCE_DIR}/assets/wallpaper-navigation/heart.svg"
          "${PROJECT_SOURCE_DIR}/assets/wallpaper-navigation/heart-filled.svg"
          "${PROJECT_SOURCE_DIR}/assets/wallpaper-navigation/folder-add.svg"
          "${PROJECT_SOURCE_DIR}/assets/wallpaper-navigation/folder.svg"
          "${PROJECT_SOURCE_DIR}/assets/wallpaper-navigation/gallery.svg"
          "${PROJECT_SOURCE_DIR}/assets/wallpaper-navigation/landscape.svg"
          "${PROJECT_SOURCE_DIR}/assets/wallpaper-navigation/pictures.svg"
          "${PROJECT_SOURCE_DIR}/assets/holonight-settings.svg"
  )

  target_link_libraries(${target} PRIVATE
      Holonight::Trash
      HoloNight::Config
      HoloNightShellConfig::Config HoloNightCalendar::Client
      HoloNightSystem::Compositor PkgConfig::XKBREGISTRY shortcut_recorder
      HoloNightSystem::Bluetooth
      HoloNightSystem::Audio
      PkgConfig::GIO Qt6::Xml
      PkgConfig::PULSE PkgConfig::ALSA PkgConfig::PIPEWIRE Qt6::Concurrent
      HolonightQt::Appearance
      HolonightQt::Theme
      HolonightSearch::Search
      Qt6::Core
      Qt6::Gui
      Qt6::Quick
      Qt6::Qml
      Qt6::Network
      Qt6::DBus
  )

  target_compile_definitions(${target} PRIVATE
      HOLONIGHT_SETTINGS_VERSION="${PROJECT_VERSION}"
  )

  target_include_directories(${target} PRIVATE
      ${CMAKE_CURRENT_SOURCE_DIR}/src
  )

  target_compile_features(${target} PRIVATE cxx_std_23)

  qt_add_resources(${target} controls_config
      PREFIX "/"
      FILES qtquickcontrols2.conf
  )
  target_compile_definitions(${target} PRIVATE
      SETTINGS_BUILD_DIR="$<TARGET_FILE_DIR:${target}>"
      SETTINGS_DEPENDENCY_QML_DIR="${SETTINGS_DEPENDENCY_QML_DIR}"
      SETTINGS_INSTALLED_QML_DIR="${CMAKE_INSTALL_LIBDIR}/qt6/qml"
  )
endfunction()

add_settings_application(holonight-settings src/main.cpp)
if(BUILD_TESTS)
  add_settings_application(settings_controls_acceptance "${PROJECT_SOURCE_DIR}/tests/settings_controls_acceptance.cpp")
  target_link_libraries(settings_controls_acceptance PRIVATE Qt6::Test)
  add_settings_application(wallpaper_acceptance "${PROJECT_SOURCE_DIR}/tests/wallpaper_acceptance.cpp")
  target_link_libraries(wallpaper_acceptance PRIVATE Qt6::Test)
endif()

install(TARGETS holonight-settings DESTINATION ${CMAKE_INSTALL_BINDIR})
install(
    FILES ${PROJECT_SOURCE_DIR}/assets/holonight-settings.svg
    DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps
)
install(
    FILES ${PROJECT_SOURCE_DIR}/data/applications/org.holonight.Settings.desktop
          ${PROJECT_SOURCE_DIR}/data/applications/org.holonight.Wallpaper.desktop
    DESTINATION ${CMAKE_INSTALL_DATADIR}/applications
)
include(${PROJECT_SOURCE_DIR}/cmake/ConfigureSettingsActivation.cmake)
configure_settings_activation_service(${CMAKE_CURRENT_BINARY_DIR}/org.holonight.Settings.service)
install(
    FILES ${CMAKE_CURRENT_BINARY_DIR}/org.holonight.Settings.service
    DESTINATION ${CMAKE_INSTALL_DATADIR}/dbus-1/services
)
