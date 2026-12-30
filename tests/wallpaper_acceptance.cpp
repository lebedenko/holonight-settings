// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
#include "PortalFolderChooser.h"
#include "SettingsApplication.h"
#include "WallpaperController.h"
#include "WallpaperModel.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDir>
#include <QFile>
#include <QImage>
#include <QMetaEnum>
#include <QProcess>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QTest>
#include <QTextStream>
#include <QTimer>

#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}
QQuickWindow* find(const QString& title) {
  for (auto* window : QGuiApplication::topLevelWindows()) {
    if (window->title() == title) {
      return qobject_cast<QQuickWindow*>(window);
    }
  }
  return nullptr;
}
QQuickItem* findItem(QQuickItem* parent, const QString& name) {
  if (parent->objectName() == name) {
    return parent;
  }
  for (auto* child : parent->childItems()) {
    if (auto* item = findItem(child, name)) {
      return item;
    }
  }
  return nullptr;
}
void verifyIcon(QQuickWindow* window, const QString& key, const QString& name) {
  const auto delegate_name = QStringLiteral("navDelegate-") + key;
  const auto resource = QStringLiteral("/HolonightSettings/wallpaper-navigation/") + name + QStringLiteral(".svg");
  require(QFile::exists(':' + resource), "Missing bundled navigation icon");
  require(QTest::qWaitFor([&] {
            const auto* delegate = findItem(window->contentItem(), delegate_name);
            const auto* icon = delegate ? delegate->property("leadingItem").value<QQuickItem*>() : nullptr;
            return icon && icon->property("source").toUrl() == QUrl(QStringLiteral("qrc:") + resource) &&
                   !delegate->property("currentItemSelects").toBool() &&
                   icon->property("resolvedColor") == delegate->property("contentForeground");
          }),
          qPrintable(QStringLiteral("Missing navigation icon %1 for %2").arg(name, key)));
}
void activate(const QString& action, const QVariantList& parameters = {}) {
  auto message = QDBusMessage::createMethodCall("org.holonight.Settings", "/org/holonight/Settings",
                                                "org.freedesktop.Application", "ActivateAction");
  message << action << parameters << QVariantMap{};
  const auto reply = QDBusConnection::sessionBus().call(message, QDBus::BlockWithGui, 3000);
  require(reply.type() == QDBusMessage::ReplyMessage, "Activation failed");
}
void verifyServiceStartup() try {
  require(QGuiApplication::topLevelWindows().isEmpty(), "Service startup created a window before activation");

  QProcess duplicate;
  QSignalSpy completed(&duplicate, &QProcess::finished);
  duplicate.start(QCoreApplication::applicationDirPath() + "/holonight-settings", {"--dbus-activated"});
  require(completed.wait(5000), "Duplicate service startup timed out");
  require(duplicate.exitStatus() == QProcess::NormalExit && duplicate.exitCode() == 0,
          "Duplicate service startup failed");
  require(QGuiApplication::topLevelWindows().isEmpty(), "Duplicate service startup forwarded an activation");

  QQuickWindow* window = nullptr;
  if (QCoreApplication::arguments().contains("--settings-action")) {
    activate("audio-applications");
    window = find("HoloNight Settings");
    require(window != nullptr && window->property("currentPage").toString() == QStringLiteral("audio"),
            "Cold Settings action did not open the audio page");
    const auto tab = [&] {
      auto* tabs = findItem(window->contentItem(), "audioTabs");
      return tabs ? tabs->property("currentIndex").toInt() : -1;
    };
    require(QTest::qWaitFor([&] { return tab() == 1; }), "Cold audio action did not select Applications");
    activate("audio");
    require(QTest::qWaitFor([&] { return tab() == 0; }), "Audio gear did not select Devices");
    activate("audio-applications");
    require(QTest::qWaitFor([&] { return tab() == 1; }), "Open audio page did not switch tabs");
    activate("appearance");
    activate("audio-applications");
    require(QTest::qWaitFor([&] { return window->property("currentPage").toString() == "audio" && tab() == 1; }),
            "Transition lost the requested audio tab");
  } else {
    activate("wallpaper", {QStringLiteral("disconnected-test-output")});
    window = find("HoloNight Wallpaper");
    require(window != nullptr, "Cold wallpaper action did not open the picker");
    const auto* controller = window->property("controller").value<WallpaperController*>();
    require(controller != nullptr && controller->target() == -1,
            "Wallpaper action did not pass the connector to the picker");
  }
  require(window->isVisible(), "Cold action did not show the requested window");
  // Settings also owns a hidden transient dialog for display confirmation.
  for (auto* other : QGuiApplication::topLevelWindows()) {
    if (other != window) {
      require(!other->isVisible() && other->transientParent() == window, "Cold action created an unexpected window");
    }
  }
  require(QTest::qWaitForWindowActive(window), "The activated window did not receive keyboard focus");
  require(window->close(), "Closing the activated window failed");
  QTextStream(stdout) << "WALLPAPER_ACCEPTANCE_OK\n";
} catch (const std::exception& exception) {
  QTextStream(stderr) << exception.what() << '\n';
  QCoreApplication::exit(1);
}
QString verifyCollectionNavigation(QQuickWindow* wallpaper, WallpaperModel* browser, WallpaperFilter* filter,
                                   const QTemporaryDir& images) {
  const auto legacy = QDir(qEnvironmentVariable("XDG_DATA_HOME")).absoluteFilePath("wallpapers/holonight");
  const auto other_legacy = QDir(qEnvironmentVariable("XDG_DATA_DIRS")).absoluteFilePath("wallpapers/holonight");
  QImage image(640, 360, QImage::Format_RGB32);
  image.fill(Qt::darkCyan);
  const auto added_pictures = images.filePath("Pictures");
  const auto added_holonight = images.filePath("wallpapers/holonight");
  require(QDir().mkpath(added_pictures) && QDir().mkpath(added_holonight), "Cannot create folder fixtures");
  const auto path =
      added_pictures + QStringLiteral("/A very long wallpaper title that must fit beside the favorite button ?#.png");
  require(image.save(path), "Cannot save fixture");
  require(QDir().mkpath(legacy + "/nested"), "Cannot create nested legacy fixture");
  const auto legacy_image = legacy + "/legacy.png";
  const auto other_image = other_legacy + "/other.png";
  const auto excluded = legacy + "/nested/excluded.png";
  require(image.save(legacy_image) && image.save(other_image) && image.save(excluded), "Cannot save legacy fixtures");
  auto* chooser = wallpaper->findChild<PortalFolderChooser*>(QStringLiteral("wallpaperFolderChooser"));
  require(chooser != nullptr, "Missing portal folder chooser");
  chooser->folderSelected(QUrl::fromLocalFile(added_pictures));
  chooser->folderSelected(QUrl::fromLocalFile(added_holonight));
  require(QTest::qWaitFor([&] { return !browser->loading(); }), "Wallpaper scan timed out");
  require(filter != nullptr, "Missing wallpaper filter");
  auto* navigation = wallpaper->findChild<QObject*>(QStringLiteral("wallpaperNavigation"));
  require(navigation != nullptr, "Missing shared navigation panel");
  verifyIcon(wallpaper, {}, "gallery");
  verifyIcon(wallpaper, "favorites", "heart");
  require(!navigation->property("searchEnabled").toBool(), "Wallpaper must keep its collection navigation");
  require(!navigation->property("headerVisible").toBool() && navigation->property("sectionIndex").toInt() == 3,
          "Incorrect wallpaper navigation layout");
  verifyIcon(wallpaper, WallpaperModel::holonightCollection(), "landscape");
  verifyIcon(wallpaper, legacy, "landscape");
  verifyIcon(wallpaper, other_legacy, "landscape");
  const auto verifyLabel = [wallpaper](const QString& key, const QString& title) {
    const auto* delegate = findItem(wallpaper->contentItem(), QStringLiteral("navDelegate-") + key);
    require(delegate && delegate->property("title").toString() == title, "Incorrect wallpaper collection label");
  };
  verifyLabel(WallpaperModel::holonightCollection(), "HoloNight");
  verifyLabel(legacy, "HoloNight (legacy)");
  verifyLabel(other_legacy, "HoloNight (legacy)");
  require(browser->folderKind(legacy) == WallpaperModel::FolderKind::HolonightLegacy,
          "XDG source was not classified as legacy");
  const auto paths = [&] {
    QStringList result;
    for (int row = 0; row < filter->rowCount(); ++row) {
      result << filter->data(filter->index(row, 0), WallpaperModel::Path).toString();
    }
    return result;
  };
  const auto all = paths();
  require(all.contains(legacy_image) && all.contains(other_image) && !all.contains(excluded),
          "All Wallpapers did not include exactly the top-level legacy images");
  filter->setCollection(legacy);
  require(paths() == QStringList{legacy_image}, "Legacy entry did not isolate its top-level images");
  filter->setCollection(other_legacy);
  require(paths() == QStringList{other_image}, "Second legacy entry did not isolate its images");
  verifyIcon(wallpaper, QStandardPaths::writableLocation(QStandardPaths::PicturesLocation), "pictures");
  verifyIcon(wallpaper, added_pictures, "folder");
  verifyIcon(wallpaper, added_holonight, "folder");
  verifyIcon(wallpaper, "add-folder", "folder-add");
  require(QMetaObject::invokeMethod(navigation, "pageRequested", Q_ARG(QString, QStringLiteral("favorites"))),
          "Cannot select favorites through the navigation menu");
  require(filter->collection() == QStringLiteral("favorites"), "Navigation did not select favorites");
  require(QTest::qWaitFor([&] { return findItem(wallpaper->contentItem(), "wallpaperEmpty")->isVisible(); }),
          "Empty Favorites did not show an explanation");
  require(QMetaObject::invokeMethod(navigation, "pageRequested", Q_ARG(QString, added_pictures)),
          "Cannot select folder through the navigation menu");
  require(filter->collection() == added_pictures, "Navigation did not select the folder");
  return path;
}
}  // namespace
int main(int argc, char** argv) {
  SettingsApplication app(argc, argv);
  if (!app.shouldRun()) {
    return app.startupExitCode();
  }
  if (QCoreApplication::arguments().contains("--dbus-activated")) {
    QTimer::singleShot(300, &app, verifyServiceStartup);
    return QGuiApplication::exec();
  }
  QTimer::singleShot(300, &app, [&app] {
    try {
      const bool cold = SettingsApplication::arguments().contains("--wallpaper");
      auto* wallpaper = find("HoloNight Wallpaper");
      require(cold ? wallpaper != nullptr && find("HoloNight Settings") == nullptr : wallpaper == nullptr,
              "Startup created the wrong windows");
      QProcess secondary;
      QSignalSpy completed(&secondary, &QProcess::finished);
      secondary.start(QCoreApplication::applicationDirPath() + "/holonight-settings", {QStringLiteral("--wallpaper")});
      require(completed.wait(5000), "Secondary wallpaper startup timed out");
      require(secondary.exitStatus() == QProcess::NormalExit && secondary.exitCode() == 0, "Secondary startup failed");
      wallpaper = find("HoloNight Wallpaper");
      require(wallpaper != nullptr, "Missing wallpaper window");
      require(wallpaper->minimumWidth() == 960 && wallpaper->minimumHeight() == 640, "Incorrect minimum size");
      auto* controller = wallpaper->property("controller").value<WallpaperController*>();
      auto* browser = wallpaper->property("browser").value<WallpaperModel*>();
      require(controller && browser, "Missing picker models");
      QTemporaryDir images;
      auto* filter = wallpaper->property("wallpapers").value<WallpaperFilter*>();
      const auto path = verifyCollectionNavigation(wallpaper, browser, filter, images);
      auto* preview = wallpaper->findChild<QObject*>(QStringLiteral("wallpaperPreviewImage"));
      require(preview != nullptr, "Missing wallpaper preview");
      const auto fill_mode = preview->metaObject()->enumerator(preview->metaObject()->indexOfEnumerator("FillMode"));
      require(preview->property("fillMode").toInt() == fill_mode.keyToValue("PreserveAspectFit"),
              "Preview crops the image");
      const auto item = [wallpaper](const QString& name) {
        auto* result = findItem(wallpaper->contentItem(), name);
        require(result != nullptr, qPrintable("Missing " + name));
        return result;
      };
      const auto click = [&](const QString& name) {
        auto* button = item(name);
        QTest::mouseClick(wallpaper, Qt::LeftButton, Qt::NoModifier,
                          button->mapToScene(button->boundingRect().center()).toPoint());
      };
      auto* grid = item("wallpaperGrid");
      require(
          QTest::qWaitFor([&] { return grid->property("count").toInt() == 1 && findItem(grid, "wallpaperCrop-0"); }),
          "Missing gallery image");
      require(grid->property("columns").toInt() == 3, "Expected three gallery columns");
      require(item("wallpaperCrop-0")->property("fillMode").toInt() == fill_mode.keyToValue("PreserveAspectCrop"),
              "Thumbnail does not fill the tile");
      controller->select({});
      require(item("wallpaperError")->isVisible() && !item("wallpaperApply")->isEnabled(),
              "Unreadable selection did not show an error and disable Apply");
      grid->forceActiveFocus();
      QTest::keyClick(wallpaper, Qt::Key_Return);
      require(controller->selectedPath() == path && item("wallpaperCheck-0")->isVisible(),
              "Keyboard selection did not mark the wallpaper");
      auto* favorite = item("wallpaperFavorite");
      const auto original = favorite->property("text");
      click("wallpaperFavorite");
      require(browser->details(path).value("favorite").toBool() && favorite->property("text") != original,
              "Favorite button did not reflect selection");
      click("wallpaperFavorite");
      require(!browser->details(path).value("favorite").toBool(), "Favorite was not removed");
      const bool all_displays = controller->allDisplays();
      click("wallpaperAllDisplays");
      require(controller->allDisplays() != all_displays, "Display switch did not update targeting");
      click("wallpaperAllDisplays");
      activate("wallpaper");
      require(controller->selectedPath() == path, "Repeated activation reset the pending image");
      activate("appearance");
      auto* settings = find("HoloNight Settings");
      require(settings && settings->isVisible() && wallpaper->isVisible(), "Both windows must remain visible");
      QTest::qWait(200);
      const auto capture = qEnvironmentVariable("WALLPAPER_CAPTURE_DIR");
      if (!capture.isEmpty()) {
        filter->setCollection({});
        QTest::qWait(750);
        require(wallpaper->grabWindow().save(capture + "/wallpaper-default.png"), "Cannot capture default window");
      }
      wallpaper->resize(960, 640);
      require(QTest::qWaitFor([&] { return grid->property("columns").toInt() == 2; }),
              "Gallery did not adapt to minimum size");
      if (!capture.isEmpty()) {
        QTest::qWait(500);
        require(wallpaper->grabWindow().save(capture + "/wallpaper-minimum.png"), "Cannot capture minimum window");
      }
      click("wallpaperClose");
      require(!wallpaper->isVisible(), "Close button did not dismiss picker");
      require(settings->isVisible(), "Closing picker closed Settings");
      require(!controller->canApply(), "Closing picker kept unapplied changes");
      auto* thumbnail = settings->findChild<QQuickItem*>(QStringLiteral("wallpaperThumbnail"));
      require(thumbnail && thumbnail->isVisible(), "Missing wallpaper thumbnail");
      const auto center = thumbnail->mapToScene(thumbnail->boundingRect().center()).toPoint();
      QTest::mouseClick(settings, Qt::LeftButton, Qt::NoModifier, center);
      require(wallpaper->isVisible(), "Clicking the wallpaper thumbnail did not reopen the picker");
      wallpaper->close();

      settings->requestActivate();
      require(QTest::qWaitForWindowActive(settings), "Settings did not receive keyboard focus");
      settings->contentItem()->forceActiveFocus();
      for (int step = 0; step < 20 && !thumbnail->hasActiveFocus(); ++step) {
        QTest::keyClick(settings, Qt::Key_Tab);
      }
      require(thumbnail->hasActiveFocus(), "Tab did not focus the wallpaper thumbnail");
      QTest::keyClick(settings, Qt::Key_Space);
      require(wallpaper->isVisible(), "Space on the wallpaper thumbnail did not reopen the picker");

      controller->select(path);
      click("wallpaperApply");
      require(!controller->canApply(), "Apply button left pending changes");
      require(QTest::qWaitFor([&] {
                const auto frame = settings->grabWindow();
                const auto pixel = center * frame.devicePixelRatio();
                return frame.rect().contains(pixel) && frame.pixelColor(pixel) == QColor(Qt::darkCyan);
              }),
              "Applied wallpaper did not render in the Appearance thumbnail");

      settings->close();
      require(wallpaper->isVisible(), "Closing Settings closed picker");
      activate("audio");
      require(settings->isVisible(), "Settings did not reopen");
      require(settings->property("currentPage").toString() == QStringLiteral("audio"),
              "Activation did not select the requested page");
      QSignalSpy last(&app, &QGuiApplication::lastWindowClosed);
      settings->close();
      wallpaper->close();
      require(last.count() == 1, "Last window close did not request process exit");
      QTextStream(stdout) << "WALLPAPER_ACCEPTANCE_OK\n";
      SettingsApplication::exit(0);
    } catch (const std::exception& exception) {
      QTextStream(stderr) << exception.what() << '\n';
      SettingsApplication::exit(1);
    }
  });
  return QGuiApplication::exec();
}
