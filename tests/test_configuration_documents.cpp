// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
#include "AppearanceEditModel.h"
#include "AppearanceFileService.h"
#include "SettingsSessionContext.h"
#include "ShellConfigFileService.h"
#include "ShellSettingsEditModel.h"

#include <QFile>
#include <QJsonDocument>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <filesystem>
#include <gtest/gtest.h>
#include <holonight/config/appearance_document.h>
#include <holonight/config/codec.h>

namespace {
void write(const QString& path, const QByteArray& bytes) {
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  ASSERT_EQ(file.write(bytes), bytes.size());
}
QByteArray read(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  return file.readAll();
}
}  // namespace

TEST(ConfigurationDocuments, AppearanceFirstSaveUpgradesV1AndPreservesOtherExplicitValues) {
  QTemporaryDir directory;
  const auto path = directory.filePath("appearance.toml");
  auto original = HoloNight::Config::defaults();
  original.typography.ui_size = 18;
  const auto serialized = HoloNight::Config::serialize(original);
  ASSERT_TRUE(serialized);
  const auto bytes = QByteArray::fromStdString(*serialized.value) + "# retained tail\n";
  write(path, bytes);
  AppearanceEditModel model;
  AppearanceFileService files(&model, path);
  ASSERT_TRUE(files.load());
  model.setThemeAccent("cyan");
  ASSERT_EQ(files.save(), AppearanceFileService::SaveResult::Success) << files.error().toStdString();
  const auto result = HoloNight::Config::readAppearanceDocument(path.toStdString());
  ASSERT_TRUE(result);
  EXPECT_EQ(result.value->document_version, 2);
  EXPECT_EQ(result.value->appearance.typography.ui_size, 18);
  EXPECT_TRUE(read(path).endsWith("# retained tail\n"));
  EXPECT_FALSE(model.isDirty());
}
TEST(ConfigurationDocuments, ShellResetRemovesAnExplicitDefaultAndPreservesUnknownBytes) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  write(path, "# header\n[bar.workspaces]\ncount = 5 # keep comment\n[unknown]\nquoted = 'untouched'\n");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  model.document()->reset("workspaceCount");
  EXPECT_EQ(model.workspaceCount(), 5);
  EXPECT_TRUE(model.isDirty());
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
  EXPECT_FALSE(read(path).contains("count ="));
  EXPECT_TRUE(read(path).contains("# keep comment"));
  EXPECT_TRUE(read(path).contains("[unknown]\nquoted = 'untouched'\n"));
}
TEST(ConfigurationDocuments, ExternalChangesUpdateUntouchedControlsAndKeepConflictingPendingValues) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  write(path, "[bar.workspaces]\ncount = 5\n[bar.systemtray]\nmax_items = 3\n");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  model.setworkspaceCount(7);
  write(path, "# external\n[bar.workspaces]\ncount = 8\n[bar.systemtray]\nmax_items = 4\n");
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.trayMaxItems() == 4; }));
  EXPECT_EQ(model.workspaceCount(), 7);
  ASSERT_EQ(model.document()->conflicts().size(), 1);
  EXPECT_EQ(files.save(), ShellConfigFileService::SaveResult::Conflict);
  model.document()->resolve("workspaceCount", true);
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
  EXPECT_TRUE(read(path).startsWith("# external\n"));
  EXPECT_TRUE(read(path).contains("max_items = 4"));
}
TEST(ConfigurationDocuments, ConflictResolutionChangesOnlyTheSelectedPendingValue) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  model.setworkspaceCount(7);
  model.settrayMaxItems(4);
  write(path, "[bar.workspaces]\ncount = 8\n[bar.systemtray]\nmax_items = 5\n");
  EXPECT_EQ(files.save(), ShellConfigFileService::SaveResult::Conflict);
  ASSERT_EQ(model.document()->conflicts().size(), 2);
  model.document()->resolve("workspaceCount", false);
  EXPECT_EQ(model.workspaceCount(), 8);
  EXPECT_EQ(model.trayMaxItems(), 4);
  ASSERT_EQ(model.document()->conflicts().size(), 1);
  model.document()->resolve("trayMaxItems", true);
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
}
TEST(ConfigurationDocuments, UnsupportedInlinePatchLeavesBytesAndPendingEditUnchanged) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  const QByteArray original = "bar = {workspaces = {count = 5}} # keep\n";
  write(path, original);
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  model.setworkspaceCount(7);
  EXPECT_EQ(files.save(), ShellConfigFileService::SaveResult::Error);
  EXPECT_EQ(read(path), original);
  EXPECT_EQ(model.workspaceCount(), 7);
  EXPECT_TRUE(model.isDirty());
}
TEST(ConfigurationDocuments, InvalidExternalDocumentRetainsLastValidModelAndRecoversAfterRecreation) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  write(path, "[bar.workspaces]\ncount = 7\n");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  QSignalSpy changes(&model, &ShellSettingsEditModel::workspaceCountChanged);
  write(path, "[bar.workspaces]\ncount = 999\n");
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.document()->blocked(); }));
  EXPECT_EQ(model.workspaceCount(), 7);
  EXPECT_EQ(changes.size(), 0);
  ASSERT_TRUE(QFile::remove(path));
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.workspaceCount() == 5; }));
  write(path, "[bar.workspaces]\ncount = 8\n");
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.workspaceCount() == 8; }));
  EXPECT_FALSE(model.document()->blocked());
}
TEST(ConfigurationDocuments, EqualEffectiveExternalChangesDoNotEmitControlChanges) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  QSignalSpy changes(&model, &ShellSettingsEditModel::workspaceCountChanged);
  write(path, "# explicit default\n[bar.workspaces]\ncount = 5\n");
  ASSERT_TRUE(QTest::qWaitFor([&] {
    for (const auto& field : model.document()->fields()) {
      const auto row = field.toMap();
      if (row["property"] == "workspaceCount") {
        return row["overridden"].toBool();
      }
    }
    return false;
  }));
  EXPECT_EQ(changes.size(), 0);
  EXPECT_FALSE(model.isDirty());
}
TEST(ConfigurationDocuments, AppearanceRollbackPreservesExternalEditsAndCommitRejectsChangedRevision) {
  QTemporaryDir directory;
  const auto path = directory.filePath("appearance.toml");
  AppearanceEditModel model;
  AppearanceFileService files(&model, path);
  ASSERT_TRUE(files.load());
  model.setThemeAccent("cyan");
  ASSERT_EQ(files.stage(), AppearanceFileService::SaveResult::Success);
  const QByteArray external = "version = 2\n# intervening editor\n[theme]\naccent = 'violet'\n";
  write(path, external);
  EXPECT_FALSE(files.rollback());
  EXPECT_EQ(read(path), external);
  EXPECT_TRUE(model.isDirty());
  model.document()->resolve("themeAccent", true);
  ASSERT_EQ(files.stage(), AppearanceFileService::SaveResult::Success);
  write(path, external);
  EXPECT_FALSE(files.commit());
  EXPECT_EQ(read(path), external);
  EXPECT_TRUE(model.isDirty());
}
TEST(ConfigurationDocuments, AppearanceRollbackKeepsUnrelatedChangesMergedDuringStaging) {
  QTemporaryDir directory;
  const auto path = directory.filePath("appearance.toml");
  write(path, "version = 2\n");
  AppearanceEditModel model;
  AppearanceFileService files(&model, path);
  ASSERT_TRUE(files.load());
  model.setThemeAccent("cyan");
  const QByteArray external = "version = 2\n# another writer\n[typography]\nui_size = 18\n";
  write(path, external);
  ASSERT_EQ(files.stage(), AppearanceFileService::SaveResult::Success);
  ASSERT_TRUE(files.rollback());
  EXPECT_EQ(read(path), external);
  EXPECT_EQ(model.uiFontSize(), 18);
  EXPECT_EQ(model.themeAccent(), "cyan");
}
TEST(ConfigurationDocuments, RetargetedSymlinkCannotAuthorizeAppearanceRollback) {
  QTemporaryDir directory;
  const auto first = directory.filePath("first.toml");
  const auto second = directory.filePath("second.toml");
  const auto alias = directory.filePath("appearance.toml");
  write(first, "version = 2\n");
  std::filesystem::create_symlink(first.toStdString(), alias.toStdString());
  AppearanceEditModel model;
  AppearanceFileService files(&model, alias);
  ASSERT_TRUE(files.load());
  model.setThemeAccent("cyan");
  ASSERT_EQ(files.stage(), AppearanceFileService::SaveResult::Success);
  const auto staged = read(first);
  write(second, staged);
  ASSERT_TRUE(QFile::remove(alias));
  std::filesystem::create_symlink(second.toStdString(), alias.toStdString());
  EXPECT_FALSE(files.rollback());
  EXPECT_EQ(read(first), staged);
  EXPECT_EQ(read(second), staged);
}
TEST(ConfigurationDocuments, ChangesMadeDuringApplicationRemainPendingWithoutSelfConflict) {
  QTemporaryDir directory;
  const auto path = directory.filePath("appearance.toml");
  AppearanceEditModel model;
  AppearanceFileService files(&model, path);
  ASSERT_TRUE(files.load());
  model.setThemeAccent("cyan");
  ASSERT_EQ(files.stage(), AppearanceFileService::SaveResult::Success);
  model.setThemeAccent("violet");
  ASSERT_TRUE(files.commit());
  EXPECT_TRUE(model.isDirty());
  EXPECT_EQ(model.themeAccent(), "violet");
  EXPECT_TRUE(model.document()->conflicts().isEmpty());
  EXPECT_EQ(files.save(), AppearanceFileService::SaveResult::Success);
}
TEST(ConfigurationDocuments, UnsupportedAppearanceVersionCannotBeOverwritten) {
  QTemporaryDir directory;
  const auto path = directory.filePath("appearance.toml");
  const QByteArray original = "version = 99\n";
  write(path, original);
  AppearanceEditModel model;
  AppearanceFileService files(&model, path);
  EXPECT_FALSE(files.load());
  EXPECT_FALSE(model.isDirty());
  model.setThemeAccent("cyan");
  EXPECT_EQ(files.save(), AppearanceFileService::SaveResult::Error);
  EXPECT_EQ(read(path), original);
}

TEST(ConfigurationDocuments, WeatherSelectionStagesCoordinatesTogetherAndPreservesOtherContent) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  write(path, "# retained\n[weather]\nprovider='open-meteo'\nlocation_source='manual'\n[unknown]\nvalue='untouched'\n");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  EXPECT_FALSE(model.weatherLatitude().isValid());
  EXPECT_FALSE(model.weatherLongitude().isValid());
  ASSERT_TRUE(model.selectLocation("Null Island", "", 0, 0));
  EXPECT_EQ(model.weatherCity(), "Null Island");
  EXPECT_EQ(model.weatherLatitude().toDouble(), 0);
  EXPECT_EQ(model.weatherLongitude().toDouble(), 0);
  EXPECT_TRUE(model.isDirty());
  EXPECT_FALSE(model.selectLocation("Invalid", "", 91, 0));
  EXPECT_EQ(model.weatherCity(), "Null Island");
  model.setweatherCountry("Ocean");
  model.setweatherGeoApiKey("geo");
  model.setweatherLanguage("de");
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success) << files.error().toStdString();
  EXPECT_TRUE(read(path).startsWith("# retained\n"));
  EXPECT_TRUE(read(path).contains("[unknown]\nvalue='untouched'\n"));
  ShellSettingsEditModel reloaded;
  ShellConfigFileService reload(&reloaded, path);
  ASSERT_TRUE(reload.load());
  EXPECT_EQ(reloaded.weatherCity(), "Null Island");
  EXPECT_EQ(reloaded.weatherCountry(), "Ocean");
  EXPECT_EQ(reloaded.weatherGeoApiKey(), "geo");
  EXPECT_EQ(reloaded.weatherLanguage(), "de");
  EXPECT_TRUE(reloaded.weatherLatitude().isValid());
  EXPECT_EQ(reloaded.weatherLatitude().toDouble(), 0);
  reloaded.document()->reset("weatherLatitude");
  reloaded.document()->reset("weatherLongitude");
  ASSERT_EQ(reload.save(), ShellConfigFileService::SaveResult::Success);
  EXPECT_FALSE(reloaded.weatherLatitude().isValid());
  EXPECT_FALSE(reloaded.weatherLongitude().isValid());
  EXPECT_FALSE(read(path).contains("latitude ="));
}

TEST(ConfigurationDocuments, WeatherExternalReloadPreservesPendingEditsAndReportsConflicts) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  write(path, "[weather]\nprovider='open-meteo'\ncity='First'\nlatitude=0.0\nlongitude=0.0\n");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  model.setweatherCity("Pending");
  write(path,
        "[weather]\nprovider='open-meteo'\ncity='External'\nlatitude=10.0\nlongitude=20.0\nshow_location=false\n");
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.weatherLatitude().toDouble() == 10; }));
  EXPECT_EQ(model.weatherCity(), "Pending");
  EXPECT_FALSE(model.weatherShowLocation());
  ASSERT_EQ(model.document()->conflicts().size(), 1);
  EXPECT_EQ(files.save(), ShellConfigFileService::SaveResult::Conflict);
  model.document()->resolve("weatherCity", false);
  EXPECT_EQ(model.weatherCity(), "External");
  EXPECT_FALSE(model.isDirty());
}

TEST(ConfigurationDocuments, WeatherLegacyDefaultsRespectIndividualUnitOverrides) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  write(path, "[weather]\nunits='imperial'\nlatitude=0.0\nlongitude=0.0\ntemp_unit='kelvin'\n");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  EXPECT_TRUE(model.weatherProvider().isEmpty());
  EXPECT_EQ(model.weatherLocationSource(), "manual");
  EXPECT_EQ(model.weatherTempUnit(), "kelvin");
  EXPECT_EQ(model.weatherWindUnit(), "mph");
  EXPECT_EQ(model.weatherPressureUnit(), "hpa");
  EXPECT_FALSE(model.isDirty());
  write(path,
        "[weather]\nunits='standard'\nprovider='open-meteo'\nlocation_source='auto'\nlatitude=0.0\nlongitude=0.0\n");
  ASSERT_TRUE(files.load());
  EXPECT_EQ(model.weatherProvider(), "open-meteo");
  EXPECT_EQ(model.weatherLocationSource(), "auto");
  EXPECT_EQ(model.weatherTempUnit(), "kelvin");
  EXPECT_EQ(model.weatherWindUnit(), "ms");
}

TEST(ConfigurationDocuments, CommonSavePreservesHiddenCompositorValuesAndUnrelatedContent) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  const QByteArray retained =
      "# retained\n[bar.taskbar]\nenabled = true # custom\ngrouped = false\n"
      "overview_access = false\ndesktop_menu = true\n[unknown]\nvalue = 'untouched'\n";
  write(path, retained + "[bar.systemtray]\nmax_items = 3\n");
  QProcessEnvironment environment;
  environment.insert("XDG_CURRENT_DESKTOP", "Hyprland");
  SettingsSessionContext context(environment);
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  EXPECT_FALSE(context.isApplicable("taskbarEnabled"));
  EXPECT_FALSE(model.isDirty());
  EXPECT_TRUE(model.taskbarEnabled());
  EXPECT_FALSE(model.taskbarGrouped());
  EXPECT_FALSE(model.windowOverviewAccess());
  EXPECT_TRUE(model.desktopMenuEnabled());
  model.settrayMaxItems(4);
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
  EXPECT_TRUE(read(path).startsWith(retained));
  EXPECT_TRUE(read(path).contains("max_items = 4"));
  ShellSettingsEditModel reloaded;
  ShellConfigFileService reload(&reloaded, path);
  ASSERT_TRUE(reload.load());
  EXPECT_TRUE(reloaded.taskbarEnabled());
  EXPECT_FALSE(reloaded.taskbarGrouped());
  EXPECT_FALSE(reloaded.windowOverviewAccess());
  EXPECT_TRUE(reloaded.desktopMenuEnabled());
}

TEST(ConfigurationDocuments, SharedNavigationSaveDiscardResetAndPreservation) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  write(path, "# shared preferences\n[bar.workspaces]\ncount = 7 # retained\n[unknown]\nfoo = 'bar'\n");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  EXPECT_EQ(model.navigationStyle(), "standard");
  model.setnavigationStyle("vim-navigation");
  EXPECT_TRUE(model.isDirty());
  ASSERT_TRUE(files.load());
  EXPECT_EQ(model.navigationStyle(), "standard");
  model.setnavigationStyle("vim-navigation");
  model.setworkspaceCount(8);
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success) << files.error().toStdString();
  EXPECT_TRUE(read(path).contains("# retained"));
  EXPECT_TRUE(read(path).contains("foo = 'bar'"));
  EXPECT_TRUE(read(path).contains("vim-navigation"));
  model.setworkspaceCount(9);
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
  EXPECT_EQ(model.navigationStyle(), "vim-navigation");
  model.document()->reset("navigationStyle");
  EXPECT_EQ(model.navigationStyle(), "standard");
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
  EXPECT_FALSE(read(path).contains("navigation ="));
  EXPECT_EQ(model.workspaceCount(), 9);
}
TEST(ConfigurationDocuments, SharedNavigationConflictsAndInvalidUpdates) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  write(path, "[input]\nnavigation = 'standard'\n");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  model.setnavigationStyle("vim-navigation");
  write(path, "# external reset\n");
  EXPECT_EQ(files.save(), ShellConfigFileService::SaveResult::Conflict);
  model.document()->resolve("navigationStyle", true);
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
  write(path, "[input]\nnavigation = 'broken'\n");
  EXPECT_FALSE(files.load());
  EXPECT_EQ(model.navigationStyle(), "vim-navigation");
  EXPECT_FALSE(model.document()->diagnostics().isEmpty());
}

TEST(ConfigurationDocuments, WeatherProviderProjectionDistinguishesUnconfiguredAndLegacy) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  EXPECT_TRUE(model.weatherProvider().isEmpty());
  for (const auto& bytes : {QByteArray{}, QByteArray{"[weather]\n"}, QByteArray{"[weather]\napi_key=''\n"}}) {
    write(path, bytes);
    ASSERT_TRUE(files.load());
    EXPECT_TRUE(model.weatherProvider().isEmpty());
    EXPECT_FALSE(model.isDirty());
  }
  for (const auto& provider : {QString{"open-meteo"}, QString{"openweathermap"}}) {
    write(path, "[weather]\nprovider='" + provider.toUtf8() + "'\n");
    ASSERT_TRUE(files.load());
    EXPECT_EQ(model.weatherProvider(), provider);
    EXPECT_FALSE(model.isDirty());
  }
  write(path, "[weather]\napi_key='legacy'\n");
  ASSERT_TRUE(files.load());
  EXPECT_EQ(model.weatherProvider(), "openweathermap");
  EXPECT_FALSE(model.isDirty());
  model.selectWeatherProvider("open-meteo");
  EXPECT_EQ(model.weatherApiKey(), "legacy");
  model.selectWeatherProvider("openweathermap");
  EXPECT_EQ(model.weatherApiKey(), "legacy");
  EXPECT_TRUE(model.isDirty());
}

TEST(ConfigurationDocuments, WeatherFirstProviderSelectionSavesDiscardsResetsAndReloads) {
  for (const auto& provider : {QString{"open-meteo"}, QString{"openweathermap"}}) {
    QTemporaryDir directory;
    const auto path = directory.filePath("config.toml");
    ShellSettingsEditModel model;
    ShellConfigFileService files(&model, path);
    ASSERT_TRUE(files.load());
    bool observed = false;
    QObject::connect(&model, &ShellSettingsEditModel::weatherProviderChanged, &model, [&] {
      if (model.weatherProvider() == provider) {
        observed = true;
        EXPECT_EQ(model.weatherLocationSource(), "manual");
      }
    });
    model.selectWeatherProvider(provider);
    EXPECT_TRUE(observed);
    EXPECT_TRUE(model.isDirty());
    EXPECT_EQ(model.weatherTempUnit(), "celsius");
    EXPECT_EQ(model.weatherWindUnit(), "kmh");
    EXPECT_EQ(model.weatherPressureUnit(), "hpa");
    EXPECT_EQ(model.weatherRefreshInterval(), 1800);
    EXPECT_TRUE(model.weatherShowInBar());
    EXPECT_FALSE(model.weatherCompactMode());
    EXPECT_TRUE(model.weatherShowFeelsLike());
    EXPECT_TRUE(model.weatherShowLocation());
    ASSERT_TRUE(files.load());
    EXPECT_TRUE(model.weatherProvider().isEmpty());
    EXPECT_FALSE(model.isDirty());
    model.selectWeatherProvider(provider);
    ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
    EXPECT_TRUE(read(path).contains("provider"));
    ASSERT_TRUE(files.load());
    EXPECT_EQ(model.weatherProvider(), provider);
    EXPECT_EQ(model.weatherLocationSource(), "manual");
    model.document()->reset("weatherProvider");
    EXPECT_TRUE(model.weatherProvider().isEmpty());
    ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
    write(path, "[weather]\nprovider='open-meteo'\n");
    ASSERT_TRUE(QTest::qWaitFor([&] { return model.weatherProvider() == "open-meteo"; }));
    EXPECT_FALSE(model.isDirty());
  }
}

TEST(ConfigurationDocuments, WeatherProviderSwitchPreservesExplicitPreferencesAndLocation) {
  QTemporaryDir directory;
  const auto path = directory.filePath("config.toml");
  write(path,
        "[weather]\nlocation_source='auto'\ntemp_unit='fahrenheit'\nwind_unit='mph'\n"
        "city='Saved'\nlatitude=10.0\nlongitude=20.0\ngeo_api_key='geo'\nshow_in_bar=false\n");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  for (const auto& provider : {QString{"openweathermap"}, QString{"open-meteo"}}) {
    model.selectWeatherProvider(provider);
    EXPECT_EQ(model.weatherLocationSource(), "auto");
    EXPECT_EQ(model.weatherTempUnit(), "fahrenheit");
    EXPECT_EQ(model.weatherWindUnit(), "mph");
    EXPECT_EQ(model.weatherCity(), "Saved");
    EXPECT_EQ(model.weatherLatitude().toDouble(), 10);
    EXPECT_EQ(model.weatherGeoApiKey(), "geo");
    EXPECT_FALSE(model.weatherShowInBar());
    ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
    ASSERT_TRUE(files.load());
    EXPECT_EQ(model.weatherProvider(), provider);
  }
}

TEST(ConfigurationDocuments, StatusPreferencesSaveDiscardAndResetIndependently) {
  QTemporaryDir dir;
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, dir.filePath("config.toml"));
  ASSERT_TRUE(files.load());
  const auto defaults = model.statusOrder();
  ASSERT_EQ(defaults.size(), 9);
  model.setstatusOrder({"audio"});
  EXPECT_EQ(model.statusOrder(), defaults);
  auto order = defaults;
  order.move(5, 0);
  model.setstatusesEnabled(false);
  model.setstatusOrder(order);
  model.setstatusBluetoothEnabled(false);
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success) << files.error().toStdString();
  model.resetStatuses();
  EXPECT_FALSE(model.statusesEnabled());
  EXPECT_TRUE(model.statusBluetoothEnabled());
  EXPECT_EQ(model.statusOrder(), defaults);
  ASSERT_TRUE(model.document()->reload(true));
  EXPECT_EQ(model.statusOrder(), order);
  EXPECT_FALSE(model.statusBluetoothEnabled());
  model.resetBarLayout();
  EXPECT_TRUE(model.statusesEnabled());
  EXPECT_FALSE(model.statusBluetoothEnabled());
  EXPECT_EQ(model.statusOrder(), order);
  model.resetStatuses();
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
  ASSERT_TRUE(files.load());
  EXPECT_EQ(model.statusOrder(), defaults);
  EXPECT_TRUE(model.statusBluetoothEnabled());
}

TEST(ConfigurationDocuments, FirstBarSaveAndResetKeepGeneralPreferences) {
  QTemporaryDir dir;
  const auto path = dir.filePath("config.toml");
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  auto order = model.barOrder();
  order.move(9, 0);
  model.setbarOrder(order);
  model.setworkspaceCount(7);
  model.setworkspacesEnabled(false);
  model.setweatherShowInBar(false);
  model.setbarFillWidth("taskbar");
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success) << files.error().toStdString();
  ASSERT_TRUE(files.load());
  EXPECT_EQ(model.barOrder(), order);
  EXPECT_FALSE(model.workspacesEnabled());
  EXPECT_FALSE(model.weatherShowInBar());
  model.resetBarLayout();
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success) << files.error().toStdString();
  ASSERT_TRUE(files.load());
  EXPECT_TRUE(model.workspacesEnabled());
  EXPECT_TRUE(model.weatherShowInBar());
  EXPECT_EQ(model.workspaceCount(), 7);
  EXPECT_EQ(model.barOrder().first(), "logo");
  EXPECT_EQ(model.barFillWidth(), "active_window");
}

TEST(ConfigurationDocuments, BarLayoutPreservesHiddenSlotsAndSupportsResetAndConflict) {
  QTemporaryDir dir;
  const auto path = dir.filePath("config.toml");
  const QByteArray original =
      "# keep\n[bar]\norder=['clock','taskbar']\n[bar.taskbar]\ngrouped=false\n[weather]\nshow_in_bar=false\n";
  write(path, original);
  ShellSettingsEditModel model;
  ShellConfigFileService files(&model, path);
  ASSERT_TRUE(files.load());
  auto order = model.barOrder();
  EXPECT_EQ(order.first(), "clock");
  order.swapItemsAt(0, 2);
  model.setbarOrder(order);
  model.setbarFillWidth("spacer");
  model.setlogoEnabled(false);
  model.selectWeatherProvider("open-meteo");
  EXPECT_FALSE(model.weatherShowInBar());
  EXPECT_EQ(read(path), original);
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success) << files.error().toStdString();
  ASSERT_TRUE(files.load());
  EXPECT_EQ(model.barOrder(), order);
  EXPECT_EQ(model.barFillWidth(), "spacer");
  EXPECT_FALSE(model.logoEnabled());
  model.resetBarLayout();
  EXPECT_TRUE(model.logoEnabled());
  EXPECT_TRUE(model.weatherShowInBar());
  EXPECT_FALSE(model.taskbarGrouped());
  EXPECT_EQ(model.barFillWidth(), "active_window");
  ASSERT_TRUE(files.load());
  EXPECT_FALSE(model.logoEnabled());
  model.resetBarLayout();
  write(path, "[bar]\norder=['player']\n");
  EXPECT_EQ(files.save(), ShellConfigFileService::SaveResult::Conflict);
  EXPECT_EQ(read(path), "[bar]\norder=['player']\n");
}

TEST(ConfigurationDocuments, CalendarPreservesStableIdsFiltersAndSensitiveValues) {
  QTemporaryDir dir;
  auto path = dir.filePath("preferences.toml");
  const auto bytes = QByteArray(
      "# "
      "source\n[calendar.caldav.work]\nurl='https://example.org/"
      "private'\nusername='user'\npassword_keyring_key='manual-ref'\ninclude=['Personal'] # keep\nexclude=['Team']\n");
  write(path, bytes);
  ShellSettingsEditModel shell;
  ShellConfigFileService files(&shell, path);
  ASSERT_TRUE(files.load());
  auto* calendar = files.calendar();
  auto fields = calendar->editor("caldav:work");
  EXPECT_FALSE(fields.contains("password_keyring_key"));
  EXPECT_FALSE(calendar->accounts().first().toMap().contains("url"));
  fields["label"] = "New label";
  ASSERT_TRUE(calendar->apply("caldav:work", fields).isEmpty());
  shell.setcalendarWeekStart("Sun");
  EXPECT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
  EXPECT_TRUE(read(path).contains("[calendar.caldav.work]"));
  EXPECT_TRUE(read(path).contains("include=['Personal'] # keep\nexclude=['Team']"));
  EXPECT_TRUE(read(path).contains("manual-ref"));
  fields["url"] = "https://other.example";
  EXPECT_FALSE(calendar->apply("caldav:work", fields).isEmpty());
  calendar->remove("caldav:work");
  write(path, read(path) + "\n[calendar.ics.extra]\nurl='https://other.example'\n");
  ASSERT_EQ(files.save(), ShellConfigFileService::SaveResult::Success);
  EXPECT_FALSE(read(path).contains("calendar.caldav"));
  EXPECT_TRUE(read(path).contains("calendar.ics.extra"));
  calendar->remove("ics:extra");
  ASSERT_TRUE(files.load());
  EXPECT_FALSE(calendar->dirty());
  EXPECT_EQ(calendar->accounts().size(), 1);
  EXPECT_EQ(shell.calendarWeekStart(), "Sun");
}

TEST(ConfigurationDocuments, CalendarNormalizesSubscriptionsAndRedactsConflicts) {
  QTemporaryDir dir;
  auto path = dir.filePath("preferences.toml");
  namespace C = HoloNight::Config;
  QStringList stored, cleared;
  bool available = false;
  CalendarEditModel model({[&](const QString& ref, const QString& value) {
                             EXPECT_TRUE(ref.startsWith("holonight-settings/ics/"));
                             EXPECT_TRUE(value.startsWith("https://example.org/"));
                             if (available) stored << ref;
                             return available;
                           },
                           [&](const QString& ref) {
                             cleared << ref;
                             return true;
                           }});
  EXPECT_FALSE(model.apply("", {{"url", "file:///tmp/test"}, {"label", "Test"}}).isEmpty());
  ASSERT_TRUE(model.apply("", {{"url", "webcal://example.org/a?token=secret"}, {"label", "Test"}}).isEmpty());
  auto save = [&] { return model.save(path, {}, {}); };
  EXPECT_EQ(save().status, C::SaveStatus::StorageFailure);
  available = true;
  auto first = save();
  ASSERT_EQ(first.status, C::SaveStatus::Success);
  EXPECT_FALSE(read(path).contains("token"));
  EXPECT_TRUE(read(path).contains("hostname"));
  const auto key = model.accounts().first().toMap()["key"].toString();
  auto fields = model.editor(key);
  EXPECT_FALSE(fields.contains("url"));
  EXPECT_FALSE(fields.contains("url_keyring_key"));
  fields["url"] = "";
  ASSERT_TRUE(model.apply(key, fields).isEmpty());
  EXPECT_FALSE(model.dirty());
  fields["url"] = "https://example.org/new";
  ASSERT_TRUE(model.apply(key, fields).isEmpty());
  model.read(*first.snapshot, true);
  EXPECT_FALSE(model.dirty());
  EXPECT_EQ(stored.size(), 1);
  ASSERT_TRUE(model.apply(key, fields).isEmpty());
  ASSERT_EQ(save().status, C::SaveStatus::Success);
  EXPECT_EQ(cleared, QStringList{stored.first()});
  model.remove(key);
  write(path, read(path).replace("example.org", "external.org"));
  auto conflict = save();
  EXPECT_EQ(conflict.status, C::SaveStatus::Conflict);
  auto external = C::readDocument(path.toStdString());
  ASSERT_TRUE(external);
  model.read(*external.value, false);
  ASSERT_EQ(model.conflicts().size(), 1);
  EXPECT_FALSE(QJsonDocument::fromVariant(model.conflicts()).toJson().contains("token"));
  model.resolve(key, true);
  ASSERT_EQ(save().status, C::SaveStatus::Success);
  EXPECT_EQ(stored, cleared);
}

TEST(ConfigurationDocuments, CalendarStagesCredentialsOnlyForSaveAndCleansUpOnFailure) {
  namespace C = HoloNight::Config;
  QTemporaryDir dir;
  auto path = dir.filePath("preferences.toml");
  bool available = false;
  QStringList stored, cleared;
  CalendarEditModel model({[&](const QString& ref, const QString&) {
                             if (available) stored << ref;
                             return available;
                           },
                           [&](const QString& ref) {
                             cleared << ref;
                             return true;
                           }});
  QVariantMap fields{{"dav", true},        {"label", "Work"},       {"url", "https://example.org"},
                     {"username", "user"}, {"password", "fixture"}, {"names", QStringList{"Personal", "Team"}}};
  EXPECT_FALSE(model.apply("", fields).isEmpty());
  fields["include"] = QStringList{"Team"};
  ASSERT_TRUE(model.apply("", fields).isEmpty());
  EXPECT_TRUE(stored.empty());
  EXPECT_EQ(model.save(path, {}, {}).status, C::SaveStatus::StorageFailure);
  EXPECT_FALSE(QFile::exists(path));
  available = true;
  write(path, "invalid [");
  EXPECT_NE(model.save(path, {}, {}).status, C::SaveStatus::Success);
  EXPECT_EQ(stored, cleared);
  write(path, "");
  ASSERT_EQ(model.save(path, {}, {}).status, C::SaveStatus::Success);
  EXPECT_NE(stored.first(), stored.last());
  EXPECT_FALSE(read(path).contains("fixture"));
  EXPECT_TRUE(read(path).contains(stored.last().toUtf8()));
  model.remove(model.accounts().first().toMap()["key"].toString());
  EXPECT_NE(stored, cleared);
  ASSERT_EQ(model.save(path, {}, {}).status, C::SaveStatus::Success);
  EXPECT_EQ(stored, cleared);
}

TEST(ConfigurationDocuments, CalendarColorDiscardResetAndLegacyReplacement) {
  namespace C = HoloNight::Config;
  QTemporaryDir dir;
  auto path = dir.filePath("config.toml");
  write(path, "[calendar.ics.feed]\nurl='https://example.org/legacy'\n");
  int stores = 0;
  CalendarEditModel model({[&](const QString&, const QString&) {
                             ++stores;
                             return true;
                           },
                           [](const QString&) { return true; }});
  auto original = C::readDocument(path.toStdString());
  ASSERT_TRUE(original);
  model.read(*original.value, true);
  const QString key = "ics:feed";
  EXPECT_FALSE(model.editor(key).contains("url"));
  model.setColor(key, "default", "red");
  EXPECT_FALSE(model.dirty());
  model.setColor(key, "default", "#123456");
  EXPECT_TRUE(model.dirty());
  model.read(*original.value, true);
  EXPECT_FALSE(model.dirty());
  model.setColor(key, "default", "#123456");
  ASSERT_EQ(model.save(path, {}, {}).status, C::SaveStatus::Success);
  EXPECT_TRUE(read(path).contains("default=#123456"));
  model.setColor(key, "default", {});
  ASSERT_EQ(model.save(path, {}, {}).status, C::SaveStatus::Success);
  EXPECT_FALSE(read(path).contains("colors"));
  EXPECT_EQ(stores, 0);
  ASSERT_TRUE(model.apply(key, {{"label", "New"}, {"url", "https://example.org/replacement"}}).isEmpty());
  ASSERT_EQ(model.save(path, {}, {}).status, C::SaveStatus::Success);
  EXPECT_EQ(stores, 1);
  EXPECT_FALSE(read(path).contains("https://"));
}
