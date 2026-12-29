#pragma once

#include "DocumentEditSession.h"

#include <QObject>
#include <QtQml/qqml.h>

#include <holonight_shell_config/config_parsers.h>

class ShellSettingsEditModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("ShellSettingsEditModel is created by SettingsApplication")

#define SHELL_PROPERTY(type, name) Q_PROPERTY(type name READ name WRITE set##name NOTIFY name##Changed)
  SHELL_PROPERTY(QString, navigationStyle)
  SHELL_PROPERTY(QStringList, barOrder)
  SHELL_PROPERTY(QStringList, statusOrder)
  SHELL_PROPERTY(bool, statusPackageUpdatesEnabled)
  SHELL_PROPERTY(bool, statusNetworkEnabled)
  SHELL_PROPERTY(bool, statusBluetoothEnabled)
  SHELL_PROPERTY(bool, statusStorageEnabled)
  SHELL_PROPERTY(bool, statusHeadsetEnabled)
  SHELL_PROPERTY(bool, statusAudioEnabled)
  SHELL_PROPERTY(bool, statusBatteryEnabled)
  SHELL_PROPERTY(bool, statusNotificationsEnabled)
  SHELL_PROPERTY(bool, statusKeyboardLayoutEnabled)
  SHELL_PROPERTY(QString, barFillWidth)
  SHELL_PROPERTY(bool, logoEnabled)
  SHELL_PROPERTY(bool, workspacesEnabled)
  SHELL_PROPERTY(bool, activeWindowEnabled)
  SHELL_PROPERTY(bool, playerEnabled)
  SHELL_PROPERTY(bool, statusesEnabled)
  SHELL_PROPERTY(bool, systemTrayEnabled)
  SHELL_PROPERTY(bool, clockEnabled)
  SHELL_PROPERTY(bool, taskbarEnabled)
  SHELL_PROPERTY(bool, taskbarGrouped)
  SHELL_PROPERTY(bool, windowOverviewAccess)
  SHELL_PROPERTY(bool, desktopMenuEnabled)
  SHELL_PROPERTY(int, workspaceCount)
  SHELL_PROPERTY(int, trayMaxItems)
  SHELL_PROPERTY(QString, calendarWeekStart)
  SHELL_PROPERTY(QString, weatherProvider)
  SHELL_PROPERTY(QString, weatherLocationSource)
  SHELL_PROPERTY(QString, weatherApiKey)
  SHELL_PROPERTY(QString, weatherCity)
  SHELL_PROPERTY(QString, weatherCountry)
  SHELL_PROPERTY(QString, weatherGeoApiKey)
  SHELL_PROPERTY(QString, weatherLanguage)
  SHELL_PROPERTY(QVariant, weatherLatitude)
  SHELL_PROPERTY(QVariant, weatherLongitude)
  SHELL_PROPERTY(QString, weatherTempUnit)
  SHELL_PROPERTY(QString, weatherWindUnit)
  SHELL_PROPERTY(QString, weatherPressureUnit)
  SHELL_PROPERTY(bool, weatherShowInBar)
  SHELL_PROPERTY(bool, weatherCompactMode)
  SHELL_PROPERTY(bool, weatherShowFeelsLike)
  SHELL_PROPERTY(bool, weatherShowLocation)
  SHELL_PROPERTY(int, weatherRefreshInterval)
#undef SHELL_PROPERTY
  Q_PROPERTY(DocumentEditSession* document READ document CONSTANT)
  Q_PROPERTY(bool isDirty READ isDirty NOTIFY isDirtyChanged)

 public:
  explicit ShellSettingsEditModel(QObject* parent = nullptr);
#define SHELL_ACCESSORS(type, name) \
  type name() const;                \
  void set##name(type value);
  SHELL_ACCESSORS(QString, navigationStyle)
  SHELL_ACCESSORS(QStringList, barOrder)
  SHELL_ACCESSORS(QStringList, statusOrder)
  SHELL_ACCESSORS(bool, statusPackageUpdatesEnabled)
  SHELL_ACCESSORS(bool, statusNetworkEnabled)
  SHELL_ACCESSORS(bool, statusBluetoothEnabled)
  SHELL_ACCESSORS(bool, statusStorageEnabled)
  SHELL_ACCESSORS(bool, statusHeadsetEnabled)
  SHELL_ACCESSORS(bool, statusAudioEnabled)
  SHELL_ACCESSORS(bool, statusBatteryEnabled)
  SHELL_ACCESSORS(bool, statusNotificationsEnabled)
  SHELL_ACCESSORS(bool, statusKeyboardLayoutEnabled)
  SHELL_ACCESSORS(QString, barFillWidth)
  SHELL_ACCESSORS(bool, logoEnabled)
  SHELL_ACCESSORS(bool, workspacesEnabled)
  SHELL_ACCESSORS(bool, activeWindowEnabled)
  SHELL_ACCESSORS(bool, playerEnabled)
  SHELL_ACCESSORS(bool, statusesEnabled)
  SHELL_ACCESSORS(bool, systemTrayEnabled)
  SHELL_ACCESSORS(bool, clockEnabled)
  SHELL_ACCESSORS(bool, taskbarEnabled)
  SHELL_ACCESSORS(bool, taskbarGrouped)
  SHELL_ACCESSORS(bool, windowOverviewAccess)
  SHELL_ACCESSORS(bool, desktopMenuEnabled)
  SHELL_ACCESSORS(int, workspaceCount)
  SHELL_ACCESSORS(int, trayMaxItems)
  [[nodiscard]] QString calendarWeekStart() const;
  void setcalendarWeekStart(const QString& day);
  SHELL_ACCESSORS(QString, weatherProvider)
  SHELL_ACCESSORS(QString, weatherLocationSource)
  SHELL_ACCESSORS(QString, weatherApiKey)
  SHELL_ACCESSORS(QString, weatherCity)
  SHELL_ACCESSORS(QString, weatherCountry)
  SHELL_ACCESSORS(QString, weatherGeoApiKey)
  SHELL_ACCESSORS(QString, weatherLanguage)
  [[nodiscard]] QVariant weatherLatitude() const;
  void setweatherLatitude(const QVariant& value);
  [[nodiscard]] QVariant weatherLongitude() const;
  void setweatherLongitude(const QVariant& value);
  SHELL_ACCESSORS(QString, weatherTempUnit)
  SHELL_ACCESSORS(QString, weatherWindUnit)
  SHELL_ACCESSORS(QString, weatherPressureUnit)
  SHELL_ACCESSORS(bool, weatherShowInBar)
  SHELL_ACCESSORS(bool, weatherCompactMode)
  SHELL_ACCESSORS(bool, weatherShowFeelsLike)
  SHELL_ACCESSORS(bool, weatherShowLocation)
  SHELL_ACCESSORS(int, weatherRefreshInterval)
#undef SHELL_ACCESSORS
  [[nodiscard]] bool isDirty() const { return document_ != nullptr ? document_->dirty() : current_ != snapshot_; }
  [[nodiscard]] const HoloNight::ShellConfig::ProductConfig& value() const { return current_; }
  void load(const HoloNight::ShellConfig::ProductConfig& value);
  void markSaved();
  Q_INVOKABLE void resetBarLayout();
  Q_INVOKABLE void resetStatuses();
  Q_PROPERTY(QStringList fillTargets READ fillTargets CONSTANT)
  [[nodiscard]] static QStringList fillTargets() { return HoloNight::ShellConfig::BarLayoutConfig::fillTargets(); }
  Q_INVOKABLE void selectWeatherProvider(QString provider);
  Q_INVOKABLE bool selectLocation(const QString& city, const QString& country, double latitude, double longitude);
  [[nodiscard]] DocumentEditSession* document() const { return document_; }
  void attachDocument(DocumentEditSession* document);

 Q_SIGNALS:
#define SHELL_SIGNAL(name) void name##Changed();
  SHELL_SIGNAL(navigationStyle)
  SHELL_SIGNAL(barOrder)
  SHELL_SIGNAL(statusOrder)
  SHELL_SIGNAL(statusPackageUpdatesEnabled)
  SHELL_SIGNAL(statusNetworkEnabled)
  SHELL_SIGNAL(statusBluetoothEnabled)
  SHELL_SIGNAL(statusStorageEnabled)
  SHELL_SIGNAL(statusHeadsetEnabled)
  SHELL_SIGNAL(statusAudioEnabled)
  SHELL_SIGNAL(statusBatteryEnabled)
  SHELL_SIGNAL(statusNotificationsEnabled)
  SHELL_SIGNAL(statusKeyboardLayoutEnabled)
  SHELL_SIGNAL(barFillWidth)
  SHELL_SIGNAL(logoEnabled)
  SHELL_SIGNAL(workspacesEnabled)
  SHELL_SIGNAL(activeWindowEnabled)
  SHELL_SIGNAL(playerEnabled)
  SHELL_SIGNAL(statusesEnabled)
  SHELL_SIGNAL(systemTrayEnabled)
  SHELL_SIGNAL(clockEnabled)
  SHELL_SIGNAL(taskbarEnabled)
  SHELL_SIGNAL(taskbarGrouped)
  SHELL_SIGNAL(windowOverviewAccess)
  SHELL_SIGNAL(desktopMenuEnabled)
  SHELL_SIGNAL(workspaceCount)
  SHELL_SIGNAL(trayMaxItems)
  SHELL_SIGNAL(calendarWeekStart)
  SHELL_SIGNAL(weatherProvider)
  SHELL_SIGNAL(weatherLocationSource)
  SHELL_SIGNAL(weatherApiKey)
  SHELL_SIGNAL(weatherCity)
  SHELL_SIGNAL(weatherCountry)
  SHELL_SIGNAL(weatherGeoApiKey)
  SHELL_SIGNAL(weatherLanguage)
  SHELL_SIGNAL(weatherLatitude)
  SHELL_SIGNAL(weatherLongitude)
  SHELL_SIGNAL(weatherTempUnit)
  SHELL_SIGNAL(weatherWindUnit)
  SHELL_SIGNAL(weatherPressureUnit)
  SHELL_SIGNAL(weatherShowInBar)
  SHELL_SIGNAL(weatherCompactMode)
  SHELL_SIGNAL(weatherShowFeelsLike)
  SHELL_SIGNAL(weatherShowLocation)
  SHELL_SIGNAL(weatherRefreshInterval)
#undef SHELL_SIGNAL
  void isDirtyChanged();

 private:
  QString navigation_style_{"standard"};
  DocumentEditSession* document_{nullptr};
  void changed(void (ShellSettingsEditModel::*signal)(), bool was_dirty);
  HoloNight::ShellConfig::ProductConfig current_;
  HoloNight::ShellConfig::ProductConfig snapshot_;
};
