#include "ShellConfigFileService.h"

#include "ShellSettingsEditModel.h"

#include <holonight/config/input.h>
#include <holonight_shell_config/config_path.h>
#include <holonight_shell_config/config_schema.h>

namespace Config = HoloNight::Config;
namespace {
Config::DocumentSchema preferencesSchema() {
  auto schema = HoloNight::ShellConfig::documentSchema();
  const auto input = Config::inputDocumentSchema();
  schema.fields.insert(schema.fields.end(), input.fields.begin(), input.fields.end());
  return schema;
}
std::vector<DocumentEditSession::Field> shellFields() {
  using Field = DocumentEditSession::Field;
  std::vector<Field> result{
      Field{.property = "calendarWeekStart", .key = {"calendar", "week_start_day"}, .label = {}},
      Field{.property = "barOrder", .key = {"bar", "order"}, .label = {}},
      Field{.property = "statusOrder", .key = {"bar", "statuses", "order"}, .label = {}},
      Field{
          .property = "statusPackageUpdatesEnabled",
          .key = {"bar", "statuses", "package_updates", "enabled"},
          .label = {},
      },
      Field{.property = "statusNetworkEnabled", .key = {"bar", "statuses", "network", "enabled"}, .label = {}},
      Field{.property = "statusBluetoothEnabled", .key = {"bar", "statuses", "bluetooth", "enabled"}, .label = {}},
      Field{.property = "statusStorageEnabled", .key = {"bar", "statuses", "storage", "enabled"}, .label = {}},
      Field{.property = "statusHeadsetEnabled", .key = {"bar", "statuses", "headset", "enabled"}, .label = {}},
      Field{.property = "statusAudioEnabled", .key = {"bar", "statuses", "audio", "enabled"}, .label = {}},
      Field{.property = "statusBatteryEnabled", .key = {"bar", "statuses", "battery", "enabled"}, .label = {}},
      Field{
          .property = "statusNotificationsEnabled",
          .key = {"bar", "statuses", "notifications", "enabled"},
          .label = {},
      },
      Field{
          .property = "statusKeyboardLayoutEnabled",
          .key = {"bar", "statuses", "keyboard_layout", "enabled"},
          .label = {},
      },
      Field{.property = "barFillWidth", .key = {"bar", "fill_width"}, .label = {}},
      Field{.property = "logoEnabled", .key = {"bar", "logo", "enabled"}, .label = {}},
      Field{.property = "workspacesEnabled", .key = {"bar", "workspaces", "enabled"}, .label = {}},
      Field{.property = "activeWindowEnabled", .key = {"bar", "active_window", "enabled"}, .label = {}},
      Field{.property = "playerEnabled", .key = {"bar", "player", "enabled"}, .label = {}},
      Field{.property = "statusesEnabled", .key = {"bar", "statuses", "enabled"}, .label = {}},
      Field{.property = "systemTrayEnabled", .key = {"bar", "systemtray", "enabled"}, .label = {}},
      Field{.property = "clockEnabled", .key = {"bar", "clock", "enabled"}, .label = {}},
      Field{.property = "taskbarEnabled", .key = {"bar", "taskbar", "enabled"}, .label = {}},
      Field{.property = "taskbarGrouped", .key = {"bar", "taskbar", "grouped"}, .label = {}},
      Field{.property = "windowOverviewAccess", .key = {"bar", "taskbar", "overview_access"}, .label = {}},
      Field{.property = "desktopMenuEnabled", .key = {"bar", "taskbar", "desktop_menu"}, .label = {}},
      Field{.property = "workspaceCount", .key = {"bar", "workspaces", "count"}, .label = {}},
      Field{.property = "trayMaxItems", .key = {"bar", "systemtray", "max_items"}, .label = {}},
      Field{.property = "weatherProvider", .key = {"weather", "provider"}, .label = {}},
      Field{.property = "weatherLocationSource", .key = {"weather", "location_source"}, .label = {}},
      Field{
          .property = "weatherApiKey",
          .key = {"weather", "api_key"},
          .label = {},
          .enabled_property = {},
          .sensitive = true,
      },
      Field{.property = "weatherCountry", .key = {"weather", "country"}, .label = {}},
      Field{.property = "weatherLatitude", .key = {"weather", "latitude"}, .label = {}},
      Field{.property = "weatherLongitude", .key = {"weather", "longitude"}, .label = {}},
      Field{.property = "weatherLanguage", .key = {"weather", "lang"}, .label = {}},
      Field{
          .property = "weatherGeoApiKey",
          .key = {"weather", "geo_api_key"},
          .label = {},
          .enabled_property = {},
          .sensitive = true,
      },
      Field{.property = "weatherCity", .key = {"weather", "city"}, .label = {}},
      Field{.property = "weatherTempUnit", .key = {"weather", "temp_unit"}, .label = {}},
      Field{.property = "weatherWindUnit", .key = {"weather", "wind_unit"}, .label = {}},
      Field{.property = "weatherPressureUnit", .key = {"weather", "pressure_unit"}, .label = {}},
      Field{.property = "weatherShowInBar", .key = {"weather", "show_in_bar"}, .label = {}},
      Field{.property = "weatherCompactMode", .key = {"weather", "compact_mode"}, .label = {}},
      Field{.property = "weatherShowFeelsLike", .key = {"weather", "show_feels_like"}, .label = {}},
      Field{.property = "weatherShowLocation", .key = {"weather", "show_location"}, .label = {}},
      Field{.property = "weatherRefreshInterval", .key = {"weather", "refresh_interval"}, .label = {}},
  };
  for (auto& field : result) {
    for (const auto& metadata : HoloNight::ShellConfig::settingMetadata()) {
      if (metadata.key != field.key) {
        continue;
      }
      field.label = QString::fromStdString(metadata.description);
      if (metadata.minimum) {
        field.constraints["minimum"] = *metadata.minimum;
      }
      if (metadata.maximum) {
        field.constraints["maximum"] = *metadata.maximum;
      }
      QStringList choices;
      for (const auto& choice : metadata.choices) {
        choices << QString::fromStdString(choice);
      }
      field.constraints["choices"] = choices;
    }
  }
  result.push_back(Field{
      .property = "navigationStyle",
      .key = {"input", "navigation"},
      .label = "Navigation style",
      .enabled_property = {},
      .sensitive = false,
      .constraints = {{"choices", QStringList{"standard", "vim-navigation"}}},
  });
  return result;
}
}  // namespace
ShellConfigFileService::ShellConfigFileService(ShellSettingsEditModel* model, QString path)
    : model_(model), path_(path.isEmpty() ? HoloNight::ShellConfig::resolveProductConfigPath() : std::move(path)) {
  auto fields = shellFields();
  document_ = std::make_unique<DocumentEditSession>(
      model_, path_, fields, preferencesSchema(),
      [fields](const Config::DocumentSnapshot& snapshot) -> Config::Result<QVariantMap> {
        const auto decoded = HoloNight::ShellConfig::decodeDocument(snapshot);
        if (!decoded) {
          return Config::Result<QVariantMap>::failure(decoded.diagnostics);
        }
        const auto input = Config::decodeInputDocument(snapshot);
        if (!input) {
          return Config::Result<QVariantMap>::failure(input.diagnostics);
        }
        ShellSettingsEditModel temporary;
        temporary.setnavigationStyle(*input.value == Config::InputProfile::VimNavigation ? "vim-navigation"
                                                                                         : "standard");
        temporary.load(*decoded.value);
        if (!snapshot.value({"weather", "provider"}) && temporary.weatherApiKey().isEmpty()) {
          temporary.setweatherProvider({});
        }
        return Config::Result<QVariantMap>::success(DocumentEditSession::properties(temporary, fields),
                                                    decoded.diagnostics);
      },
      false);
  QObject::connect(document_.get(), &DocumentEditSession::reloaded, &calendar_,
                   [this](bool discard) { calendar_.read(document_->snapshot(), discard); });
  model_->attachDocument(document_.get());
}
bool ShellConfigFileService::load() {
  const bool loaded = document_->reload(true);
  error_ = document_->diagnostics();
  return loaded;
}
ShellConfigFileService::SaveResult ShellConfigFileService::save() {
  if (!document_->reload()) {
    error_ = document_->diagnostics();
    return SaveResult::Error;
  }
  const bool calendarChanged = calendar_.dirty();
  if (!calendar_.conflicts().isEmpty()) {
    error_ = QObject::tr("Calendar accounts changed on disk.");
    return SaveResult::Conflict;
  }
  const auto result = calendarChanged
                          ? calendar_.save(path_, document_->edits(), preferencesSchema())
                          : Config::saveDocument(path_.toStdString(), document_->edits(), preferencesSchema());
  if (result.status != Config::SaveStatus::Success) {
    document_->report(result);
    error_ = document_->diagnostics();
    if (calendarChanged && result.status == Config::SaveStatus::StorageFailure && result.diagnostics.empty()) {
      error_ = QObject::tr("Could not save calendars. Check the keyring and file permissions.");
    }
    return result.status == Config::SaveStatus::Conflict ? SaveResult::Conflict : SaveResult::Error;
  }
  document_->accept(*result.snapshot);
  error_.clear();
  return SaveResult::Success;
}
