#include "AudioControllerQml.h"
#include "AudioSession.h"

#include <QJsonDocument>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
#include <QTemporaryDir>
#include <QTest>

#include <gtest/gtest.h>
#include <holonight/config/store.h>

using namespace HoloNight::System;

namespace {
QQuickItem* findVisualItem(QQuickItem* root, const QString& name) {
  if (root->objectName() == name) {
    return root;
  }
  for (auto* child : root->childItems()) {
    if (auto* item = findVisualItem(child, name)) {
      return item;
    }
  }
  return nullptr;
}
}  // namespace

TEST(AudioPage, ResponsiveDevicesAndUnavailableJack) {
  qmlRegisterUncreatableType<AudioControllerQml>("HolonightSettings", 1, 0, "AudioController", "owned");
  qmlRegisterType<AudioSession>("HolonightSettings", 1, 0, "AudioSession");
  AudioControllerQml controller;
  auto& audio = controller.fixture();
  QTemporaryDir config;
  ASSERT_TRUE(config.isValid());
  const auto old = qgetenv("HOLONIGHT_APPEARANCE_FILE");
  const auto restore = qScopeGuard([&] {
    if (old.isNull()) {
      qunsetenv("HOLONIGHT_APPEARANCE_FILE");
    } else {
      qputenv("HOLONIGHT_APPEARANCE_FILE", old);
    }
  });
  const auto path = config.filePath("appearance.toml");
  qputenv("HOLONIGHT_APPEARANCE_FILE", path.toUtf8());
  auto theme = HoloNight::Config::defaults();
  ASSERT_TRUE(HoloNight::Config::writeAtomically(theme, path.toStdString()));
  QQmlEngine engine;
  QQmlComponent component(&engine);
  component.setData(R"(
import QtQuick
import HolonightSettings
import Holonight.Core
import "qml" as Settings
Window {
    required property AudioController audio
    visible: true
    width: 840
    height: 520
    function reloadTheme() { HoloniightPalette.reload() }
    property int revision: HoloniightPalette.revision
    Settings.AudioPage { objectName: "audio"; anchors.fill: parent; audioController: audio; initialTab: 1 }
}
)",
                    QUrl::fromLocalFile(TEST_SOURCE_DIR "/apps/settings/audio_fixture.qml"));
  std::unique_ptr<QObject> window(component.createWithInitialProperties({{"audio", QVariant::fromValue(&controller)}}));
  ASSERT_NE(window, nullptr) << qPrintable(component.errorString());
  auto* view = qobject_cast<QQuickWindow*>(window.get());
  ASSERT_TRUE(QTest::qWaitForWindowExposed(view));
  auto* tabs = window->findChild<QObject*>("audioTabs");
  ASSERT_NE(tabs, nullptr);
  EXPECT_EQ(tabs->property("currentIndex").toInt(), 1);
  tabs->setProperty("currentIndex", 0);
  auto* status = window->findChild<QObject*>("audioServiceStatus");
  ASSERT_NE(status, nullptr);
  EXPECT_EQ(status->property("rawText").toString(), "Audio service unavailable");
  audio.setAvailable(true);
  AudioDevice mic;
  mic.id = 12;
  mic.type = AudioDeviceType::Source;
  mic.display_name = QString(120, 'M');
  mic.is_default = true;
  mic.availability = 1;
  audio.onDeviceAdded(mic);
  auto* grid = window->findChild<QObject*>("audioDeviceGrid");
  ASSERT_NE(grid, nullptr);
  EXPECT_EQ(grid->property("columns").toInt(), 2);
  view->setWidth(440);
  ASSERT_TRUE(QTest::qWaitFor([&] { return grid->property("columns").toInt() == 1; }));
  auto* choice = findVisualItem(view->contentItem(), "audioDevice-12");
  ASSERT_NE(choice, nullptr);
  EXPECT_FALSE(choice->isEnabled());
  EXPECT_TRUE(choice->property("text").toString().contains("Default"));
  mic.availability = 2;
  audio.onDeviceChanged(mic);
  EXPECT_TRUE(choice->isEnabled());
  choice->forceActiveFocus(Qt::TabFocusReason);
  EXPECT_TRUE(choice->hasActiveFocus());
  const int revision = window->property("revision").toInt();
  theme.theme.scheme = "holonight-light";
  ASSERT_TRUE(HoloNight::Config::writeAtomically(theme, path.toStdString()));
  ASSERT_TRUE(QMetaObject::invokeMethod(window.get(), "reloadTheme"));
  QCoreApplication::processEvents();
  EXPECT_GT(window->property("revision").toInt(), revision);
  EXPECT_TRUE(choice->hasActiveFocus());
  EXPECT_TRUE(choice->property("text").toString().contains(mic.display_name));
  auto* session = window->findChild<AudioSession*>();
  ASSERT_NE(session, nullptr);
  EXPECT_FALSE(session->running());
  AudioStream route;
  route.type = AudioStreamType::SourceOutput;
  route.application = "Teams";
  route.device = 12;
  audio.onStreamAdded(route);
  tabs->setProperty("currentIndex", 1);
  QCoreApplication::processEvents();
  EXPECT_EQ(controller.routes().size(), 1);
  auto* routeLabel = findVisualItem(view->contentItem(), "audioRoute-0");
  ASSERT_NE(routeLabel, nullptr);
  EXPECT_TRUE(routeLabel->property("rawText").toString().contains(mic.display_name));
  AudioDevice laptop = mic;
  laptop.id = 13;
  laptop.is_default = false;
  laptop.display_name = "Laptop microphone";
  audio.onDeviceAdded(laptop);
  route.device = laptop.id;
  audio.onStreamChanged(route);
  EXPECT_TRUE(routeLabel->property("rawText").toString().contains("Laptop microphone"));
  EXPECT_TRUE(routeLabel->property("rawText").toString().contains("Different from default"));
  auto* page = window->findChild<QObject*>("audio");
  ASSERT_NE(page, nullptr);
  QVariant issue;
  QVariantMap card{
      {"id", 44},
      {"active", "output"},
      {
          "profiles",
          QVariantList{
              QVariantMap{{"name", "output"}, {"outputs", 1}, {"inputs", 0}},
              QVariantMap{{"name", "duplex"}, {"outputs", 1}, {"inputs", 1}},
          },
      },
  };
  ASSERT_TRUE(QMetaObject::invokeMethod(page, "issue", Q_RETURN_ARG(QVariant, issue), Q_ARG(QVariant, card)));
  EXPECT_EQ(issue.toString(), "Playback-only profile");
  card["active"] = "duplex";
  ASSERT_TRUE(QMetaObject::invokeMethod(page, "issue", Q_RETURN_ARG(QVariant, issue), Q_ARG(QVariant, card)));
  EXPECT_EQ(issue.toString(), "Capture endpoint missing from active profile");
  tabs->setProperty("currentIndex", 2);
  EXPECT_FALSE(session->running());
}

TEST(AudioPage, ExportExcludesPrivateFieldsAndUsesLocalAliases) {
  AudioSession session;
  QVariantMap card{{"id", 77}, {"name", "private-path"}, {"serial", "private-serial"}, {"model", "Headset"}};
  QVariantMap route{
      {"applicationKey", "private-app"},         {"name", "private-title"}, {"processBinary", "private-binary"},
      {"endpoint", QVariantMap{{"cardId", 77}}}, {"recording", true},
  };
  const auto json = session.preview({card}, {}, {route});
  EXPECT_FALSE(json.contains("private"));
  EXPECT_TRUE(json.contains("app-1"));
  EXPECT_TRUE(json.contains("card-1"));
  EXPECT_TRUE(QJsonDocument::fromJson(json.toUtf8()).isObject());
}

TEST(AudioPage, LogitechConflictRequiresActiveVerifiedPathAndEveryChannel) {
  QVariantMap profile{{"name", "duplex"}, {"inputs", 1}, {"outputs", 1}};
  QVariantMap card{{"id", 4}, {"active", "duplex"}, {"profiles", QVariantList{profile}}};
  QVariantMap sink{{"cardId", 4}, {"portName", "analog-output"}, {"selectable", true}, {"volume", 100}};
  QVariantMap control{
      {"name", "PCM Playback Switch"},
      {"index", 0},
      {"switch", true},
      {"channels", QVariantList{true, true}},
  };
  QVariantMap evidence{
      {"cardId", 4},
      {"logitech", true},
      {"controls", QVariantList{control}},
      {"warning", "sticky mixer values"},
  };
  EXPECT_TRUE(AudioSession::conflict(card, sink, evidence).isEmpty());
  control["channels"] = QVariantList{true, false};
  evidence["controls"] = QVariantList{control};
  EXPECT_EQ(AudioSession::conflict(card, sink, evidence), control);
  sink["muted"] = true;
  EXPECT_TRUE(AudioSession::conflict(card, sink, evidence).isEmpty());
  sink["muted"] = false;
  sink["portName"] = "iec958-stereo-output";
  EXPECT_TRUE(AudioSession::conflict(card, sink, evidence).isEmpty());
  sink["portName"] = "analog-output";
  evidence["logitech"] = false;
  EXPECT_TRUE(AudioSession::conflict(card, sink, evidence).isEmpty());
  evidence["logitech"] = true;
  evidence["controls"] = QVariantList{control, control};
  EXPECT_TRUE(AudioSession::conflict(card, sink, evidence).isEmpty());
}

TEST(AudioPage, TestCancellationClearsCurrentResult) {
  AudioSession session;
  QVariantMap device{{"input", true}, {"name", "missing-fixture-source"}, {"sampleRate", 48000}, {"deviceId", 999}};
  device["muted"] = true;
  session.start(device, 0);
  EXPECT_EQ(session.result()["status"], "muted");
  EXPECT_FALSE(session.running());
  device["muted"] = false;
  session.start(device, 0);
  session.cancel();
  EXPECT_FALSE(session.running());
  EXPECT_NE(session.result()["status"], "measured");
}
