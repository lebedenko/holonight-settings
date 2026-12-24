// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
#include "WallpaperController.h"
#include "WallpaperModel.h"

#include <QFile>
#include <QImage>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <gtest/gtest.h>
#include <holonight_shell_config/config_schema.h>

namespace Config = HoloNight::Config;
namespace {
void write(const QString& path, const QByteArray& bytes) {
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::WriteOnly));
  ASSERT_EQ(file.write(bytes), bytes.size());
}
QString image(const QString& folder, const QString& name) {
  const QString path = folder + '/' + name;
  QImage picture(24, 16, QImage::Format_RGB32);
  picture.fill(Qt::blue);
  EXPECT_TRUE(picture.save(path));
  return path;
}
}  // namespace
TEST(WallpaperControllerTest, EncodesEscapesAsARealStringArray) {
  const QStringList paths{QStringLiteral("/a/quote\"slash\\line\n\t.png"), QString::fromUtf8("/a/🌙.png")};
  const auto parsed = Config::parseDocument("[background]\nimages = []\n");
  ASSERT_TRUE(parsed);
  const auto patched = Config::patchDocument(*parsed.value,
                                             {
                                                 {
                                                     .key = {"background", "images"},
                                                     .baseline = parsed.value->value({"background", "images"}),
                                                     .pending = WallpaperController::encodeImages(paths),
                                                 },
                                             },
                                             HoloNight::ShellConfig::documentSchema());
  ASSERT_EQ(patched.status, Config::SaveStatus::Success);
  const auto decoded = HoloNight::ShellConfig::decodeDocument(*patched.snapshot);
  ASSERT_TRUE(decoded);
  EXPECT_EQ(decoded.value->background.images, paths);
}
TEST(WallpaperControllerTest, FirstIndividualApplyCapturesVisibleLegacyAssignments) {
  QTemporaryDir folder;
  const auto config = folder.filePath("shell.toml");
  const QByteArray legacy = "[background]\nimages = ['~/missing', '', 'trailing'] # preserve\ncustom = true\n";
  write(config, legacy);
  WallpaperController controller(nullptr, config);
  controller.setDisplays({"eDP-1", "DP-3"}, "eDP-1");
  controller.reopen("DP-3");
  const auto wall = image(folder.path(), "one\"\\.png");
  controller.select(wall);
  QFile file(config);
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  EXPECT_EQ(file.readAll(), legacy);
  controller.discard();
  EXPECT_TRUE(controller.selectedPath().isEmpty());
  EXPECT_FALSE(controller.canApply());
  controller.select(wall);
  controller.setDisplays({"DP-3", "eDP-1"}, "DP-3");
  EXPECT_EQ(controller.target(), 0);
  EXPECT_EQ(controller.selectedPath(), wall);
  ASSERT_TRUE(controller.apply()) << controller.error().toStdString();
  file.close();
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  EXPECT_TRUE(file.readAll().contains("images = ['~/missing', '', 'trailing'] # preserve\ncustom = true"));
  WallpaperController restored(nullptr, config);
  restored.setDisplays({"DP-3", "eDP-1", "new"}, "DP-3");
  restored.reopen("DP-3");
  EXPECT_EQ(restored.currentPath(), wall);
  EXPECT_EQ(restored.currentImage(), restored.selectedImage());
  restored.setTarget(1);
  EXPECT_EQ(restored.currentPath(), QDir::homePath() + "/missing");
  restored.setTarget(2);
  EXPECT_EQ(restored.currentPath(), "trailing");
}

TEST(WallpaperControllerTest, PendingAndDisconnectedAssignmentsSurviveUntilSharedApply) {
  QTemporaryDir folder;
  const auto config = folder.filePath("shell.toml");
  WallpaperController controller(nullptr, config);
  controller.setDisplays({"eDP-1", "DP-3"}, "eDP-1");
  const auto laptop = image(folder.path(), "one.png");
  const auto external = image(folder.path(), "two.png");
  controller.setTarget(0);
  controller.select(laptop);
  controller.setTarget(1);
  controller.select(external);
  controller.setDisplays({"eDP-1"}, "eDP-1");
  EXPECT_EQ(controller.target(), -1);
  EXPECT_FALSE(controller.apply());
  controller.setDisplays({"DP-3", "eDP-1"}, "eDP-1");
  EXPECT_EQ(controller.target(), -1);
  controller.reopen("DP-3");
  EXPECT_EQ(controller.selectedPath(), external);
  controller.setDisplays({"eDP-1"}, "eDP-1");
  controller.setTarget(0);
  EXPECT_EQ(controller.selectedPath(), laptop);
  ASSERT_TRUE(controller.apply()) << controller.error().toStdString();
  const auto other = image(folder.path(), "three.png");
  controller.select(other);
  ASSERT_TRUE(controller.apply());
  controller.setDisplays({"eDP-1", "DP-3"}, "DP-3");
  controller.setTarget(1);
  EXPECT_EQ(controller.currentPath(), external);
  controller.setDisplays({"eDP-1"}, "eDP-1");
  controller.setTarget(0);
  controller.setAllDisplays(true);
  ASSERT_TRUE(controller.apply()) << controller.error().toStdString();
  controller.setDisplays({"DP-3", "eDP-1", "new"}, "DP-3");
  controller.setTarget(0);
  EXPECT_EQ(controller.currentPath(), other);
  controller.setTarget(2);
  EXPECT_EQ(controller.currentPath(), other);
  QFile file(config);
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  EXPECT_FALSE(file.readAll().contains("DP-3"));
}

TEST(WallpaperControllerTest, MappingConflictCanReloadOrKeepOnlyEditedConnectors) {
  QTemporaryDir folder;
  const auto config = folder.filePath("shell.toml");
  WallpaperController controller(nullptr, config);
  controller.setDisplays({"eDP-1", "DP-3"}, "eDP-1");
  controller.setTarget(0);
  const auto path = image(folder.path(), "one.png");
  controller.select(path);
  write(config, "[background]\nmonitor_images=[{connector='DP-3',path='offline'} # keep note\n]\n");
  EXPECT_FALSE(controller.apply());
  EXPECT_TRUE(controller.conflict());
  controller.resolve(true);
  ASSERT_TRUE(controller.apply()) << controller.error().toStdString();
  controller.setTarget(1);
  EXPECT_EQ(controller.currentPath(), "offline");
  QFile file(config);
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  EXPECT_TRUE(file.readAll().contains("# keep note"));
  controller.select(path);
  write(config, "[background]\nmonitor_images=[{connector='DP-3',path='other'}]\n");
  controller.reload();
  EXPECT_TRUE(controller.conflict());
  controller.resolve(false);
  EXPECT_EQ(controller.selectedPath(), "other");
  EXPECT_FALSE(controller.canApply());
}
TEST(WallpaperControllerTest, SavesOnlyWallpaperAndPreservesConcurrentUnrelatedEdits) {
  QTemporaryDir folder;
  const auto config = folder.filePath("shell.toml");
  write(config, "# keep comment\n[custom]\nvalue = 1\n");
  WallpaperController controller(nullptr, config);
  controller.select(image(folder.path(), "one.png"));
  ASSERT_TRUE(controller.canApply());
  write(config, "# keep comment\n[custom]\nvalue = 2\n");
  ASSERT_TRUE(controller.apply());
  QFile file(config);
  ASSERT_TRUE(file.open(QIODevice::ReadOnly));
  const auto bytes = file.readAll();
  EXPECT_TRUE(bytes.contains("# keep comment"));
  EXPECT_TRUE(bytes.contains("value = 2"));
  EXPECT_FALSE(controller.canApply());
}
TEST(WallpaperControllerTest, ExternalWallpaperConflictRetainsPendingUntilExplicitResolution) {
  QTemporaryDir folder;
  const auto config = folder.filePath("shell.toml");
  write(config, "[background]\nimages = []\n");
  WallpaperController controller(nullptr, config);
  const auto selected = image(folder.path(), "one.png");
  controller.select(selected);
  write(config, "[background]\nimages = [\"/external.png\"]\n");
  controller.reload();
  EXPECT_TRUE(controller.conflict());
  EXPECT_EQ(controller.selectedPath(), selected);
  EXPECT_FALSE(controller.apply());
  controller.resolve(true);
  EXPECT_FALSE(controller.conflict());
  EXPECT_TRUE(controller.apply());
  controller.select(image(folder.path(), "two.png"));
  controller.discard();
  EXPECT_EQ(controller.selectedPath(), selected);
  EXPECT_FALSE(controller.canApply());
}
TEST(WallpaperControllerTest, InvalidConfigurationAndMissingImagesDisableApply) {
  QTemporaryDir folder;
  const auto config = folder.filePath("shell.toml");
  write(config, "[background]\nimages = [\n");
  WallpaperController controller(nullptr, config);
  controller.select(image(folder.path(), "one.png"));
  EXPECT_FALSE(controller.canApply());
  EXPECT_FALSE(controller.apply());
  write(config, "[background]\nimages = []\n");
  controller.reload();
  controller.select(folder.filePath("missing.png"));
  EXPECT_FALSE(controller.canApply());
  EXPECT_FALSE(controller.apply());
}
TEST(WallpaperControllerTest, StorageFailureRetainsSelection) {
  QTemporaryDir folder;
  const auto config = folder.filePath("missing/shell.toml");
  WallpaperController controller(nullptr, config);
  const auto selected = image(folder.path(), "one.png");
  controller.select(selected);
  // A file prevents creation of the configuration's parent directory.
  write(folder.filePath("missing"), "blocked");
  EXPECT_FALSE(controller.apply());
  EXPECT_EQ(controller.selectedPath(), selected);
}
TEST(WallpaperModelTest, BrowsesConfiguredRootsAndPersistsFavorites) {
  QTemporaryDir folder;
  const auto child = folder.filePath("child");
  const auto unconfigured = folder.filePath("child/unconfigured");
  ASSERT_TRUE(QDir(folder.path()).mkpath(unconfigured));
  const auto parent_image = image(folder.path(), "parent.png");
  const auto child_image = image(child, "child.png");
  image(unconfigured, "excluded.png");
  write(folder.filePath("child/corrupt.png"), "not an image");
  ASSERT_TRUE(QFile::link(parent_image, folder.filePath("child/linked.png")));
  const auto settings = folder.filePath("picker.ini");
  const auto paths = [](const WallpaperFilter& proxy) {
    QStringList result;
    for (int row = 0; row < proxy.rowCount(); ++row) {
      result << proxy.data(proxy.index(row, 0), WallpaperModel::Path).toString();
    }
    return result;
  };
  const QStringList library{child_image, parent_image};
  {
    WallpaperModel model(nullptr, settings, {});
    WallpaperFilter proxy(&model);
    model.addFolder(QUrl::fromLocalFile(folder.path()));
    QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 5000);
    EXPECT_EQ(paths(proxy), QStringList{parent_image});

    model.addFolder(QUrl::fromLocalFile(child));
    QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 5000);
    EXPECT_EQ(paths(proxy), library);
    proxy.setCollection(folder.path());
    EXPECT_EQ(paths(proxy), QStringList{parent_image});
    proxy.setCollection(child);
    EXPECT_EQ(paths(proxy), library);

    WallpaperFilter favorites(&model);
    favorites.setCollection("favorites");
    proxy.setCollection({});
    EXPECT_EQ(favorites.rowCount(), 0);
    model.toggleFavorite(parent_image);
    EXPECT_EQ(paths(favorites), QStringList{parent_image});
    EXPECT_EQ(paths(proxy), library);
    model.toggleFavorite(parent_image);
    EXPECT_EQ(favorites.rowCount(), 0);
    EXPECT_EQ(paths(proxy), library);
    model.toggleFavorite(parent_image);
  }

  WallpaperModel restored(nullptr, settings, {});
  restored.refresh();
  QTRY_VERIFY_WITH_TIMEOUT(!restored.loading(), 5000);
  WallpaperFilter proxy(&restored);
  EXPECT_EQ(paths(proxy), library);
  proxy.setCollection("favorites");
  EXPECT_EQ(paths(proxy), QStringList{parent_image});
}
TEST(WallpaperModelTest, RefreshInvalidatesThumbnailAndRemovesDeletedImages) {
  QTemporaryDir folder;
  const auto path = image(folder.path(), "wall.png");
  WallpaperModel model(nullptr, folder.filePath("picker.ini"), {});
  WallpaperFilter proxy(&model);
  proxy.setCollection(folder.path());
  model.addFolder(QUrl::fromLocalFile(folder.path()));
  QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 5000);
  ASSERT_EQ(proxy.rowCount(), 1);
  const auto original = proxy.data(proxy.index(0, 0), WallpaperModel::Thumbnail);
  QFile file(path);
  ASSERT_TRUE(file.open(QIODevice::ReadWrite));
  ASSERT_TRUE(file.setFileTime(QDateTime::currentDateTime().addSecs(5), QFileDevice::FileModificationTime));
  file.close();
  QTRY_VERIFY_WITH_TIMEOUT(proxy.data(proxy.index(0, 0), WallpaperModel::Thumbnail) != original, 5000);
  ASSERT_TRUE(QFile::remove(path));
  QTRY_VERIFY_WITH_TIMEOUT(proxy.rowCount() == 0, 5000);
}

TEST(WallpaperModelTest, LatestRefreshDiscardsOlderScansAndSkipsDirectorySymlinks) {
  QTemporaryDir folder;
  ASSERT_TRUE(QDir(folder.path()).mkdir("source"));
  ASSERT_TRUE(QDir(folder.path()).mkdir("outside"));
  image(folder.filePath("source"), "one.png");
  image(folder.filePath("outside"), "excluded.png");
  ASSERT_TRUE(QFile::link(folder.filePath("outside"), folder.filePath("source/link")));
  WallpaperModel model(nullptr, folder.filePath("picker.ini"), {});
  QSignalSpy resets(&model, &QAbstractItemModel::modelReset);
  model.addFolder(QUrl::fromLocalFile(folder.filePath("source")));
  model.refresh();
  model.refresh();
  QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 5000);
  ASSERT_EQ(resets.count(), 1);
  ASSERT_EQ(model.rowCount(), 1);
  EXPECT_EQ(model.data(model.index(0), WallpaperModel::Title).toString(), QStringLiteral("one"));
}

TEST(WallpaperModelTest, MergesSystemRootsAndWatchesNestedChanges) {
  QTemporaryDir folder;
  const auto system = folder.filePath("usr/share/backgrounds/holonight");
  const auto local = folder.filePath("usr/local/share/backgrounds/holonight");
  WallpaperModel model(nullptr, folder.filePath("picker.ini"), {system, local});
  WallpaperFilter collection(&model);
  collection.setCollection(WallpaperModel::holonightCollection());
  model.refresh();
  QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 5000);
  EXPECT_TRUE(model.error().isEmpty());
  EXPECT_EQ(collection.rowCount(), 0);

  const auto nested = system + "/abstract";
  const auto local_nested = local + "/abstract/deep";
  ASSERT_TRUE(QDir().mkpath(nested));
  ASSERT_TRUE(QDir().mkpath(local_nested));
  const auto system_image = image(nested, "same.png");
  const auto local_image = image(local_nested, "same.png");
  const auto outside = folder.filePath("outside");
  ASSERT_TRUE(QDir().mkpath(outside));
  image(outside, "excluded.png");
  ASSERT_TRUE(QFile::link(outside, nested + "/linked-directory"));
  QTRY_COMPARE_WITH_TIMEOUT(collection.rowCount(), 2, 5000);

  auto pathAt = [](const WallpaperFilter& proxy, int row) {
    return proxy.data(proxy.index(row, 0), WallpaperModel::Path).toString();
  };
  EXPECT_EQ(pathAt(collection, 0), local_image);
  EXPECT_EQ(pathAt(collection, 1), system_image);
  model.addFolder(QUrl::fromLocalFile(local_nested));
  QTRY_VERIFY_WITH_TIMEOUT(!model.loading(), 5000);
  WallpaperFilter all(&model);
  EXPECT_EQ(all.rowCount(), 2);
  WallpaperFilter ordinary(&model);
  ordinary.setCollection(local_nested);
  ASSERT_EQ(ordinary.rowCount(), 1);
  EXPECT_EQ(pathAt(ordinary, 0), local_image);

  ASSERT_TRUE(QDir().mkpath(local_nested + "/new"));
  const auto new_image = image(local_nested + "/new", "new.png");
  QTRY_COMPARE_WITH_TIMEOUT(collection.rowCount(), 3, 5000);
  EXPECT_EQ(ordinary.rowCount(), 1);
  image(local_nested + "/new", "another.png");
  QTRY_COMPARE_WITH_TIMEOUT(collection.rowCount(), 4, 5000);
  ASSERT_TRUE(QFile::remove(new_image));
  QTRY_COMPARE_WITH_TIMEOUT(collection.rowCount(), 3, 5000);
  ASSERT_TRUE(QDir(local).removeRecursively());
  QTRY_COMPARE_WITH_TIMEOUT(collection.rowCount(), 1, 5000);
  EXPECT_EQ(pathAt(collection, 0), system_image);
}

TEST(WallpaperControllerTest, TargetMustBeReselectedAfterItBecomesUnavailable) {
  QTemporaryDir folder;
  WallpaperController controller(nullptr, folder.filePath("shell.toml"));
  controller.select(image(folder.path(), "one.png"));
  ASSERT_TRUE(controller.canApply());
  controller.setTarget(-1);
  EXPECT_FALSE(controller.canApply());
  controller.setTarget(0);
  EXPECT_TRUE(controller.canApply());
}
