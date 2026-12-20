#include "AppearanceAdapterClient.h"
#include "AppearanceEditModel.h"
#include "AppearanceFileService.h"
#include "FontListModel.h"
#include "SettingsSaveCoordinator.h"
#include "ShellConfigFileService.h"
#include "ShellSettingsEditModel.h"

#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>

#include <gtest/gtest.h>
#include <holonight/config/appearance_document.h>
#include <holonight/config/store.h>
#include <holonight_shell_config/config_writer.h>

namespace {

QByteArray readBytes(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  return file.readAll();
}

QByteArray fileHash(const QString& path) {
  QFile file(path);
  if (!file.open(QIODevice::ReadOnly)) {
    return {};
  }
  return QCryptographicHash::hash(file.readAll(), QCryptographicHash::Sha256);
}

void writeBytes(const QString& path, const QByteArray& contents) {
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  ASSERT_EQ(file.write(contents), contents.size());
}

QString writeAdapter(const QTemporaryDir& directory, const QByteArray& body) {
  const QString path = directory.filePath(QStringLiteral("adapter"));
  writeBytes(path, QByteArrayLiteral("#!/bin/sh\n") + body);
  EXPECT_TRUE(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner));
  return path;
}

}  // namespace

TEST(AppearanceEditModelTest, UsesCanonicalDefaultsAndRanges) {
  AppearanceEditModel model;
  EXPECT_EQ(model.themeScheme(), QStringLiteral("holonight-dark"));
  EXPECT_EQ(model.uiFontSize(), 12);
  model.setUiFontSize(2);
  EXPECT_EQ(model.uiFontSize(), 6);
  model.setLayoutScale(9.0);
  EXPECT_DOUBLE_EQ(model.layoutScale(), 3.0);
  model.setShapeScale(0.1);
  EXPECT_DOUBLE_EQ(model.shapeScale(), 0.25);
  EXPECT_TRUE(model.isDirty());
  model.markSaved();
  EXPECT_FALSE(model.isDirty());
}

TEST(AppearanceEditModelTest, OptionalShapeOverridesRoundTrip) {
  AppearanceEditModel model;
  QSignalSpy radius_enabled_spy(&model, &AppearanceEditModel::baseRadiusEnabledChanged);
  EXPECT_FALSE(model.baseRadiusEnabled());
  model.setBaseRadiusEnabled(true);
  model.setBaseRadius(200.0);
  EXPECT_TRUE(model.value().shape.base_radius.has_value());
  EXPECT_DOUBLE_EQ(*model.value().shape.base_radius, 128.0);
  EXPECT_EQ(radius_enabled_spy.count(), 1);
  model.setBaseRadiusEnabled(false);
  EXPECT_FALSE(model.value().shape.base_radius.has_value());
}

TEST(AppearanceEditModelTest, SettingOptionalExtentEnablesItAndNotifies) {
  AppearanceEditModel model;
  QSignalSpy chamfer_enabled_spy(&model, &AppearanceEditModel::baseChamferEnabledChanged);

  model.setBaseChamfer(12.0);

  EXPECT_TRUE(model.baseChamferEnabled());
  EXPECT_DOUBLE_EQ(model.baseChamfer(), 12.0);
  EXPECT_EQ(chamfer_enabled_spy.count(), 1);
}

TEST(AppearanceEditModelTest, ConvertsEveryCanonicalSelectionWithoutPersistingMode) {
  AppearanceEditModel model;
  model.setThemeMode(QStringLiteral("light"));
  model.setThemeAccent(QStringLiteral("violet"));
  model.setUiFont(QStringLiteral("UI Test"));
  model.setUiFontSize(48);
  model.setMonospaceFont(QStringLiteral("Mono Test"));
  model.setMonospaceFontSize(6);
  model.setTitleFont(QStringLiteral("Title Test"));
  model.setTitleFontSize(19);
  model.setDisplayFont(QStringLiteral("Display Test"));
  model.setDisplayFontSize(31);
  model.setIconTheme(QStringLiteral("Icons Test"));
  model.setFallbackIconTheme(QStringLiteral("Fallback Test"));
  model.setCursorTheme(QStringLiteral("Cursor Test"));
  model.setLayoutScale(0.5);
  model.setShapeStyle(QStringLiteral("chamfered"));
  model.setShapeScale(4.0);
  model.setBaseRadius(128.0);
  model.setBaseChamfer(64.0);

  const auto& value = model.value();
  EXPECT_EQ(model.themeMode(), QStringLiteral("light"));
  EXPECT_EQ(value.theme.accent, "violet");
  EXPECT_EQ(value.typography.ui_family, "UI Test");
  EXPECT_EQ(value.typography.ui_size, 48);
  EXPECT_EQ(value.typography.monospace_family, "Mono Test");
  EXPECT_EQ(value.typography.monospace_size, 6);
  EXPECT_EQ(value.typography.title_family, "Title Test");
  EXPECT_EQ(value.typography.title_size, 19);
  EXPECT_EQ(value.typography.display_family, "Display Test");
  EXPECT_EQ(value.typography.display_size, 31);
  EXPECT_EQ(value.icons.theme, "Icons Test");
  EXPECT_EQ(value.icons.fallback, "Fallback Test");
  EXPECT_EQ(value.icons.cursor, "Cursor Test");
  EXPECT_DOUBLE_EQ(value.layout.scale, 0.5);
  EXPECT_EQ(value.shape.style, HoloNight::Config::ShapeStyle::Chamfered);
  EXPECT_DOUBLE_EQ(value.shape.scale, 4.0);
  EXPECT_DOUBLE_EQ(*value.shape.base_radius, 128.0);
  EXPECT_DOUBLE_EQ(*value.shape.base_chamfer, 64.0);
}

TEST(FontListModelTest, RetainsUnavailableConfiguredFamily) {
  FontListModel model;
  const QString unavailable = QStringLiteral("HoloNight Definitely Missing Font");
  model.setRetainedFamily(unavailable);
  EXPECT_GE(model.indexOf(unavailable), 0);
}

TEST(AppearanceFileServiceTest, MissingLoadsDefaultsWithoutCreatingFileOrDirtying) {
  QTemporaryDir directory;
  AppearanceEditModel model;
  const QString path = directory.filePath(QStringLiteral("appearance.toml"));
  AppearanceFileService service(&model, path);
  EXPECT_TRUE(service.load());
  EXPECT_FALSE(QFile::exists(path));
  EXPECT_FALSE(model.isDirty());
}

TEST(AppearanceFileServiceTest, InvalidExternalDocumentBlocksSaving) {
  QTemporaryDir directory;
  AppearanceEditModel model;
  const QString path = directory.filePath(QStringLiteral("appearance.toml"));
  AppearanceFileService service(&model, path);
  ASSERT_TRUE(service.load());
  model.setThemeAccent(QStringLiteral("cyan"));
  QFile external(path);
  ASSERT_TRUE(external.open(QIODevice::WriteOnly));
  external.write("external");
  external.close();
  EXPECT_EQ(service.save(), AppearanceFileService::SaveResult::Error);
  ASSERT_TRUE(external.open(QIODevice::WriteOnly));
  external.write("changed again");
  external.close();
  EXPECT_EQ(service.save(), AppearanceFileService::SaveResult::Error);
  EXPECT_TRUE(model.isDirty());
}

TEST(AppearanceFileServiceTest, InvalidStartupUsesCleanDefaultsAndBlocksSaving) {
  QTemporaryDir directory;
  const QString path = directory.filePath(QStringLiteral("appearance.toml"));
  writeBytes(path, QByteArrayLiteral("not valid toml SECRET_VALUE"));
  AppearanceEditModel model;
  AppearanceFileService service(&model, path);

  EXPECT_FALSE(service.load());

  EXPECT_EQ(model.themeScheme(), QStringLiteral("holonight-dark"));
  EXPECT_FALSE(model.isDirty());
  EXPECT_FALSE(service.error().contains(QStringLiteral("SECRET_VALUE")));
  EXPECT_EQ(service.save(), AppearanceFileService::SaveResult::Error);
  EXPECT_FALSE(model.isDirty());
  EXPECT_EQ(readBytes(path), QByteArrayLiteral("not valid toml SECRET_VALUE"));
}

TEST(AppearanceFileServiceTest, SelectedConflictCanKeepPendingWhilePreservingUnknownText) {
  QTemporaryDir directory;
  const QString path = directory.filePath(QStringLiteral("appearance.toml"));
  AppearanceEditModel model;
  AppearanceFileService service(&model, path);
  ASSERT_TRUE(service.load());
  model.setThemeAccent(QStringLiteral("cyan"));
  writeBytes(path, QByteArrayLiteral("version = 2\n# preserved\nunknown = 42\n[theme]\naccent = \"violet\"\n"));
  ASSERT_EQ(service.save(), AppearanceFileService::SaveResult::Conflict);

  model.document()->resolve(QStringLiteral("themeAccent"), true);
  EXPECT_EQ(service.save(), AppearanceFileService::SaveResult::Success);
  EXPECT_FALSE(model.isDirty());
  EXPECT_TRUE(readBytes(path).contains("# preserved\nunknown = 42"));
  ASSERT_TRUE(HoloNight::Config::readAppearanceDocument(path.toStdString()));
  EXPECT_EQ(HoloNight::Config::readAppearanceDocument(path.toStdString()).value->appearance.theme.accent, "cyan");
}

TEST(AppearanceFileServiceTest, FailedDiscardRetainsEditedValueAndSnapshot) {
  QTemporaryDir directory;
  const QString path = directory.filePath(QStringLiteral("appearance.toml"));
  ASSERT_TRUE(HoloNight::Config::writeAtomically(HoloNight::Config::defaults(), path.toStdString()));
  AppearanceEditModel model;
  AppearanceFileService service(&model, path);
  ASSERT_TRUE(service.load());
  model.setThemeAccent(QStringLiteral("cyan"));
  writeBytes(path, QByteArrayLiteral("invalid"));

  EXPECT_FALSE(service.load());
  EXPECT_EQ(model.themeAccent(), QStringLiteral("cyan"));
  EXPECT_TRUE(model.isDirty());
}

TEST(AppearanceFileServiceTest, AppearanceOnlySaveDoesNotCreateProductConfig) {
  QTemporaryDir directory;
  AppearanceEditModel model;
  const QString appearance_path = directory.filePath(QStringLiteral("appearance.toml"));
  AppearanceFileService service(&model, appearance_path);
  ASSERT_TRUE(service.load());
  model.setThemeAccent(QStringLiteral("cyan"));

  EXPECT_EQ(service.save(), AppearanceFileService::SaveResult::Success);
  EXPECT_FALSE(QFile::exists(directory.filePath(QStringLiteral("config.toml"))));
}

TEST(AppearanceFileServiceTest, AtomicWriteFailureLeavesDomainDirty) {
  QTemporaryDir directory;
  const QString unwritable_path = directory.path();
  AppearanceEditModel model;
  AppearanceFileService service(&model, unwritable_path);
  model.setThemeAccent(QStringLiteral("cyan"));

  EXPECT_EQ(service.save(), AppearanceFileService::SaveResult::Error);
  EXPECT_TRUE(model.isDirty());
}

TEST(AppearanceFileServiceTest, RollbackRestoresExactBytesAndPermissions) {
  QTemporaryDir directory;
  const QString path = directory.filePath(QStringLiteral("appearance.toml"));
  const QByteArray original = QByteArrayLiteral("version = 2\n# retained bytes\n");
  writeBytes(path, original);
  ASSERT_TRUE(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));
  AppearanceEditModel model;
  AppearanceFileService service(&model, path);
  ASSERT_TRUE(service.load());
  model.setThemeAccent(QStringLiteral("cyan"));

  ASSERT_EQ(service.stage(), AppearanceFileService::SaveResult::Success);
  ASSERT_TRUE(service.rollback());

  QFile restored(path);
  ASSERT_TRUE(restored.open(QIODevice::ReadOnly));
  EXPECT_EQ(restored.readAll(), original);
  EXPECT_EQ(restored.permissions() & (QFile::ReadOwner | QFile::WriteOwner | QFile::ExeOwner),
            QFile::ReadOwner | QFile::WriteOwner);
  EXPECT_TRUE(model.isDirty());
}

TEST(AppearanceFileServiceTest, RollbackRemovesNewCanonicalFile) {
  QTemporaryDir directory;
  const QString path = directory.filePath(QStringLiteral("appearance.toml"));
  AppearanceEditModel model;
  AppearanceFileService service(&model, path);
  ASSERT_TRUE(service.load());
  model.setThemeAccent(QStringLiteral("cyan"));
  ASSERT_EQ(service.stage(), AppearanceFileService::SaveResult::Success);
  ASSERT_TRUE(QFile::exists(path));
  EXPECT_TRUE(service.rollback());
  EXPECT_FALSE(QFile::exists(path));
  EXPECT_TRUE(model.isDirty());
}

TEST(AppearanceAdapterClientTest, AcceptsVersionOneDegradedResponse) {
  QTemporaryDir directory;
  const QString adapter = writeAdapter(
      directory,
      QByteArrayLiteral("printf '%s\\n' '{\"protocol_version\":1,\"operation\":\"status\",\"result\":\"degraded\","
                        "\"success\":true,\"degraded\":true,\"outputs\":[{\"name\":\"gtk\",\"status\":\"unavailable\","
                        "\"apply_mode\":\"live\",\"diagnostic\":\"native fallback\"}]}'\n"));
  AppearanceAdapterClient client(adapter);
  QSignalSpy completed(&client, &AppearanceAdapterClient::completed);
  client.status();
  ASSERT_TRUE(completed.wait());
  EXPECT_EQ(client.outputs().size(), 1);
  EXPECT_TRUE(client.resultText().contains(QStringLiteral("limited")));
}

TEST(AppearanceAdapterClientTest, StatusPassesCanonicalAppearancePath) {
  QTemporaryDir directory;
  const QString arguments_path = directory.filePath(QStringLiteral("arguments"));
  const QString appearance_path = directory.filePath(QStringLiteral("appearance.toml"));
  const QString adapter = writeAdapter(
      directory, QByteArrayLiteral("printf '%s\\n' \"$@\" >'") + arguments_path.toUtf8() +
                     QByteArrayLiteral("'\nprintf '%s\\n' "
                                       "'{\"protocol_version\":1,\"operation\":\"status\",\"result\":\"success\","
                                       "\"success\":true,\"degraded\":false,\"outputs\":[]}'\n"));
  AppearanceAdapterClient client(adapter);
  QSignalSpy completed(&client, &AppearanceAdapterClient::completed);
  client.status(appearance_path);
  ASSERT_TRUE(completed.wait());
  QFile arguments(arguments_path);
  ASSERT_TRUE(arguments.open(QIODevice::ReadOnly));
  EXPECT_EQ(arguments.readAll(), QByteArrayLiteral("status\n--json\n--appearance\n") + appearance_path.toUtf8() + '\n');
}

TEST(AppearanceAdapterClientTest, RejectsMalformedResponseWithoutLeakingStderr) {
  QTemporaryDir directory;
  const QString adapter = writeAdapter(directory, QByteArrayLiteral("echo SECRET_PATH >&2\nprintf 'invalid'\n"));
  AppearanceAdapterClient client(adapter);
  QSignalSpy failed(&client, &AppearanceAdapterClient::failed);
  client.status();
  ASSERT_TRUE(failed.wait());
  EXPECT_FALSE(client.resultText().contains(QStringLiteral("SECRET_PATH")));
}

TEST(SettingsSaveCoordinatorTest, AdapterFailureRollsBackAppearanceButSavesShell) {
  QTemporaryDir directory;
  const QString adapter_path = writeAdapter(directory, QByteArrayLiteral("printf 'invalid'\n"));
  const QString appearance_path = directory.filePath(QStringLiteral("appearance.toml"));
  const QString shell_path = directory.filePath(QStringLiteral("config.toml"));
  const QByteArray original = QByteArrayLiteral("version = 2\n# exact prior file\n");
  writeBytes(appearance_path, original);
  AppearanceEditModel appearance;
  ShellSettingsEditModel shell;
  AppearanceFileService appearance_files(&appearance, appearance_path);
  ShellConfigFileService shell_files(&shell, shell_path);
  ASSERT_TRUE(appearance_files.load());
  appearance.setThemeAccent(QStringLiteral("cyan"));
  ASSERT_TRUE(shell_files.load());
  shell.setworkspaceCount(7);
  AppearanceAdapterClient adapter(adapter_path);
  SettingsSaveCoordinator coordinator(&appearance, &appearance_files, &shell, &shell_files, &adapter);
  QSignalSpy busy(&coordinator, &SettingsSaveCoordinator::isBusyChanged);

  coordinator.save();
  ASSERT_TRUE(busy.wait());

  QFile restored(appearance_path);
  ASSERT_TRUE(restored.open(QIODevice::ReadOnly));
  EXPECT_EQ(restored.readAll(), original);
  EXPECT_TRUE(appearance.isDirty());
  EXPECT_FALSE(shell.isDirty());
  EXPECT_TRUE(coordinator.resultText().contains(QStringLiteral("Preferences")));
}

TEST(ShellConfigFileServiceTest, ProductSaveDoesNotCreateAppearanceFile) {
  QTemporaryDir directory;
  ShellSettingsEditModel model;
  const QString product = directory.filePath(QStringLiteral("config.toml"));
  ShellConfigFileService service(&model, product);
  ASSERT_TRUE(service.load());
  model.setworkspaceCount(7);
  EXPECT_EQ(service.save(), ShellConfigFileService::SaveResult::Success);
  EXPECT_TRUE(QFile::exists(product));
  EXPECT_FALSE(QFile::exists(directory.filePath(QStringLiteral("appearance.toml"))));
}

TEST(ShellConfigFileServiceTest, FailedDiscardRetainsProductEdit) {
  QTemporaryDir directory;
  const QString path = directory.filePath(QStringLiteral("config.toml"));
  ASSERT_TRUE(HoloNight::ShellConfig::ProductConfigWriter::write({}, path));
  ShellSettingsEditModel model;
  ShellConfigFileService service(&model, path);
  ASSERT_TRUE(service.load());
  model.setworkspaceCount(7);
  writeBytes(path, QByteArrayLiteral("invalid"));

  EXPECT_FALSE(service.load());
  EXPECT_EQ(model.workspaceCount(), 7);
  EXPECT_TRUE(model.isDirty());
}

TEST(SettingsSaveCoordinatorTest, AppearanceSuccessAndShellFailureAreIndependentAndRetryable) {
  QTemporaryDir directory;
  const QString appearance_path = directory.filePath(QStringLiteral("appearance.toml"));
  const QString shell_path = directory.filePath(QStringLiteral("blocked-product"));
  ASSERT_TRUE(QDir().mkdir(shell_path));
  AppearanceEditModel appearance;
  ShellSettingsEditModel shell;
  AppearanceFileService appearance_files(&appearance, appearance_path);
  ShellConfigFileService shell_files(&shell, shell_path);
  ASSERT_TRUE(appearance_files.load());
  ASSERT_FALSE(shell_files.load());
  appearance.setThemeAccent(QStringLiteral("cyan"));
  shell.setworkspaceCount(7);
  SettingsSaveCoordinator coordinator(&appearance, &appearance_files, &shell, &shell_files);

  coordinator.save();

  EXPECT_FALSE(appearance.isDirty());
  EXPECT_TRUE(shell.isDirty());
  EXPECT_TRUE(coordinator.resultText().contains(QStringLiteral("Preferences")));
  const QByteArray appearance_hash = fileHash(appearance_path);
  ASSERT_TRUE(QDir().rmdir(shell_path));
  coordinator.save();
  EXPECT_FALSE(shell.isDirty());
  EXPECT_EQ(fileHash(appearance_path), appearance_hash);
}

TEST(SettingsSaveCoordinatorTest, AppearanceFailureDoesNotPreventShellSuccess) {
  QTemporaryDir directory;
  const QString appearance_path = directory.filePath(QStringLiteral("blocked-appearance"));
  const QString shell_path = directory.filePath(QStringLiteral("config.toml"));
  ASSERT_TRUE(QDir().mkdir(appearance_path));
  AppearanceEditModel appearance;
  ShellSettingsEditModel shell;
  AppearanceFileService appearance_files(&appearance, appearance_path);
  ShellConfigFileService shell_files(&shell, shell_path);
  ASSERT_TRUE(shell_files.load());
  appearance.setThemeAccent(QStringLiteral("cyan"));
  shell.setworkspaceCount(7);
  SettingsSaveCoordinator coordinator(&appearance, &appearance_files, &shell, &shell_files);

  coordinator.save();

  EXPECT_TRUE(appearance.isDirty());
  EXPECT_FALSE(shell.isDirty());
  EXPECT_TRUE(QFile::exists(shell_path));
  EXPECT_TRUE(coordinator.resultText().contains(QStringLiteral("Preferences")));
}

TEST(SettingsSaveCoordinatorTest, DiscardReloadsDirtyDomainsIndependently) {
  QTemporaryDir directory;
  const QString appearance_path = directory.filePath(QStringLiteral("appearance.toml"));
  const QString shell_path = directory.filePath(QStringLiteral("config.toml"));
  ASSERT_TRUE(HoloNight::Config::writeAtomically(HoloNight::Config::defaults(), appearance_path.toStdString()));
  ASSERT_TRUE(HoloNight::ShellConfig::ProductConfigWriter::write({}, shell_path));
  AppearanceEditModel appearance;
  ShellSettingsEditModel shell;
  AppearanceFileService appearance_files(&appearance, appearance_path);
  ShellConfigFileService shell_files(&shell, shell_path);
  ASSERT_TRUE(appearance_files.load());
  ASSERT_TRUE(shell_files.load());
  appearance.setThemeAccent(QStringLiteral("cyan"));
  shell.setworkspaceCount(7);
  writeBytes(appearance_path, QByteArrayLiteral("invalid"));
  SettingsSaveCoordinator coordinator(&appearance, &appearance_files, &shell, &shell_files);

  coordinator.discard();

  EXPECT_TRUE(appearance.isDirty());
  EXPECT_EQ(appearance.themeAccent(), QStringLiteral("cyan"));
  EXPECT_FALSE(shell.isDirty());
  EXPECT_EQ(shell.workspaceCount(), 5);
  EXPECT_TRUE(coordinator.resultText().contains(QStringLiteral("Appearance")));
}

TEST(SettingsSaveCoordinatorTest, ConflictCancelRetainsEditsAndSelectedKeepAllowsSaving) {
  QTemporaryDir directory;
  const QString appearance_path = directory.filePath(QStringLiteral("appearance.toml"));
  AppearanceEditModel appearance;
  ShellSettingsEditModel shell;
  AppearanceFileService appearance_files(&appearance, appearance_path);
  ShellConfigFileService shell_files(&shell, directory.filePath(QStringLiteral("config.toml")));
  ASSERT_TRUE(appearance_files.load());
  appearance.setThemeAccent(QStringLiteral("cyan"));
  writeBytes(appearance_path, QByteArrayLiteral("version = 2\n[theme]\naccent = \"violet\"\n"));
  SettingsSaveCoordinator coordinator(&appearance, &appearance_files, &shell, &shell_files);

  coordinator.save();
  ASSERT_EQ(coordinator.conflictDomain(), QStringLiteral("Appearance"));
  coordinator.cancelConflict();
  EXPECT_TRUE(coordinator.conflictDomain().isEmpty());
  EXPECT_TRUE(appearance.isDirty());
  coordinator.save();
  coordinator.resolveConflict(QStringLiteral("Appearance"), QStringLiteral("themeAccent"), true);
  coordinator.save();
  EXPECT_FALSE(appearance.isDirty());
  EXPECT_TRUE(coordinator.conflictDomain().isEmpty());
}

TEST(SettingsSaveCoordinatorTest, ReloadConflictAcceptsExternalAppearance) {
  QTemporaryDir directory;
  const QString appearance_path = directory.filePath(QStringLiteral("appearance.toml"));
  AppearanceEditModel appearance;
  ShellSettingsEditModel shell;
  AppearanceFileService appearance_files(&appearance, appearance_path);
  ShellConfigFileService shell_files(&shell, directory.filePath(QStringLiteral("config.toml")));
  ASSERT_TRUE(appearance_files.load());
  appearance.setThemeAccent(QStringLiteral("cyan"));
  auto external = HoloNight::Config::defaults();
  external.theme.accent = "violet";
  ASSERT_TRUE(HoloNight::Config::writeAtomically(external, appearance_path.toStdString()));
  SettingsSaveCoordinator coordinator(&appearance, &appearance_files, &shell, &shell_files);
  coordinator.save();
  ASSERT_EQ(coordinator.conflictDomain(), QStringLiteral("Appearance"));

  coordinator.resolveConflict(QStringLiteral("Appearance"), QStringLiteral("themeAccent"), false);

  EXPECT_TRUE(coordinator.conflictDomain().isEmpty());
  EXPECT_FALSE(appearance.isDirty());
  EXPECT_EQ(appearance.themeAccent(), QStringLiteral("violet"));
}

TEST(SettingsSaveCoordinatorTest, SaveReentryWhileBusyIsIgnored) {
  QTemporaryDir directory;
  AppearanceEditModel appearance;
  ShellSettingsEditModel shell;
  AppearanceFileService appearance_files(&appearance, directory.filePath(QStringLiteral("appearance.toml")));
  ShellConfigFileService shell_files(&shell, directory.filePath(QStringLiteral("config.toml")));
  ASSERT_TRUE(appearance_files.load());
  appearance.setThemeAccent(QStringLiteral("cyan"));
  SettingsSaveCoordinator coordinator(&appearance, &appearance_files, &shell, &shell_files);
  int busy_entries = 0;
  QObject::connect(&coordinator, &SettingsSaveCoordinator::isBusyChanged, [&] {
    if (coordinator.isBusy()) {
      ++busy_entries;
      coordinator.save();
    }
  });

  coordinator.save();

  EXPECT_EQ(busy_entries, 1);
  EXPECT_FALSE(appearance.isDirty());
}

TEST(ShellSettingsEditModelTest, TaskbarSettingsTrackDirtyAndReload) {
  ShellSettingsEditModel model;
  HoloNight::ShellConfig::ProductConfig config;
  model.load(config);
  EXPECT_TRUE(model.taskbarEnabled());
  EXPECT_TRUE(model.taskbarGrouped());
  EXPECT_TRUE(model.windowOverviewAccess());
  EXPECT_FALSE(model.desktopMenuEnabled());
  model.settaskbarEnabled(false);
  model.settaskbarGrouped(false);
  model.setwindowOverviewAccess(false);
  model.setdesktopMenuEnabled(true);
  EXPECT_TRUE(model.isDirty());
  const auto saved = model.value();
  model.load(saved);
  EXPECT_FALSE(model.isDirty());
  EXPECT_FALSE(model.taskbarEnabled());
  EXPECT_FALSE(model.taskbarGrouped());
  EXPECT_FALSE(model.windowOverviewAccess());
  EXPECT_TRUE(model.desktopMenuEnabled());
}

TEST(AppearanceEditModelTest, SchemeSelectionCoordinatesBuiltInIconsAndPreservesCustomSettings) {
  AppearanceEditModel model;
  model.setIconTheme("HoloNight");
  model.setFallbackIconTheme("Papirus");
  model.setThemeScheme("holonight-mocha");
  EXPECT_EQ(model.iconTheme(), "HoloNight-Dark");
  EXPECT_EQ(model.fallbackIconTheme(), "Papirus-Dark");
  model.setThemeMode("light");
  EXPECT_EQ(model.iconTheme(), "HoloNight");
  EXPECT_EQ(model.fallbackIconTheme(), "Papirus");
  model.setIconTheme("Custom");
  model.setCursorTheme("CustomCursor");
  model.setThemeMode("dark");
  EXPECT_EQ(model.iconTheme(), "Custom");
  EXPECT_EQ(model.fallbackIconTheme(), "Papirus-Dark");
  EXPECT_EQ(model.cursorTheme(), "CustomCursor");
}

TEST(AppearanceEditModelTest, CoordinatedIconsDiscardAndSaveWithDocument) {
  QTemporaryDir directory;
  AppearanceEditModel model;
  AppearanceFileService files(&model, directory.filePath("appearance.toml"));
  ASSERT_TRUE(files.load());
  model.setThemeScheme("holonight-light");
  ASSERT_EQ(files.save(), AppearanceFileService::SaveResult::Success);
  model.setThemeMode("dark");
  EXPECT_EQ(model.iconTheme(), "HoloNight-Dark");
  ASSERT_TRUE(files.load());
  EXPECT_EQ(model.themeMode(), "light");
  EXPECT_EQ(model.iconTheme(), "HoloNight");
  model.setThemeMode("dark");
  ASSERT_EQ(files.stage(), AppearanceFileService::SaveResult::Success);
  ASSERT_TRUE(files.rollback());
  EXPECT_EQ(model.iconTheme(), "HoloNight-Dark");
  ASSERT_TRUE(files.load());
  EXPECT_EQ(model.iconTheme(), "HoloNight");
  model.setThemeMode("dark");
  ASSERT_EQ(files.save(), AppearanceFileService::SaveResult::Success);
  ASSERT_TRUE(files.load());
  EXPECT_EQ(model.iconTheme(), "HoloNight-Dark");
  EXPECT_EQ(model.fallbackIconTheme(), "Papirus-Dark");
}

TEST(SettingsSaveCoordinatorTest, OlderAdapterRequiresUpdateAndRetainsEdits) {
  QTemporaryDir directory;
  const QString adapter_path = writeAdapter(
      directory,
      QByteArrayLiteral(
          "cat <<'RESPONSE'\n"
          R"({"protocol_version":1,"operation":"apply","result":"degraded","success":true,"degraded":true,"outputs":[{"name":"labwc/font/ActiveWindow/size","status":"conflict","apply_mode":"live","diagnostic":"Whole labwc update skipped: field ActiveWindow/size at /test/rc.xml; expected last-written value [13], actual [12]."}]})"
          "\nRESPONSE\n"));
  AppearanceEditModel appearance;
  ShellSettingsEditModel shell;
  AppearanceFileService appearance_files(&appearance, directory.filePath("appearance.toml"));
  ShellConfigFileService shell_files(&shell, directory.filePath("config.toml"));
  ASSERT_TRUE(appearance_files.load());
  ASSERT_TRUE(shell_files.load());
  appearance.setThemeScheme("holonight-light");
  AppearanceAdapterClient adapter(adapter_path);
  SettingsSaveCoordinator coordinator(&appearance, &appearance_files, &shell, &shell_files, &adapter);
  QSignalSpy busy(&coordinator, &SettingsSaveCoordinator::isBusyChanged);
  coordinator.save();
  ASSERT_TRUE(busy.wait());
  EXPECT_TRUE(appearance.isDirty());
  EXPECT_TRUE(coordinator.resultText().contains("Update the appearance adapter"));
}

TEST(AppearanceAdapterClientTest, ReplacementRequiresCapabilityAndReportsBackup) {
  QTemporaryDir directory;
  const QString arguments_path = directory.filePath("arguments");
  const QString adapter = writeAdapter(
      directory,
      QByteArrayLiteral("if [ \"$1\" = capabilities ]; then\n"
                        "printf '%s\\n' "
                        "'{\"protocol_version\":1,\"operation\":\"capabilities\",\"success\":true,\"capabilities\":["
                        "\"replace-policy\"]}'\n"
                        "exit 0\nfi\nprintf '%s\\n' \"$@\" >'") +
          arguments_path.toUtf8() +
          QByteArrayLiteral("'\nprintf '%s\\n' "
                            "'{\"protocol_version\":1,\"operation\":\"apply\",\"result\":\"success\",\"success\":true,"
                            "\"degraded\":false,\"outputs\":[],\"backup_location\":\"/test/backups/one\"}'\n"));
  AppearanceAdapterClient client(adapter);
  QSignalSpy completed(&client, &AppearanceAdapterClient::completed);
  client.apply("/test/appearance.toml");
  ASSERT_TRUE(completed.wait());
  QFile arguments(arguments_path);
  ASSERT_TRUE(arguments.open(QIODevice::ReadOnly));
  EXPECT_EQ(arguments.readAll(), "apply\n--appearance\n/test/appearance.toml\n--policy\nreplace\n--json\n");
  EXPECT_EQ(client.backupLocation(), "/test/backups/one");
  EXPECT_EQ(client.resultText(), "Applied; custom settings backed up");
}

TEST(SettingsSaveCoordinatorTest, TitlebarDraftAndIndependentSaveOutcomes) {
  QTemporaryDir directory;
  const auto script = writeAdapter(directory, R"sh(
cd "${0%/*}"
echo "$1" >> calls
layout=icon:close
status=unchanged
case "$1" in
 capabilities) echo '{"protocol_version":1,"operation":"capabilities","success":true,"capabilities":["replace-policy","labwc-titlebar"]}'; exit ;;
 apply) if test -f fail; then exit 1; fi ;;
 labwc-titlebar-set)
    if test -f conflict; then layout=:desk; status=conflict
    elif test -f failwrite; then exit 1
    else layout=$8; status=applied; fi ;;
esac
echo '{"protocol_version":1,"operation":"'"$1"'","result":"success","success":true,"outputs":[{"name":"labwc/titlebar","status":"'"$status"'","apply_mode":"live"}],"titlebar":{"path":"/rc.xml","editable":true,"layout":"'"$layout"'"}}'
)sh");
  AppearanceEditModel appearance;
  ShellSettingsEditModel shell;
  AppearanceFileService files(&appearance, directory.filePath("appearance.toml"));
  ShellConfigFileService shell_files(&shell, directory.filePath("config.toml"));
  ASSERT_TRUE(files.load());
  ASSERT_TRUE(shell_files.load());
  AppearanceAdapterClient adapter(script);
  SettingsSaveCoordinator coordinator(&appearance, &files, &shell, &shell_files, &adapter);
  auto* model = coordinator.titlebar();
  model->refresh();
  ASSERT_TRUE(QTest::qWaitFor([&] { return model->editable(); }));
  model->place("shade", true, 0);
  model->place("close", true, 0);
  EXPECT_EQ(model->right(), (QStringList{"close", "shade"}));
  model->place("shade", false);
  model->remove("close");
  model->refresh();
  EXPECT_EQ(model->left(), (QStringList{"icon", "shade"}));
  EXPECT_TRUE(model->available().contains("close"));
  EXPECT_TRUE(coordinator.isDirty());
  coordinator.discard();
  ASSERT_TRUE(QTest::qWaitFor([&] { return model->editable(); }));
  EXPECT_FALSE(coordinator.isDirty());
  model->place("shade", true, 0);
  appearance.setThemeAccent("cyan");
  writeBytes(directory.filePath("fail"), "");
  QSignalSpy saved(model, &LabwcTitlebarModel::saved);
  coordinator.save();
  ASSERT_TRUE(saved.wait());
  EXPECT_FALSE(model->dirty());
  EXPECT_TRUE(appearance.isDirty());
  EXPECT_TRUE(coordinator.resultText().contains("Window titlebar saved"));
  EXPECT_TRUE(readBytes(directory.filePath("calls")).endsWith("apply\nlabwc-titlebar-set\n"));
  ASSERT_TRUE(QFile::rename(directory.filePath("fail"), directory.filePath("failwrite")));
  model->remove("close");
  coordinator.save();
  ASSERT_TRUE(saved.wait());
  EXPECT_TRUE(model->dirty());
  EXPECT_FALSE(appearance.isDirty());
  ASSERT_TRUE(QFile::rename(directory.filePath("failwrite"), directory.filePath("conflict")));
  coordinator.save();
  ASSERT_TRUE(saved.wait());
  ASSERT_EQ(coordinator.conflicts().size(), 1);
  coordinator.resolveConflict("Window titlebar", "layout", true);
  EXPECT_TRUE(model->dirty());
  EXPECT_FALSE(model->conflict());
  coordinator.save();
  ASSERT_TRUE(saved.wait());
  coordinator.resolveConflict("Window titlebar", "layout", false);
  EXPECT_EQ(model->right(), QStringList{"desk"});
  EXPECT_FALSE(coordinator.isDirty());
}
