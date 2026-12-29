#include "BluetoothControllerQml.h"

#include <QQmlComponent>
#include <QQmlEngine>
#include <QQuickItem>
#include <QQuickWindow>
#include <QSignalSpy>
#include <QTest>

#include <gtest/gtest.h>
using namespace HoloNight::System;
namespace {
class BluetoothFake : public BluetoothBackend {
 public:
  QList<BluetoothAdapter> adapters{
      {.id = "off", .address = "AA", .alias = "Off"},
      {.id = "on", .address = "BB", .alias = "On", .powered = true},
  };
  QList<BluetoothDevice> devices{{.id = "keyboard", .adapterId = "on", .alias = "Keyboard"}};
  QList<BluetoothResult> calls;
  void start() override { publish(); }
  void stop() override {}
  void execute(const QString& requestId, BluetoothOperation operation, const QString& target,
               const QVariant& /*value*/) override {
    calls.append(
        {.requestId = requestId, .targetId = target, .operation = operation, .errorName = {}, .errorMessage = {}});
  }
  void respond(const QString& requestId, bool /*accept*/, const QString& /*input*/) override {
    emit agentCanceled(requestId);
  }
  void requestDefaultAgent() override {}
  void publish() { emit snapshotChanged(adapters, devices, true); }
  void complete(bool success = true) {
    auto result = calls.last();
    if (!success) {
      result.errorName = "org.bluez.Error.Failed";
      result.errorMessage = "Test failure";
    }
    emit operationFinished(result);
  }
};
}  // namespace
TEST(BluetoothPresentation, SelectsPoweredAdapterAndRetainsExplicitChoice) {
  BluetoothFake backend;
  BluetoothControllerQml adapter(&backend, nullptr);
  // Synchronous injected snapshots are already present when the adapter is constructed.
  EXPECT_EQ(adapter.selectedId(), "on");
  adapter.selectAdapter("off");
  backend.publish();
  EXPECT_EQ(adapter.selectedId(), "off");
  backend.adapters.removeFirst();
  backend.publish();
  EXPECT_EQ(adapter.selectedId(), "on");
}
TEST(BluetoothPresentation, ExplicitPairingTrustsThenConnects) {
  BluetoothFake backend;
  BluetoothControllerQml adapter(&backend, nullptr);
  adapter.action("keyboard", "pair");
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 1; }));
  EXPECT_EQ(backend.calls.last().operation, BluetoothOperation::Pair);
  backend.complete();
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 2; }));
  EXPECT_EQ(backend.calls.last().operation, BluetoothOperation::Trust);
  backend.complete();
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 3; }));
  EXPECT_EQ(backend.calls.last().operation, BluetoothOperation::Connect);
}
TEST(BluetoothPresentation, TrustFailurePreservesPairingAndReportsPartialFailure) {
  BluetoothFake backend;
  BluetoothControllerQml adapter(&backend, nullptr);
  adapter.action("keyboard", "pair");
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 1; }));
  backend.devices.first().paired = true;
  backend.publish();
  backend.complete();
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 2; }));
  backend.complete(false);
  EXPECT_FALSE(adapter.errorMessage().isEmpty());
  EXPECT_TRUE(adapter.devices().first().toMap().value("paired").toBool());
  EXPECT_EQ(backend.calls.size(), 2);
}
TEST(BluetoothPresentation, ScanOwnershipFollowsSelectionAndVisibility) {
  BluetoothFake backend;
  BluetoothControllerQml adapter(&backend, nullptr);
  adapter.setActive(true);
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 1; }));
  EXPECT_EQ(backend.calls.last().operation, BluetoothOperation::StartDiscovery);
  backend.complete();
  adapter.scan(false);
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 2; }));
  EXPECT_EQ(backend.calls.last().operation, BluetoothOperation::StopDiscovery);
  backend.complete();
  backend.publish();
  EXPECT_FALSE(adapter.scanning());
  adapter.setActive(false);
  adapter.setActive(true);
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 3; }));
  backend.complete();
  adapter.setActive(false);
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 4; }));
  EXPECT_EQ(backend.calls.last().operation, BluetoothOperation::StopDiscovery);
}
TEST(BluetoothPresentation, DismissalCancelsPairingAndNeverTrustsIncomingAuthorization) {
  BluetoothFake backend;
  BluetoothControllerQml adapter(&backend, nullptr);
  adapter.setActive(true);
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 1; }));
  backend.complete();
  adapter.scan(false);
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 2; }));
  backend.complete();
  backend.calls.clear();
  emit backend.agentRequested({
      .requestId = "incoming",
      .deviceId = "keyboard",
      .interaction = BluetoothInteraction::PairingAuthorization,
      .code = {},
      .serviceUuid = {},
      .entered = 0,
  });
  adapter.respond(true);
  EXPECT_TRUE(backend.calls.isEmpty());
  adapter.action("keyboard", "pair");
  ASSERT_TRUE(QTest::qWaitFor([&] { return !backend.calls.isEmpty(); }));
  adapter.setActive(false);
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 2; }));
  EXPECT_EQ(backend.calls.last().operation, BluetoothOperation::CancelPairing);
  emit backend.operationFinished(backend.calls.first());
  EXPECT_EQ(backend.calls.size(), 2);
}

TEST(BluetoothSettingsUi, DeviceDetailsPendingControlsAndPairingDialog) {
  qmlRegisterUncreatableType<BluetoothControllerQml>("HolonightSettings", 1, 0, "BluetoothController", "Test-owned");
  BluetoothFake backend;
  BluetoothControllerQml adapter(&backend, nullptr);
  QQmlEngine engine;
  QQmlComponent component(&engine,
                          QUrl::fromLocalFile(QStringLiteral(TEST_SOURCE_DIR "/apps/settings/qml/BluetoothPage.qml")));
  ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
  std::unique_ptr<QObject> page(
      component.createWithInitialProperties({{"bluetoothController", QVariant::fromValue(&adapter)}}));
  ASSERT_NE(page, nullptr) << component.errorString().toStdString();
  QQuickWindow window;
  window.resize(960, 700);
  auto* item = qobject_cast<QQuickItem*>(page.get());
  ASSERT_NE(item, nullptr);
  item->setParentItem(window.contentItem());
  item->setSize(QSizeF(960, 700));
  window.show();
  ASSERT_TRUE(QTest::qWaitForWindowExposed(&window));
  page->setProperty("selectedDeviceId", "keyboard");
  auto* action = page->findChild<QObject*>("bluetoothDeviceAction");
  ASSERT_NE(action, nullptr);
  EXPECT_EQ(action->property("text").toString(), "Pair");
  adapter.action("keyboard", "pair");
  ASSERT_TRUE(QTest::qWaitFor([&] { return !action->property("enabled").toBool(); }));
  emit backend.agentRequested({
      .requestId = "prompt",
      .deviceId = "keyboard",
      .interaction = BluetoothInteraction::Confirmation,
      .code = "000042",
      .serviceUuid = {},
      .entered = 0,
  });
  auto* accept = page->findChild<QObject*>("bluetoothPairingAccept");
  ASSERT_NE(accept, nullptr);
  EXPECT_TRUE(accept->property("visible").toBool());
  adapter.cancelPairing();
  EXPECT_TRUE(adapter.interaction().isEmpty());
}

TEST(BluetoothPresentation, CancelingIncomingKeyboardDisplayCancelsBlueZPairing) {
  BluetoothFake backend;
  BluetoothControllerQml adapter(&backend, nullptr);
  emit backend.agentRequested({
      .requestId = "display",
      .deviceId = "keyboard",
      .interaction = BluetoothInteraction::PasskeyDisplay,
      .code = "000042",
      .serviceUuid = {},
      .entered = 0,
  });
  adapter.cancelPairing();
  ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == 1; }));
  EXPECT_EQ(backend.calls.last().operation, BluetoothOperation::CancelPairing);
  EXPECT_TRUE(adapter.interaction().isEmpty());
}

TEST(BluetoothSettingsUi, SelectionTracksIdentityAndFallsBackToSavedDevices) {
  qmlRegisterUncreatableType<BluetoothControllerQml>("HolonightSettings", 1, 0, "BluetoothController", "Test-owned");
  BluetoothFake backend;
  backend.devices = {
      {
          .id = "keyboard",
          .adapterId = "on",
          .alias = "Keychron K8 Pro",
          .icon = "input-keyboard",
          .paired = true,
          .battery = 81,
      },
      {
          .id = "headset",
          .adapterId = "on",
          .address = "AC:12:34:56:78:9A",
          .addressType = "public",
          .alias = "Sony WH-1000XM5",
          .icon = "audio-headphones",
          .paired = true,
          .trusted = true,
          .connected = true,
          .battery = 72,
          .uuids = {"0000110b-0000-1000-8000-00805f9b34fb"},
      },
      {.id = "mouse", .adapterId = "on", .alias = "MX Master 3S", .icon = "input-mouse", .paired = true},
      {.id = "pad", .adapterId = "on", .alias = "8BitDo Pro 2", .icon = "input-gaming", .paired = true},
      {.id = "phone", .adapterId = "on", .alias = "Andrii's Phone", .icon = "phone", .paired = true},
      {.id = "buds", .adapterId = "on", .alias = "Pixel Buds", .icon = "audio-headset", .rssi = -61},
      {.id = "tablet", .adapterId = "on", .alias = "Galaxy Tab S9", .icon = "tablet", .rssi = -72},
      {.id = "other", .adapterId = "on", .alias = "Unknown Device"},
  };
  BluetoothControllerQml adapter(&backend, nullptr);
  QQmlEngine engine;
  QQmlComponent component(&engine,
                          QUrl::fromLocalFile(QStringLiteral(TEST_SOURCE_DIR "/apps/settings/qml/BluetoothPage.qml")));
  ASSERT_TRUE(component.isReady()) << component.errorString().toStdString();
  QQuickWindow window;
  std::unique_ptr<QObject> page(
      component.createWithInitialProperties({{"bluetoothController", QVariant::fromValue(&adapter)}}));
  auto* item = qobject_cast<QQuickItem*>(page.get());
  ASSERT_NE(item, nullptr);
  item->setParentItem(window.contentItem());
  window.resize(956, 800);
  item->setSize(window.size());
  window.show();
  ASSERT_TRUE(QTest::qWaitForWindowExposed(&window));
  const auto selection = [&] { return item->property("selectedDeviceId").toString(); };
  EXPECT_EQ(selection(), "headset");
  const auto control = [&](const char* name) { return item->findChild<QQuickItem*>(name); };
  const auto verify_layout = [&] {
    auto* power = control("bluetoothPower");
    ASSERT_NE(power, nullptr);
    ASSERT_TRUE(QTest::qWaitFor([&] {
      const auto bounds = power->mapRectToScene(power->boundingRect());
      return !bounds.isEmpty() && item->boundingRect().contains(bounds);
    }));
  };
  verify_layout();
  const auto find_item = [](auto&& self, QQuickItem* parent, const QString& name) -> QQuickItem* {
    if (parent->objectName() == name) {
      return parent;
    }
    for (auto* child : parent->childItems()) {
      if (auto* found = self(self, child, name)) {
        return found;
      }
    }
    return nullptr;
  };
  auto* selected = find_item(find_item, item, "bluetoothRow-headset");
  auto* candidate = find_item(find_item, item, "bluetoothRow-mouse");
  ASSERT_NE(selected, nullptr);
  ASSERT_NE(candidate, nullptr);
  candidate->forceActiveFocus(Qt::TabFocusReason);
  EXPECT_TRUE(selected->property("selected").toBool());
  EXPECT_FALSE(candidate->property("selected").toBool());
  EXPECT_EQ(selection(), "headset");
  const auto foreground = selected->property("contentForeground");
  ASSERT_TRUE(foreground.isValid());
  EXPECT_EQ(selected->property("secondaryForeground"), foreground);
  EXPECT_EQ(selected->property("mutedForeground"), foreground);
  QStringList labels;
  for (auto* child : selected->findChildren<QQuickItem*>()) {
    const auto text = child->property("rawText").toString();
    if (child->isVisible() && !text.isEmpty()) {
      labels.append(text);
      EXPECT_EQ(child->property("color"), foreground);
    }
    if (child->isVisible() && child->property("normalColor").isValid()) {
      EXPECT_EQ(child->property("normalColor"), foreground);
    }
  }
  EXPECT_TRUE(labels.contains("Connected"));
  EXPECT_TRUE(labels.contains("72%"));
  auto* selector = control("bluetoothAdapterSelector");
  ASSERT_NE(selector, nullptr);
  selector->forceActiveFocus(Qt::TabFocusReason);
  const int original = selector->property("currentIndex").toInt();
  QTest::keyClick(&window, Qt::Key_Space);
  QTest::keyClick(&window, original == 0 ? Qt::Key_Down : Qt::Key_Up);
  EXPECT_NE(selector->property("highlightedIndex").toInt(), original);
  QTest::keyClick(&window, Qt::Key_Escape);
  EXPECT_EQ(selector->property("currentIndex").toInt(), original);
  EXPECT_EQ(adapter.selectedId(), "on");
  window.resize(1248, 1024);
  item->setSize(window.size());
  verify_layout();
  const auto perform = [&](const char* name, const char* signal, BluetoothOperation operation) {
    const auto count = backend.calls.size();
    ASSERT_TRUE(QMetaObject::invokeMethod(item->findChild<QObject*>(name), signal));
    ASSERT_TRUE(QTest::qWaitFor([&] { return backend.calls.size() == count + 1; }));
    EXPECT_EQ(backend.calls.last().targetId, "headset");
    EXPECT_EQ(backend.calls.last().operation, operation);
    backend.complete();
  };
  perform("bluetoothDeviceAction", "clicked", BluetoothOperation::Disconnect);
  ASSERT_TRUE(QMetaObject::invokeMethod(control("bluetoothEditName"), "clicked"));
  control("bluetoothName")->setProperty("text", "Headphones");
  perform("bluetoothRename", "clicked", BluetoothOperation::DeviceAlias);
  perform("bluetoothTrust", "toggled", BluetoothOperation::Trust);
  perform("bluetoothBlock", "toggled", BluetoothOperation::Block);
  auto* tabs = item->findChild<QObject*>("bluetoothTabs");
  ASSERT_NE(tabs, nullptr);
  tabs->setProperty("currentIndex", 1);
  backend.devices[1].connected = false;
  backend.devices[0].connected = true;
  backend.devices[1].alias = QString(160, 'A');
  backend.publish();
  EXPECT_EQ(selection(), "headset");
  EXPECT_EQ(tabs->property("currentIndex").toInt(), 1);
  window.resize(956, 480);
  item->setSize(window.size());
  verify_layout();
  tabs->setProperty("currentIndex", 2);
  perform("bluetoothDeviceAction", "clicked", BluetoothOperation::Connect);
  const auto before = backend.calls.size();
  ASSERT_TRUE(QMetaObject::invokeMethod(control("bluetoothForget"), "clicked"));
  EXPECT_EQ(backend.calls.size(), before);
  perform("bluetoothForgetDialog", "accept", BluetoothOperation::Forget);
  backend.devices.removeAt(1);
  backend.publish();
  EXPECT_EQ(selection(), "keyboard");
  EXPECT_EQ(tabs->property("currentIndex").toInt(), 0);
  adapter.selectAdapter("off");
  EXPECT_FALSE(control("bluetoothAdd")->isEnabled());
  EXPECT_TRUE(selection().isEmpty());
  adapter.selectAdapter("on");
  ASSERT_TRUE(QMetaObject::invokeMethod(control("bluetoothAdd"), "clicked"));
  EXPECT_TRUE(control("bluetoothScan")->hasActiveFocus());
  auto* pair = find_item(find_item, item, "bluetoothPair-buds");
  ASSERT_NE(pair, nullptr);
  pair->forceActiveFocus(Qt::TabFocusReason);
  EXPECT_NE(selection(), "buds");
  ASSERT_TRUE(QMetaObject::invokeMethod(pair, "clicked"));
  EXPECT_EQ(selection(), "buds");
  ASSERT_TRUE(QTest::qWaitFor([&] { return !backend.calls.empty() && backend.calls.last().targetId == "buds"; }));
  EXPECT_EQ(backend.calls.last().operation, BluetoothOperation::Pair);
  backend.devices.clear();
  backend.publish();
  EXPECT_TRUE(selection().isEmpty());
  backend.adapters.clear();
  backend.publish();
  EXPECT_EQ(item->findChild<QObject*>("bluetoothFeedback")->property("text").toString(), "No Bluetooth adapter");
  emit backend.snapshotChanged({}, {}, false);
  EXPECT_EQ(item->findChild<QObject*>("bluetoothFeedback")->property("text").toString(),
            "Bluetooth service unavailable");
}
