#include "ShellSettingsEditModel.h"

#include <algorithm>
#include <cmath>

ShellSettingsEditModel::ShellSettingsEditModel(QObject* parent) : QObject(parent) {}
QStringList ShellSettingsEditModel::barOrder() const { return current_.bar.order; }
QString ShellSettingsEditModel::barFillWidth() const { return current_.bar.fill_width; }
void ShellSettingsEditModel::setbarOrder(QStringList order) {
  if (order == current_.bar.order || !std::ranges::is_permutation(order, current_.bar.order)) {
    return;
  }
  const bool dirty = isDirty();
  current_.bar.order = std::move(order);
  changed(&ShellSettingsEditModel::barOrderChanged, dirty);
}
QStringList ShellSettingsEditModel::statusOrder() const { return current_.bar.status_order; }
void ShellSettingsEditModel::setstatusOrder(QStringList order) {
  if (order == current_.bar.status_order || !std::ranges::is_permutation(order, current_.bar.status_order)) {
    return;
  }
  const bool dirty = isDirty();
  current_.bar.status_order = std::move(order);
  changed(&ShellSettingsEditModel::statusOrderChanged, dirty);
}
void ShellSettingsEditModel::resetStatuses() {
  if (document_ == nullptr) {
    return;
  }
  for (const auto* property : {
           "statusOrder",
           "statusPackageUpdatesEnabled",
           "statusNetworkEnabled",
           "statusBluetoothEnabled",
           "statusStorageEnabled",
           "statusHeadsetEnabled",
           "statusAudioEnabled",
           "statusBatteryEnabled",
           "statusNotificationsEnabled",
           "statusKeyboardLayoutEnabled",
       }) {
    document_->reset(property);
  }
}
void ShellSettingsEditModel::setbarFillWidth(QString target) {
  if (target == current_.bar.fill_width || !fillTargets().contains(target)) {
    return;
  }
  const bool dirty = isDirty();
  current_.bar.fill_width = std::move(target);
  changed(&ShellSettingsEditModel::barFillWidthChanged, dirty);
}
void ShellSettingsEditModel::resetBarLayout() {
  if (document_ == nullptr) {
    return;
  }
  for (const auto* property : {
           "barOrder",
           "barFillWidth",
           "logoEnabled",
           "workspacesEnabled",
           "activeWindowEnabled",
           "playerEnabled",
           "statusesEnabled",
           "systemTrayEnabled",
           "clockEnabled",
           "taskbarEnabled",
           "weatherShowInBar",
       }) {
    document_->reset(property);
  }
}

#define SECTION_SWITCH(name, id, member)                                                  \
  bool ShellSettingsEditModel::name() const { return !current_.bar.member.contains(id); } \
  void ShellSettingsEditModel::set##name(bool enabled) {                                  \
    if (enabled == name()) return;                                                        \
    const bool dirty = isDirty();                                                         \
    if (enabled)                                                                          \
      current_.bar.member.removeAll(id);                                                  \
    else                                                                                  \
      current_.bar.member.append(id);                                                     \
    changed(&ShellSettingsEditModel::name##Changed, dirty);                               \
  }
SECTION_SWITCH(logoEnabled, "logo", disabled)
SECTION_SWITCH(workspacesEnabled, "workspaces", disabled)
SECTION_SWITCH(activeWindowEnabled, "active_window", disabled)
SECTION_SWITCH(playerEnabled, "player", disabled)
SECTION_SWITCH(statusesEnabled, "statuses", disabled)
SECTION_SWITCH(systemTrayEnabled, "systemtray", disabled)
SECTION_SWITCH(clockEnabled, "clock", disabled)
SECTION_SWITCH(statusPackageUpdatesEnabled, "package_updates", disabled_statuses)
SECTION_SWITCH(statusNetworkEnabled, "network", disabled_statuses)
SECTION_SWITCH(statusBluetoothEnabled, "bluetooth", disabled_statuses)
SECTION_SWITCH(statusStorageEnabled, "storage", disabled_statuses)
SECTION_SWITCH(statusHeadsetEnabled, "headset", disabled_statuses)
SECTION_SWITCH(statusAudioEnabled, "audio", disabled_statuses)
SECTION_SWITCH(statusBatteryEnabled, "battery", disabled_statuses)
SECTION_SWITCH(statusNotificationsEnabled, "notifications", disabled_statuses)
SECTION_SWITCH(statusKeyboardLayoutEnabled, "keyboard_layout", disabled_statuses)
#undef SECTION_SWITCH
bool ShellSettingsEditModel::taskbarEnabled() const { return current_.taskbar.enabled; }
bool ShellSettingsEditModel::taskbarGrouped() const { return current_.taskbar.grouped; }
bool ShellSettingsEditModel::windowOverviewAccess() const { return current_.taskbar.overview_access; }
bool ShellSettingsEditModel::desktopMenuEnabled() const { return current_.taskbar.desktop_menu; }
int ShellSettingsEditModel::workspaceCount() const { return current_.bar_workspaces.count; }
int ShellSettingsEditModel::trayMaxItems() const { return current_.bar_system_tray.max_items; }
QString ShellSettingsEditModel::calendarWeekStart() const {
  return current_.calendar.week_start_day == HoloNight::ShellConfig::WeekStartDay::Sunday ? "Sun" : "Mon";
}
void ShellSettingsEditModel::setcalendarWeekStart(const QString& day) {
  if (day == calendarWeekStart() || (day != "Mon" && day != "Sun")) {
    return;
  }
  const bool dirty = isDirty();
  using Day = HoloNight::ShellConfig::WeekStartDay;
  current_.calendar.week_start_day = day == "Sun" ? Day::Sunday : Day::Monday;
  changed(&ShellSettingsEditModel::calendarWeekStartChanged, dirty);
}
QString ShellSettingsEditModel::weatherProvider() const { return current_.weather.provider; }
QString ShellSettingsEditModel::weatherLocationSource() const { return current_.weather.location_source; }
QString ShellSettingsEditModel::weatherApiKey() const { return current_.weather.api_key; }
QString ShellSettingsEditModel::weatherCity() const { return current_.weather.city; }
QString ShellSettingsEditModel::weatherCountry() const { return current_.weather.country; }
QString ShellSettingsEditModel::weatherGeoApiKey() const { return current_.weather.geo_api_key; }
QString ShellSettingsEditModel::weatherLanguage() const { return current_.weather.lang; }
QVariant ShellSettingsEditModel::weatherLatitude() const {
  return current_.weather.latitude ? QVariant(*current_.weather.latitude) : QVariant();
}
QVariant ShellSettingsEditModel::weatherLongitude() const {
  return current_.weather.longitude ? QVariant(*current_.weather.longitude) : QVariant();
}
QString ShellSettingsEditModel::weatherTempUnit() const { return current_.weather.temp_unit; }
QString ShellSettingsEditModel::weatherWindUnit() const { return current_.weather.wind_unit; }
QString ShellSettingsEditModel::weatherPressureUnit() const { return current_.weather.pressure_unit; }
bool ShellSettingsEditModel::weatherShowInBar() const { return current_.weather.show_in_bar; }
bool ShellSettingsEditModel::weatherCompactMode() const { return current_.weather.compact_mode; }
bool ShellSettingsEditModel::weatherShowFeelsLike() const { return current_.weather.show_feels_like; }
bool ShellSettingsEditModel::weatherShowLocation() const { return current_.weather.show_location; }
int ShellSettingsEditModel::weatherRefreshInterval() const { return current_.weather.refresh_interval; }

void ShellSettingsEditModel::changed(void (ShellSettingsEditModel::*signal)(), bool was_dirty) {
  emit(this->*signal)();
  if (document_ == nullptr && was_dirty != isDirty()) {
    emit isDirtyChanged();
  }
}
void ShellSettingsEditModel::setworkspaceCount(int value) {
  const bool was_dirty = isDirty();
  if (current_.bar_workspaces.count == value) {
    return;
  }
  current_.bar_workspaces.count = value;
  changed(&ShellSettingsEditModel::workspaceCountChanged, was_dirty);
}
void ShellSettingsEditModel::settrayMaxItems(int value) {
  const bool was_dirty = isDirty();
  if (current_.bar_system_tray.max_items == value) {
    return;
  }
  current_.bar_system_tray.max_items = value;
  changed(&ShellSettingsEditModel::trayMaxItemsChanged, was_dirty);
}
#define STRING_SETTER(name, member)                             \
  void ShellSettingsEditModel::set##name(QString value) {       \
    const bool was_dirty = isDirty();                           \
    if (member == value) {                                      \
      return;                                                   \
    }                                                           \
    member = std::move(value);                                  \
    changed(&ShellSettingsEditModel::name##Changed, was_dirty); \
  }
STRING_SETTER(weatherProvider, current_.weather.provider)
STRING_SETTER(weatherLocationSource, current_.weather.location_source)
STRING_SETTER(weatherApiKey, current_.weather.api_key)
STRING_SETTER(weatherCity, current_.weather.city)
STRING_SETTER(weatherCountry, current_.weather.country)
STRING_SETTER(weatherGeoApiKey, current_.weather.geo_api_key)
STRING_SETTER(weatherLanguage, current_.weather.lang)
STRING_SETTER(weatherTempUnit, current_.weather.temp_unit)
STRING_SETTER(weatherWindUnit, current_.weather.wind_unit)
STRING_SETTER(weatherPressureUnit, current_.weather.pressure_unit)
#undef STRING_SETTER
#define BOOL_SETTER(name, member)                               \
  void ShellSettingsEditModel::set##name(bool value) {          \
    const bool was_dirty = isDirty();                           \
    if (member == value) {                                      \
      return;                                                   \
    }                                                           \
    member = value;                                             \
    changed(&ShellSettingsEditModel::name##Changed, was_dirty); \
  }
BOOL_SETTER(taskbarEnabled, current_.taskbar.enabled)
BOOL_SETTER(taskbarGrouped, current_.taskbar.grouped)
BOOL_SETTER(windowOverviewAccess, current_.taskbar.overview_access)
BOOL_SETTER(desktopMenuEnabled, current_.taskbar.desktop_menu)
BOOL_SETTER(weatherShowInBar, current_.weather.show_in_bar)
BOOL_SETTER(weatherCompactMode, current_.weather.compact_mode)
BOOL_SETTER(weatherShowFeelsLike, current_.weather.show_feels_like)
BOOL_SETTER(weatherShowLocation, current_.weather.show_location)
#undef BOOL_SETTER
void ShellSettingsEditModel::setweatherRefreshInterval(int value) {
  const bool was_dirty = isDirty();
  if (current_.weather.refresh_interval == value) {
    return;
  }
  current_.weather.refresh_interval = value;
  changed(&ShellSettingsEditModel::weatherRefreshIntervalChanged, was_dirty);
}

void ShellSettingsEditModel::load(const HoloNight::ShellConfig::ProductConfig& value) {
  const bool dirty = isDirty();
  current_ = value;
  snapshot_ = value;
  emit barOrderChanged();
  emit statusOrderChanged();
  emit statusPackageUpdatesEnabledChanged();
  emit statusNetworkEnabledChanged();
  emit statusBluetoothEnabledChanged();
  emit statusStorageEnabledChanged();
  emit statusHeadsetEnabledChanged();
  emit statusAudioEnabledChanged();
  emit statusBatteryEnabledChanged();
  emit statusNotificationsEnabledChanged();
  emit statusKeyboardLayoutEnabledChanged();
  emit barFillWidthChanged();
  emit logoEnabledChanged();
  emit workspacesEnabledChanged();
  emit activeWindowEnabledChanged();
  emit playerEnabledChanged();
  emit statusesEnabledChanged();
  emit systemTrayEnabledChanged();
  emit clockEnabledChanged();
  emit taskbarEnabledChanged();
  emit taskbarGroupedChanged();
  emit windowOverviewAccessChanged();
  emit desktopMenuEnabledChanged();
  emit workspaceCountChanged();
  emit trayMaxItemsChanged();
  emit calendarWeekStartChanged();
  emit weatherProviderChanged();
  emit weatherLocationSourceChanged();
  emit weatherApiKeyChanged();
  emit weatherCityChanged();
  emit weatherCountryChanged();
  emit weatherGeoApiKeyChanged();
  emit weatherLanguageChanged();
  emit weatherLatitudeChanged();
  emit weatherLongitudeChanged();
  emit weatherTempUnitChanged();
  emit weatherWindUnitChanged();
  emit weatherPressureUnitChanged();
  emit weatherShowInBarChanged();
  emit weatherCompactModeChanged();
  emit weatherShowFeelsLikeChanged();
  emit weatherShowLocationChanged();
  emit weatherRefreshIntervalChanged();
  if (dirty) {
    emit isDirtyChanged();
  }
}
void ShellSettingsEditModel::markSaved() {
  const bool dirty = isDirty();
  snapshot_ = current_;
  if (dirty) {
    emit isDirtyChanged();
  }
}

void ShellSettingsEditModel::attachDocument(DocumentEditSession* document) {
  document_ = document;
  connect(document_, &DocumentEditSession::dirtyChanged, this, &ShellSettingsEditModel::isDirtyChanged);
}

void ShellSettingsEditModel::setweatherLatitude(const QVariant& value) {
  const bool was_dirty = isDirty();
  current_.weather.latitude = value.isValid() ? std::optional<double>(value.toDouble()) : std::nullopt;
  changed(&ShellSettingsEditModel::weatherLatitudeChanged, was_dirty);
}
void ShellSettingsEditModel::setweatherLongitude(const QVariant& value) {
  const bool was_dirty = isDirty();
  current_.weather.longitude = value.isValid() ? std::optional<double>(value.toDouble()) : std::nullopt;
  changed(&ShellSettingsEditModel::weatherLongitudeChanged, was_dirty);
}
void ShellSettingsEditModel::selectWeatherProvider(QString provider) {
  if (provider != "open-meteo" && provider != "openweathermap") {
    return;
  }
  const bool was_dirty = isDirty();
  bool initialize_source = current_.weather.provider.isEmpty();
  if (initialize_source && document_ != nullptr) {
    for (const auto& field : document_->fields()) {
      const auto row = field.toMap();
      if (row.value("property").toString() == "weatherLocationSource" && row.value("overridden").toBool()) {
        initialize_source = false;
      }
    }
  }
  current_.weather.provider = std::move(provider);
  if (initialize_source) {
    current_.weather.location_source = "manual";
  }
  if (document_ != nullptr) {
    QStringList overrides{"weatherProvider"};
    if (initialize_source) {
      overrides << "weatherLocationSource";
    }
    document_->stageOverrides(overrides);
  }
  changed(&ShellSettingsEditModel::weatherProviderChanged, was_dirty);
  if (initialize_source) {
    emit weatherLocationSourceChanged();
  }
}

bool ShellSettingsEditModel::selectLocation(const QString& city, const QString& country, double latitude,
                                            double longitude) {
  if (!std::isfinite(latitude) || !std::isfinite(longitude) || latitude < -90 || latitude > 90 || longitude < -180 ||
      longitude > 180) {
    return false;
  }
  const bool was_dirty = isDirty();
  current_.weather.city = city;
  current_.weather.country = country;
  current_.weather.latitude = latitude;
  current_.weather.longitude = longitude;
  changed(&ShellSettingsEditModel::weatherCityChanged, was_dirty);
  emit weatherCountryChanged();
  emit weatherLatitudeChanged();
  emit weatherLongitudeChanged();
  return true;
}

QString ShellSettingsEditModel::navigationStyle() const { return navigation_style_; }
void ShellSettingsEditModel::setnavigationStyle(QString value) {
  if (navigation_style_ == value) {
    return;
  }
  const bool was_dirty = isDirty();
  navigation_style_ = std::move(value);
  changed(&ShellSettingsEditModel::navigationStyleChanged, was_dirty);
}
