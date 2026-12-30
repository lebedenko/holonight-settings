// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 Andrii L <lebeden@gmail.com>

#include "SettingsApplication.h"
#include "ShortcutEditModel.h"

#include <QAccessible>
#include <QDBusConnection>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QIcon>
#include <QJSValue>
#include <QJsonDocument>
#include <QProcess>
#include <QQmlContext>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScreen>
#include <QSet>
#include <QSignalSpy>
#include <QTest>
#include <QTextStream>
#include <QWheelEvent>

#include <holonight_shell_config/config_schema.h>
#include <holonightd/Trash.h>
#include <stdexcept>

namespace {
void require(bool condition, const char* message) {
  if (!condition) {
    throw std::runtime_error(message);
  }
}

QObject* named(QObject* root, const char* name) {
  QList<QObject*> pending{root};
  QSet<QObject*> visited;
  while (!pending.isEmpty()) {
    auto* object = pending.takeLast();
    if (visited.contains(object)) {
      continue;
    }
    visited.insert(object);
    if (object->objectName() == QString::fromLatin1(name)) {
      return object;
    }
    pending.append(object->children());
    if (auto* item = qobject_cast<QQuickItem*>(object)) {
      for (auto* child : item->childItems()) {
        pending.append(child);
      }
    }
  }
  throw std::runtime_error(name);
}

QObject* objectProperty(QObject* object, const char* property) {
  auto* result = object->property(property).value<QObject*>();
  require(result != nullptr, property);
  return result;
}

void invoke(QObject* object, const char* method) { require(QMetaObject::invokeMethod(object, method), method); }

void set(QObject* object, const char* property, const QVariant& value) {
  require(object->setProperty(property, value), property);
}

void origin(QObject* object, const QString& suffix) {
  // Inline instances have the application's creation context. The control's
  // implementation children retain the defining style/composite QML context.
  auto objects = object->findChildren<QObject*>();
  objects.prepend(object);
  for (auto* child : objects) {
    auto* context = qmlContext(child);
    if (context != nullptr && context->baseUrl().toString().endsWith(suffix)) {
      QTextStream(stdout) << "ORIGIN " << object->objectName() << ' ' << context->baseUrl().toString() << '\n';
      return;
    }
  }
  require(false,
          qPrintable(QStringLiteral("No implementation context for ") + object->objectName() + " expected " + suffix));
}

void click(QQuickWindow* window, QObject* object) {
  auto* item = qobject_cast<QQuickItem*>(object);
  require(item != nullptr && item->isVisible() && item->isEnabled(), "Click target unavailable");
  const QPoint position = item->mapToScene(QPointF(item->width() / 2, item->height() / 2)).toPoint();
  require(QRectF(0, 0, window->width(), window->height()).contains(position), "Click target outside window");
  QTest::mouseClick(window, Qt::LeftButton, Qt::NoModifier, position);
}

void scrollAppearance(QQuickWindow* window, QObject* page) {
  const qreal height = page->property("contentHeight").toReal();
  const qreal limit = height - page->property("height").toReal();
  require(limit > 0, "Expanded Appearance must overflow");
  for (int batch = 0; batch < 32; ++batch) {
    for (int step = 0; step < 128; ++step) {
      const int index = (batch * 128) + step;
      const qreal fraction = (index % 2048) / 2047.0;
      set(page, "contentY", ((index < 2048 ? fraction : 1 - fraction) * limit) + 0.13);
    }
    bool heartbeat = false;
    QMetaObject::invokeMethod(page, [&] { heartbeat = true; }, Qt::QueuedConnection);
    require(QTest::qWaitFor([&] { return heartbeat; }, 1000), "Scroll event-loop heartbeat stalled");
    require(qFuzzyCompare(height, page->property("contentHeight").toReal()), "Scrolling changed content height");
  }
  set(page, "contentY", (limit / 2) + 0.13);
  auto* item = qobject_cast<QQuickItem*>(page);
  require(item != nullptr, "Appearance is not an item");
  // The page margin avoids child sliders and combo boxes consuming wheel input.
  const QPointF position = item->mapToScene(QPointF(4, item->height() / 2));
  QTest::mouseMove(window, position.toPoint());
  for (int direction : {-1, 1}) {
    const qreal before = page->property("contentY").toReal();
    QWheelEvent event(position, window->mapToGlobal(position.toPoint()), QPoint(), QPoint(0, direction * 120),
                      Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
    // Match QtTest mouse timestamps instead of Flickable's local fallback timer.
    QTest::lastMouseTimestamp += 16;
    event.setTimestamp(static_cast<ulong>(QTest::lastMouseTimestamp));
    QCoreApplication::sendEvent(window, &event);
    require(QTest::qWaitFor([&] { return page->property("contentY").toReal() != before; }, 1000),
            "Appearance wheel input did not scroll");
    require(QTest::qWaitFor([&] { return !page->property("moving").toBool(); }, 2000),
            "Appearance wheel scrolling did not settle");
  }
  QTextStream(stdout) << "SCROLL_APPEARANCE_OK\n";
}

void shortcutLabel(QObject* root, const char* name, const QString& text, const QString& spoken) {
  QCoreApplication::processEvents();
  auto* label = named(root, name);
  auto* accessible = QAccessible::queryAccessibleInterface(label);
  require((accessible != nullptr) && accessible->text(QAccessible::Name) == spoken,
          qPrintable("Accessible " + QString(name)));
  require(label->property("text").toString() == text, name);
}

class NotificationFixture : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.holonight.Shell.NotificationSettings1")

 public:
  QVariantMap rule;
  bool reject = false;

 public Q_SLOTS:
  [[nodiscard]] QString Snapshot() const {
    const QVariantMap data{
        {"daemonConflict", !rule.isEmpty()},
        {"daemonConflictOwner", "fixture-daemon"},
        {"rules", rule.isEmpty() ? QVariantList{} : QVariantList{rule}},
    };
    return QString::fromUtf8(QJsonDocument::fromVariant(data).toJson());
  }
  bool SetEnabled(const QString& app, bool enabled) {
    if (reject || app != "mail-id") {
      return false;
    }
    rule["enabled"] = enabled;
    emit Changed();
    return true;
  }
  bool SetUrgencyFilter(const QString& app, int filter) {
    if (app != "mail-id") {
      return false;
    }
    rule["urgencyFilter"] = filter;
    emit Changed();
    return true;
  }

 Q_SIGNALS:
  void Changed();
};

void verifyNotifications(QQuickWindow* window) {
  auto bus = QDBusConnection::sessionBus();
  NotificationFixture shell;
  constexpr auto service = "org.holonight.Shell";
  require(bus.registerObject("/org/holonight/Shell/NotificationSettings1", &shell,
                             QDBusConnection::ExportAllSlots | QDBusConnection::ExportAllSignals),
          "Export rules");
  auto* error = named(window, "notificationError");
  auto* empty = named(window, "notificationEmptyState");
  auto* conflict = named(window, "notificationConflict");
  require(QTest::qWaitFor([&] { return error->property("visible").toBool(); }), "Shell unavailable");
  require((window->findChild<QObject*>("settingsPreviewFrame") == nullptr) &&
              !named(window, "settingsFooter")->property("visible").toBool(),
          "Immediate page layout");
  require(bus.registerService(service), "Start Shell");
  require(QTest::qWaitFor([&] { return empty->property("visible").toBool(); }), "No apps");
  shell.rule = {
      {"appName", "mail-id"}, {"displayName", "Mail"}, {"displayIcon", "mail-client"},
      {"enabled", true},      {"urgencyFilter", 0},
  };
  emit shell.Changed();
  require(QTest::qWaitFor([&] { return conflict->property("visible").toBool(); }), "Missing diagnostic");
  require(conflict->property("rawText").toString().contains("fixture-daemon"), "Missing daemon name");
  auto* toggle = named(window, "notificationRuleEnabled");
  auto* combo = named(window, "notificationUrgencyCombo");
  for (int filter : {1, 2, 3, 0}) {
    require(QMetaObject::invokeMethod(combo, "activated", Q_ARG(int, filter)), "Select urgency");
    require(QTest::qWaitFor([&] { return combo->property("currentIndex").toInt() == filter; }), "Urgency refresh");
  }
  invoke(toggle, "click");
  require(QTest::qWaitFor([&] { return !combo->property("enabled").toBool(); }), "Disable urgency");
  shell.reject = true;
  invoke(toggle, "click");
  require(QTest::qWaitFor([&] { return error->property("visible").toBool() && !toggle->property("checked").toBool(); }),
          "Rejected change should restore switch");
  require(bus.unregisterService(service), "Stop Shell");
  require(QTest::qWaitFor([&] { return !conflict->property("visible").toBool(); }), "Stale diagnostic");
  shell.rule.clear();
  require(bus.registerService(service), "Restart Shell");
  require(QTest::qWaitFor([&] { return empty->property("visible").toBool(); }), "Reconnect");
  require(bus.unregisterService(service), "Release Shell");
}

void verifyCalendar(QQuickWindow* window) {
  require(QTest::qWaitForWindowExposed(window), "Settings window was not exposed");
  auto* coordinator = objectProperty(window, "saveCoordinator");
  auto* model = objectProperty(coordinator, "calendar");
  set(window, "currentPage", "calendar");
  QTest::qWait(500);
  require(named(window, "noCalendars")->property("visible").toBool(), "Calendar empty state");
  auto* week = named(window, "calendarWeekStart");
  require(week->property("currentIndex").toInt() == 0, "Week default");
  require(QMetaObject::invokeMethod(week, "activated", Q_ARG(int, 1)), "Select Sunday");
  require(coordinator->property("isDirty").toBool(), "No week edit");
  invoke(coordinator, "save");
  require(!coordinator->property("isDirty").toBool(), "Week save failed");
  QFile file(qEnvironmentVariable("XDG_CONFIG_HOME") + "/holonight/config.toml");
  require(file.open(QIODevice::Append), "Calendar fixture");
  file.write(
      "[calendar.ics.holidays]\nlabel='Public "
      "holidays'\nhostname='example.org'\nurl_keyring_key='holonight-settings/ics/missing-fixture'\n"
      "[calendar.caldav.work]\nurl='https://dav.example.org'\nusername='fixture'\ninclude=['Team']\n");
  file.close();
  require(QTest::qWaitFor([&] { return model->property("accounts").toList().size() == 2; }), "Calendar live reload");
  require(model->property("statuses").toMap().isEmpty(), "Expected Shell to be absent");
  auto capture = [&](const QString& name) {
    QTest::qWait(300);
    const auto image = window->grabWindow();
    require(!image.isNull(), "Calendar failed to render");
    if (qEnvironmentVariableIsSet("HOLONIGHT_CALENDAR_RENDER")) {
      require(image.save(qEnvironmentVariable("HOLONIGHT_CALENDAR_RENDER") + "/" + name + ".png"),
              "Save calendar evidence");
    }
  };
  capture("dark");
  QFile scheme(qEnvironmentVariable("HOLONIGHT_APPEARANCE_FILE"));
  require(scheme.open(QIODevice::WriteOnly), "Light calendar scheme");
  scheme.write("version=2\n[theme]\nscheme='holonight-light'\n");
  scheme.close();
  QTest::qWait(500);
  capture("light");
  invoke(named(window, "calendarColor-ics:holidays-default"), "click");
  auto* chooser = named(window, "calendarColorDialog");
  require(QTest::qWaitFor([&] { return chooser->property("opened").toBool(); }), "Open color picker");
  QTest::keyClick(window, Qt::Key_Right);
  QTest::keyClick(window, Qt::Key_Space);
  auto* hex = named(window, "calendarHexColor");
  require(hex->property("acceptableInput").toBool(), "Keyboard preset selection");
  set(hex, "text", "#12");
  require(!named(window, "applyCalendarColor")->property("enabled").toBool(), "Short color accepted");
  set(hex, "text", "#12abcd");
  capture("color");
  invoke(named(window, "applyCalendarColor"), "click");
  require(coordinator->property("isDirty").toBool(), "Color change not staged");
  invoke(coordinator, "save");
  require(!coordinator->property("isDirty").toBool(), "Color save failed");
  require(file.open(QIODevice::ReadOnly), "Read color");
  require(file.readAll().contains("default=#12abcd"), "Missing stored color");
  file.close();
  auto* dialog = named(window, "calendarEditor");
  require(QMetaObject::invokeMethod(dialog, "begin", Q_ARG(QString, "ics:holidays"), Q_ARG(bool, false)),
          "Subscription editor");
  auto* address = named(window, "calendarAddress");
  require(address->property("text").toString().isEmpty(), "Saved URL exposed");
  require(address->property("placeholderText").toString().contains("Leave blank"), "No replacement hint");
  invoke(dialog, "test");
  require(model->property("testing").toBool(), "Retest must run asynchronously");
  require(QTest::qWaitFor([&] { return !model->property("testing").toBool(); }), "Subscription probe stalled");
  require(dialog->property("message").toString().contains("keyring"), "Missing keyring guidance");
  require(address->property("text").toString().isEmpty(), "Retest exposed the URL");
  invoke(dialog, "close");
  require(QTest::qWaitFor([&] { return !dialog->property("visible").toBool(); }), "Close subscription editor");
  require(QMetaObject::invokeMethod(dialog, "begin", Q_ARG(QString, "caldav:work"), Q_ARG(bool, true)),
          "Calendar editor");
  capture("editor");
  require(dialog->property("opened").toBool(), "Editor did not open");
  const QStringList discovered{"Team", "Personal"};
  require(QMetaObject::invokeMethod(model, "tested", Q_ARG(QString, QString{}), Q_ARG(QStringList, discovered)),
          "Discovery response");
  require(dialog->property("names").value<QJSValue>().toVariant().toStringList().size() == 2 ||
              dialog->property("names").toStringList().size() == 2,
          "Missing discovered calendars");
  set(dialog, "selected", QStringList{});
  require(!named(window, "applyCalendar")->property("enabled").toBool(), "Empty selection allowed");
  set(dialog, "selected", QStringList{"Personal"});
  set(named(window, "calendarName"), "text", "Updated");
  invoke(named(window, "applyCalendar"), "click");
  require(coordinator->property("isDirty").toBool(), "Calendar editor did not stage changes");
  require(model->property("accounts").toList().first().toMap()["include"].toStringList() == QStringList{"Personal"},
          "Calendar selection not staged");
  invoke(coordinator, "discard");
  require(QTest::qWaitFor(
              [&] { return !coordinator->property("isDirty").toBool() && !coordinator->property("isBusy").toBool(); }),
          "Discard calendar changes");
  require(model->property("accounts").toList().first().toMap()["label"].toString() == "work", "Calendar discard");
  QFile mappings("/proc/self/maps");
  require(mappings.open(QIODevice::ReadOnly), "Cannot inspect mappings");
  QTextStream(stdout) << "PAGE calendar\nMAPS_BEGIN\n" << mappings.readAll() << "MAPS_END\nACCEPTANCE_OK\n";
}

void verifyWeather(QQuickWindow* window) {
  require(QTest::qWaitForWindowExposed(window), "Settings window was not exposed");
  auto* shell = objectProperty(window, "shellModel");
  auto* coordinator = objectProperty(window, "saveCoordinator");
  set(window, "currentPage", QStringLiteral("weather"));
  require(QTest::qWaitFor([&] {
            auto* stack = named(window, "settingsContentStack");
            auto* current = stack->property("currentItem").value<QObject*>();
            return current && current->objectName() == QStringLiteral("contentPage-weather") &&
                   !stack->property("busy").toBool();
          }),
          "Weather page transition");
  auto* city = named(window, "weatherCityTextField");
  require(!shell->property("isDirty").toBool(), "Loading weather created edits");
  auto* provider = named(window, "weatherProviderComboBox");
  require(provider->property("currentIndex").toInt() == -1, "Weather provider should be unselected");
  require(provider->property("displayText").toString() == QStringLiteral("Choose a provider…"), "Provider placeholder");
  for (const auto* name : {
           "weatherOverridePanel",
           "locationSectionFrame",
           "unitsSectionFrame",
           "displaySectionFrame",
           "weatherApiKeyRow",
           "weatherGeoApiKeyRow",
       }) {
    require(!named(window, name)->property("visible").toBool(), "Unconfigured weather section visible");
  }
  for (int index : {0, 1}) {
    set(provider, "currentIndex", index);
    require(QMetaObject::invokeMethod(provider, "activated", Q_ARG(int, index)), "Select weather provider");
    require(shell->property("isDirty").toBool(), "Provider selection not staged");
    require(shell->property("weatherLocationSource").toString() == "manual", "Initial location source");
    require(named(window, "weatherApiKeyRow")->property("visible").toBool() ==
                (shell->property("weatherProvider").toString() == "openweathermap"),
            "Provider API key visibility");
  }
  require(named(window, "unitsSectionFrame")->property("visible").toBool(), "Units remain hidden");
  require(shell->property("weatherTempUnit").toString() == "celsius", "Temperature default");
  require(shell->property("weatherRefreshInterval").toInt() == 1800, "Refresh default");
  set(shell, "weatherLocationSource", QStringLiteral("auto"));
  require(named(window, "weatherGeoApiKeyRow")->property("visible").toBool(), "Automatic credentials hidden");
  set(shell, "weatherLocationSource", QStringLiteral("manual"));
  set(city, "text", QStringLiteral("0, 0"));
  invoke(city, "accepted");
  require(shell->property("weatherLatitude").isValid() && shell->property("weatherLatitude").toDouble() == 0,
          "Zero latitude not staged");
  require(shell->property("weatherLongitude").isValid() && shell->property("weatherLongitude").toDouble() == 0,
          "Zero longitude not staged");
  set(city, "text", QStringLiteral("91, 0"));
  invoke(city, "accepted");
  require(shell->property("weatherLatitude").toDouble() == 0, "Invalid coordinates changed location");
  invoke(coordinator, "save");
  require(!shell->property("isDirty").toBool(), "Weather save did not complete");
  const auto path = qEnvironmentVariable("XDG_CONFIG_HOME") + QStringLiteral("/holonight/config.toml");
  QFile file(path);
  require(file.open(QIODevice::ReadOnly), "Saved weather document missing");
  const auto bytes = file.readAll();
  file.close();
  const auto snapshot = HoloNight::Config::parseDocument(bytes.toStdString());
  require(static_cast<bool>(snapshot), "Saved document is invalid");
  const auto decoded = HoloNight::ShellConfig::decodeDocument(*snapshot.value);
  require(decoded && decoded.value->weather.latitude == 0.0 && decoded.value->weather.longitude == 0.0,
          "Saved coordinate pair missing");
  require(file.open(QIODevice::WriteOnly | QIODevice::Truncate), "Cannot edit disposable config");
  file.write(
      "# external weather "
      "edit\n[weather]\nprovider='open-meteo'\nlocation_source='manual'\ncity='External'\nlatitude=50.0\nlongitude=30."
      "0\nshow_location=false\n");
  file.close();
  require(QTest::qWaitFor([&] { return shell->property("weatherCity").toString() == "External"; }),
          "Weather external edit did not reload");
  require(city->property("text").toString() == "External", "Weather UI did not reload");
  require(!shell->property("isDirty").toBool(), "Reloading weather created edits");
  require(!shell->property("weatherShowLocation").toBool(), "Weather display switch did not reload");
  QFile mappings(QStringLiteral("/proc/self/maps"));
  require(mappings.open(QIODevice::ReadOnly), "Cannot inspect mappings");
  QTextStream(stdout) << "PAGE weather\nMAPS_BEGIN\n" << mappings.readAll() << "MAPS_END\nACCEPTANCE_OK\n";
}

QQuickItem* visibleText(QQuickItem* root, const QString& text) {
  if (!root->isVisible()) {
    return nullptr;
  }
  if (root->property("text").toString() == text) {
    return root;
  }
  for (auto* child : root->childItems()) {
    if (auto* match = visibleText(child, text)) {
      return match;
    }
  }
  return nullptr;
}

void capture(QQuickWindow* window, const QString& name) {
  const auto path = qEnvironmentVariable("HOLONIGHT_SHORTCUT_CAPTURES");
  if (path.isEmpty()) {
    return;
  }
  QTest::qWait(200);
  require(window->grabWindow().save(path + "/" + name + ".png"), "Shortcut capture");
}

QQuickItem* shortcutItem(QObject* root, const char* name) {
  auto* item = qobject_cast<QQuickItem*>(named(root, name));
  require(item != nullptr, name);
  return item;
}

void verifyShortcutRows(QQuickWindow* window, QQuickItem* list) {
  window->resize(924, 560);
  QTest::qWait(100);
  auto* shell = shortcutItem(list, "shortcutGroup-shell");
  auto* row = shortcutItem(list, "shortcutRow-shell.launcher");
  for (auto* item : {shell, row}) {
    auto* line = shortcutItem(item, "shortcutSeparator");
    auto* fill = qobject_cast<QQuickItem*>(objectProperty(item, "background"));
    require(fill->x() == line->x() && fill->width() == line->width() && fill->y() == 2 &&
                line->y() - fill->y() - fill->height() == 2,
            "Shortcut highlight insets");
  }
  require(named(shell, "shortcutCount")->property("rawText") == "(5)", "Section count");

  auto* app = shortcutItem(list, "shortcutGroup-app");
  auto position = [&] { return app->mapToItem(list, QPointF{}).y(); };
  for (const auto offset : {list->height() - app->height(), list->height() / 2, 0.0}) {
    set(list, "contentY", app->y() - offset);
    QTest::qWait(50);
    for (int i = 0; i < 2; ++i) {
      const auto before = position();
      const int count = list->property("count").toInt();
      click(window, app);
      require(count != list->property("count").toInt(), "Toggle scrolled section");
      const auto stable = [&] {
        return qAbs(position() - before) < 1 ||
               (position() > before && list->property("atYEnd").toBool() && count > list->property("count").toInt());
      };
      require(stable(), "Section moved immediately");
      QTest::qWait(300);
      require(stable(), "Delayed section movement");
    }
  }
  invoke(list, "positionViewAtBeginning");
  window->resize(924, 720);
  QTest::qWait(50);
}

void verifyShortcutScroll(QQuickWindow* window, QQuickItem* list) {
  const auto waitForFrame = [window] {
    QSignalSpy frame(window, &QQuickWindow::frameSwapped);
    window->update();
    require(frame.wait(), "Render shortcut list");
  };
  waitForFrame();
  invoke(list, "positionViewAtEnd");
  invoke(named(list, "shortcutGroup-window"), "click");
  const int expandedCount = list->property("count").toInt();
  auto* row = shortcutItem(list, "shortcutRow-app.settings");
  const int index = row->property("index").toInt();
  set(list, "currentIndex", index);
  set(list, "contentY", row->y() - ((list->height() - row->height()) / 2));
  list->forceActiveFocus();
  const auto position = [&] { return shortcutItem(list, "shortcutRow-app.settings")->mapToItem(list, QPointF{}).y(); };
  waitForFrame();
  const auto before = position();
  require(before > 0 && before + row->height() < list->height(), "Edit a shortcut inside the viewport");

  auto* dialog = named(window, "shortcutEditor");
  auto* recorder = named(window, "shortcutRecorder");
  for (const bool apply : {false, true}) {
    QTest::keyClick(window, Qt::Key_Return);
    require(QTest::qWaitFor([&] { return dialog->property("opened").toBool(); }), "Open scrolled shortcut");
    invoke(named(window, "addShortcut"), "click");
    require(QTest::qWaitFor([&] { return recorder->property("opened").toBool(); }), "Open scrolled recorder");
    if (apply) {
      QTest::keyClick(window, Qt::Key_F9, Qt::ControlModifier | Qt::AltModifier);
      invoke(named(window, "applyShortcut"), "click");
    } else {
      QTest::keyClick(window, Qt::Key_Escape);
    }
    require(QTest::qWaitFor([&] { return !recorder->property("visible").toBool() && list->hasActiveFocus(); }),
            "Restore focus to scrolled list");
    waitForFrame();
    require(list->property("count").toInt() == expandedCount, "Keep shortcut categories expanded");
    require(list->property("currentIndex").toInt() == index, "Keep edited shortcut selected");
    require(qAbs(position() - before) < 1, qPrintable(QString("%1 moved shortcut from %2 to %3")
                                                          .arg(apply ? "Assignment" : "Cancellation")
                                                          .arg(before)
                                                          .arg(position())));
  }
  require(named(list, "shortcutLabel-app.settings")->property("text").toString().contains("Ctrl+Alt+F9"),
          "Show the assigned shortcut");
  invoke(named(list, "shortcutGroup-window"), "click");
  invoke(list, "positionViewAtBeginning");
}

void verifyShortcutMenu(QQuickWindow* window, QObject* menu, QQuickItem* anchor) {
  require(QTest::qWaitFor([&] { return menu->property("opened").toBool(); }), "Open shortcut menu");
  auto* frame = qobject_cast<QQuickItem*>(objectProperty(menu, "background"));
  const auto bounds = frame->mapRectToScene(frame->boundingRect());
  const auto button = anchor->mapRectToScene(anchor->boundingRect());
  require(qAbs(bounds.right() - button.right()) <= 1, "Menu right alignment");
  const bool above = button.bottom() + 4 + bounds.height() > window->height() - 8;
  require(qAbs(above ? button.top() - bounds.bottom() - 4 : bounds.top() - button.bottom() - 4) <= 1,
          "Shortcut menu vertical gap");
  require(bounds.right() <= window->width() - 8 && bounds.top() >= 8 && bounds.bottom() <= window->height() - 8,
          "Shortcut menu window margins");
  auto* content = qobject_cast<QQuickItem*>(objectProperty(menu, "contentItem"));
  const bool add = menu->objectName() == "shortcutChoices";
  auto* longest = visibleText(content, add ? "Run custom command" : "Restore defaults");
  require((longest != nullptr) && longest->width() >= longest->implicitWidth(), "Truncated shortcut menu item");
  if (add) {
    capture(window, "add-menu");
  } else {
    capture(window, above ? "row-above" : "row-below");
  }
  QTest::keyClick(window, Qt::Key_Escape);
  require(QTest::qWaitFor([&] { return !menu->property("visible").toBool(); }), "Dismiss shortcut menu");
}

void verifyShortcutConflicts(QQuickWindow* window, ShortcutEditModel* editor) {
  namespace C = HoloNight::Config;
  auto* dialog = named(window, "conflictDialog");
  auto* content = qobject_cast<QQuickItem*>(objectProperty(dialog, "contentItem"));
  auto find = [&](const QString& text) { return visibleText(content, text); };
  auto click = [&](const QString& text) {
    auto* button = find(text);
    require(button, qPrintable(text));
    invoke(button, "click");
  };
  auto open = [&] {
    editor->save();
    require(QTest::qWaitFor([&] { return dialog->property("opened").toBool(); }), "Shortcut conflict missing");
  };
  auto closed = [&] {
    require(QTest::qWaitFor([&] { return !dialog->property("visible").toBool(); }), "Conflict still visible");
  };
  C::ShortcutProfile profile;
  profile.bindings["custom.test"] = {"Super+F9", "Super+F10"};
  profile.commands["custom.test"] = {"echo", "original"};
  auto write = [&](const QString& name) {
    profile.names["custom.test"] = name.toStdString();
    auto doc = C::readDocument(*C::resolveShortcutsPath().value);
    require(doc && C::stageShortcuts(*doc.value, profile).result.status == C::SaveStatus::Success,
            "Disposable shortcut profile");
  };
  write("Shortcut test (external)");
  editor->resolve(false);
  require(editor->command("custom.test", "Shortcut test (draft)", "echo original").isEmpty(), "Draft rename");
  write("Shortcut test (disk)");
  open();
  require(find("Before: Shortcut test (external)") == nullptr, "Baseline must start collapsed");
  click("Show baseline");
  require((find("Action name") != nullptr) && (find("Before: Shortcut test (external)") != nullptr) &&
              (find("External: Shortcut test (disk)") != nullptr) &&
              (find("Pending: Shortcut test (draft)") != nullptr) && (find("Shortcuts") == nullptr) &&
              (find("Command") == nullptr),
          "Name comparison");
  capture(window, "comparison");
  window->resize(1244, 800);
  capture(window, "wide-comparison");
  window->resize(924, 720);
  click("Keep pending");
  closed();
  require(editor->dirty() && !editor->conflict(), "Keep pending lost draft");
  write("Shortcut test (rollback)");
  open();
  click("Accept external");
  closed();
  require(!editor->dirty(), "Accept external retained draft");
  editor->remove("custom.test", "Super+F10");
  write("Shortcut test (newer)");
  open();
  click("Show baseline");
  auto* alternatives = find("Before: Super+F9 / Super+F10");
  require((alternatives != nullptr) && (find("External: Shortcut test (newer)") != nullptr) &&
              (find("Pending: Shortcut test (rollback)") != nullptr) && (find("Pending: Super+F9") != nullptr),
          "Rollback comparison");
  require(QAccessible::queryAccessibleInterface(alternatives)->text(QAccessible::Name) ==
              "Before: Super plus F9 or Super plus F10",
          "Spoken alternatives");
  click("Accept external");
  closed();
  const auto longName = "<b>" + QString(150, 'x') + "</b>";
  require(editor->command("custom.test", longName, "echo 'private draft'").isEmpty(), "Draft command");
  profile.commands["custom.test"] = {"echo", "private disk"};
  write("Disk");
  open();
  require(QTest::qWaitFor([&] {
            auto* value = find("Pending: " + longName);
            return value && value->height() > 40;
          }),
          "Long conflict value must wrap");
  auto* longValue = find("Pending: " + longName);
  require(longValue->property("textFormat").toInt() == Qt::PlainText, "Long literal text");
  auto* flick = objectProperty(content, "contentItem");
  require(QTest::qWaitFor([&] { return flick->property("contentHeight").toReal() > content->height(); }),
          "Expected scrolling");
  require((find("Show commands") != nullptr) && (find("External: Modified") != nullptr) &&
              (find("Pending: 'echo' 'private draft'") == nullptr),
          "Command concealment");
  auto* concealed = QAccessible::queryAccessibleInterface(find("External: Modified"));
  require((concealed != nullptr) && concealed->text(QAccessible::Name) == "External: Modified" &&
              !concealed->text(QAccessible::Description).contains("private disk"),
          "Concealed command accessibility");
  const auto color = [&] { return find("External: Modified")->property("color").value<QColor>(); };
  for (const auto* name : {"reviewConflictsButton", "discardChangesButton", "saveButton"}) {
    auto* button = qobject_cast<QQuickItem*>(named(window, name));
    require(QTest::qWaitFor([&] {
              return button->isVisible() && button->mapToScene(QPointF(button->width(), 0)).x() <= window->width();
            }),
            "Conflict footer action outside window");
  }
  capture(window, "conflict");
  const auto darkText = color();
  auto switchScheme = [&](const QByteArray& scheme) {
    QFile file(qEnvironmentVariable("HOLONIGHT_APPEARANCE_FILE"));
    require(file.open(QIODevice::WriteOnly), "Disposable conflict scheme");
    file.write("version = 2\n[theme]\nscheme = 'holonight-" + scheme + "'\n");
  };
  switchScheme("light");
  require(QTest::qWaitFor([&] { return color() != darkText; }), "Open conflict did not follow light scheme");
  capture(window, "conflict-light");
  for (int i = 0; i < 10 && !find("Show commands")->hasActiveFocus(); ++i) {
    QTest::keyClick(window, Qt::Key_Tab);
  }
  auto* toggle = find("Show commands");
  require(toggle->hasActiveFocus(), "Keyboard command focus");
  require(QTest::qWaitFor(
              [&] { return toggle->mapToItem(content, QPointF(0, toggle->height())).y() <= content->height(); }),
          "Keyboard focus below viewport");
  QTest::keyClick(window, Qt::Key_Space);
  click("Show baseline");
  require((find("Hide commands") != nullptr) && (find("Before: 'echo' 'original'") != nullptr) &&
              (find("External: 'echo' 'private disk'") != nullptr) &&
              (find("Pending: 'echo' 'private draft'") != nullptr),
          "Command reveal");
  click("Hide commands");
  switchScheme("dark");
  require(QTest::qWaitFor([&] { return color() == darkText; }), "Open conflict did not follow dark scheme");
  require(find("External: 'echo' 'private disk'") == nullptr, "Command hide");
  click("Show commands");
  write("Updated");
  require(QTest::qWaitFor([&] { return find("External: Updated") && find("Show commands"); }),
          "Live revision did not conceal commands");
  click("Show commands");
  invoke(visibleText(qobject_cast<QQuickItem*>(objectProperty(dialog, "footer")), "Cancel"), "click");
  closed();
  require(editor->conflict(), "Cancel lost conflict");
  invoke(dialog, "open");
  require(QTest::qWaitFor([&] { return dialog->property("opened").toBool() && find("Show commands"); }),
          "Reopened command privacy");
  click("Accept external");
  closed();
  editor->setManaged(true);
  QFile comments(QString::fromStdString(C::resolveShortcutsPath().value->string()));
  require(comments.open(QIODevice::Append), "Append comment");
  comments.write("\n# external comment\n");
  comments.close();
  open();
  require((find("The file changed without changing shortcut settings.") != nullptr) && (find("Management") != nullptr),
          "Comment-only revision");
  click("Accept external");
  closed();
}

void verifyBarAndWeather(QQuickWindow* window, QObject* stack, QObject* shell, const QString& style, const auto& page) {
  const auto desktop = qEnvironmentVariable("XDG_CURRENT_DESKTOP");
  const bool labwc = desktop == "labwc";
  const bool supported = labwc || desktop == "hyprland" || desktop == "sway";
  const auto visible = [&](const char* name) { return named(window, name)->property("visible").toBool(); };
  require(visible("workspaceCountRow") == supported, "Workspace applicability");
  require(visible("trayMaxItemsRow"), "Common tray control unavailable");
  require(visible("windowManagementSection") == labwc, "Window management section applicability");
  for (const auto* name :
       {"taskbarEnabledSwitch", "taskbarGroupedSwitch", "windowOverviewAccessSwitch", "desktopMenuEnabledSwitch"}) {
    require(visible(name) == labwc, "Window management control applicability");
  }
  if (!labwc) {
    auto* bar = objectProperty(stack, "currentItem");
    auto* general = named(window, "generalSectionFrame");
    require(bar->property("contentHeight").toReal() < general->property("height").toReal() +
                                                          named(window, "sectionsFrame")->property("height").toReal() +
                                                          240,
            "Hidden section retained layout space");
  }
  set(named(window, "barOverrides"), "expanded", true);
  require(QTest::qWaitFor([&] { return visible("override-trayMaxItems"); }), "Common override unavailable");
  require(visible("override-weatherShowInBar"), "Weather visibility override missing from Bar");
  require(visible("override-workspaceCount") == supported, "Workspace override applicability");
  for (const auto* name : {
           "override-taskbarEnabled",
           "override-taskbarGrouped",
           "override-windowOverviewAccess",
           "override-desktopMenuEnabled",
       }) {
    require(visible(name) == labwc, "Window management override applicability");
  }
  set(named(window, "barOverrides"), "expanded", false);
  require(!shell->property("isDirty").toBool(), "Visibility filtering staged a shell edit");
  const auto order = [&] { return shell->property("barOrder").toStringList(); };
  const auto initial = order();
  click(window, named(window, "logoEnabledSwitch"));
  require(!shell->property("logoEnabled").toBool(), "Logo visibility was not staged");
  auto* down = qobject_cast<QQuickItem*>(named(window, "barDown-logo"));
  down->forceActiveFocus();
  QTest::keyClick(window, Qt::Key_Space);
  require(order().at(1) == "logo", "Keyboard reorder of a hidden section");
  const auto center = [&](const char* name) {
    auto* item = qobject_cast<QQuickItem*>(named(window, name));
    return item->mapToScene(item->boundingRect().center()).toPoint();
  };
  const auto source = center("barDrag-logo");
  const auto destination = center("barDrag-active_window");
  QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, source);
  QTest::mouseMove(window, destination, 20);
  QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, destination);
  require(order().at(3) == "logo" && (labwc || order().at(2) == "taskbar"), "Drag reorder or hidden taskbar slot");
  invoke(named(window, "barFill-spacer"), "click");
  require(shell->property("barFillWidth").toString() == "spacer" &&
              !named(window, "barFill-active_window")->property("checked").toBool(),
          "Exclusive fill selection");
  invoke(named(window, "weatherShowInBarSwitch"), "click");
  require(!shell->property("weatherShowInBar").toBool(), "Bar weather switch");
  invoke(named(window, "resetBarLayout"), "click");
  require(order() == initial && shell->property("logoEnabled").toBool() &&
              shell->property("weatherShowInBar").toBool() && !shell->property("isDirty").toBool(),
          "Reset bar layout");
  const auto statuses = [&] { return shell->property("statusOrder").toStringList(); };
  const auto defaults = statuses();
  require(defaults.size() == 9 && named(window, "expandStatuses")->property("text") == "▸", "Collapsed statuses");
  invoke(named(window, "statusesEnabledSwitch"), "click");
  invoke(named(window, "expandStatuses"), "click");
  invoke(named(window, "statusBatteryEnabledSwitch"), "click");
  require(!shell->property("statusesEnabled").toBool() && !shell->property("statusBatteryEnabled").toBool(),
          "Edit widgets in disabled section");
  auto* status_down = qobject_cast<QQuickItem*>(named(window, "barDown-package_updates"));
  status_down->forceActiveFocus();
  QTest::keyClick(window, Qt::Key_Space);
  require(statuses().at(1) == "package_updates", "Keyboard status reorder");
  auto* bar_page = objectProperty(stack, "currentItem");
  auto* handle = qobject_cast<QQuickItem*>(named(window, "barDrag-network"));
  require(QTest::qWaitFor(
              [&] { return handle->height() > 0 && center("barDrag-bluetooth").y() > center("barDrag-network").y(); }),
          "Widget geometry");
  set(bar_page, "contentY", center("barDrag-network").y() - (window->height() / 2));
  const auto start = center("barDrag-network");
  const auto end = center("barDrag-bluetooth");
  QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
  QTest::mouseMove(window, end, 20);
  QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, end);
  require(statuses().at(2) == "network" && order() == initial, "Nested drag changed wrong group");
  const auto moved = statuses();
  invoke(named(window, "barUp-statuses"), "click");
  require(order().indexOf("statuses") == initial.indexOf("statuses") - 1, "Move expanded section");
  require(statuses() == moved, "Parent move reordered widgets");
  auto* expanded = named(window, "barRow-statuses");
  require(QTest::qWaitFor([&] { return named(expanded, "resetStatuses")->property("visible").toBool(); }),
          "Parent move collapsed widgets");
  invoke(named(window, "resetBarLayout"), "click");
  require(order() == initial && statuses() == moved, "Layout reset changed status preferences");
  invoke(named(named(window, "barRow-statuses"), "resetStatuses"), "click");
  require(statuses() == defaults && !shell->property("isDirty").toBool(), "Reset status preferences");
  invoke(named(window, "expandStatuses"), "click");
  set(bar_page, "contentY", 0);
  auto* workspace_slider = named(window, "workspaceCountSlider");
  origin(workspace_slider, style + "Slider.qml");
  set(shell, "workspaceCount", 8);
  require(workspace_slider->property("value").toInt() == 8, "Workspace slider model binding");
  set(workspace_slider, "value", 7);
  invoke(workspace_slider, "moved");
  require(shell->property("workspaceCount").toInt() == 7, "Workspace editor binding");

  invoke(named(window, "configureBarWeather"), "click");
  require(window->property("currentPage").toString() == "weather", "Weather link did not navigate");
  auto* weather = page("weather");
  require(QMetaObject::invokeMethod(shell, "selectWeatherProvider", Q_ARG(QString, QStringLiteral("open-meteo"))),
          "Select provider before weather controls");
  set(shell, "weatherLocationSource", QStringLiteral("manual"));
  auto* city = named(window, "weatherCityTextField");
  origin(city, style + "TextField.qml");
  set(shell, "weatherCity", QStringLiteral("Test City"));
  require(city->property("text").toString() == QStringLiteral("Test City"), "City model binding");
  set(city, "text", QStringLiteral("Disposable City"));
  require(shell->property("weatherCity").toString() == QStringLiteral("Test City"),
          "Search text must not stage a city");
  set(city, "text", QStringLiteral("0, 0"));
  invoke(city, "accepted");
  require(shell->property("weatherLatitude").isValid(), "Coordinate pair not staged");
  origin(named(window, "weatherProviderComboBox"), style + "ComboBox.qml");
  require(QTest::qWaitFor(
              [&] { return weather->property("contentHeight").toReal() > weather->property("height").toReal(); }),
          "Weather overflow");
  set(weather, "contentY", 100.0);
  require(weather->property("contentY").toReal() == 100.0, "Weather scrolling");
}
void verifyLabwcShortcuts(QQuickWindow* window, QObject* shortcutSearch, const char* launcher) {
  shortcutLabel(window, launcher, "Not assigned", "Not assigned");
  set(shortcutSearch, "text", "Alt+Tab");
  shortcutLabel(window, "shortcutLabel-window.next", "Alt+Tab", "Alt plus Tab");
  set(shortcutSearch, "text", "focus left");
  auto* issue = named(window, "shortcutIssue-window.focus.left");
  require(issue->property("visible").toBool() && issue->property("rawText") == "Unavailable in this session",
          "Missing unavailable action explanation");
}

void verifyShortcutFilters(QObject* filter, const QQuickItem* shortcuts) {
  for (int index : {1, 2, 3, 4, 5, 0}) {
    set(filter, "currentIndex", index);
    require(shortcuts->property("count").toInt() == ((index == 2 || index == 3 || index == 0) ? 2 : 0),
            "Shortcut filter");
  }
}

void verifyFilteredShortcutSearch(const QObject* shortcutPage, QObject* filter, const QQuickItem* shortcuts) {
  const auto matches = [&] {
    return shortcutPage->property("results").value<QJSValue>().property("rows").toVariant().toList();
  };
  for (int index : {0, 2, 3, 5}) {
    set(filter, "currentIndex", index);
    const auto rows = matches();
    require(rows.size() == 1 && rows.first().toMap().value("name") == "Lnchr",
            "Exact match takes priority within filter");
  }
  set(filter, "currentIndex", 1);
  const auto assigned = matches();
  require(assigned.size() == 1 && assigned.first().toMap().value("action") == "shell.launcher",
          "Fuzzy match when the assigned filter excludes the exact match");
  set(filter, "currentIndex", 4);
  if (qEnvironmentVariable("XDG_CURRENT_DESKTOP") == "unknown") {
    // The generic Wayland backend reports unsupported bindings as conflicts.
    const auto rows = matches();
    require(rows.size() == 1 && rows.first().toMap().value("action") == "shell.launcher" &&
                rows.first().toMap().value("unavailable").toBool(),
            "Only the unsupported launcher binding should match");
  } else {
    require(shortcuts->property("count").toInt() == 0, "Exclude non-conflicting exact and fuzzy matches");
  }
}

void verifyShortcuts(QQuickWindow* window, QObject* stack, const auto& page) {
  const bool labwc = qEnvironmentVariable("XDG_CURRENT_DESKTOP") == "labwc";
  page("shortcuts");
  origin(named(window, "shortcutSearch"), "/Holonight/Controls/HnSearchField.qml");
  window->resize(924, 720);
  named(window, "manageShortcuts");
  auto* shortcuts = qobject_cast<QQuickItem*>(named(window, "shortcutList"));
  named(window, "shortcutFilter");
  require(!named(window, "createShortcut")->property("enabled").toBool(), "Read-only creation");
  const auto count = [&] { return shortcuts->property("count").toInt(); };
  const int initialRows = count();
  verifyShortcutRows(window, shortcuts);
  invoke(named(window, "shortcutGroup-shell"), "click");
  require(count() < initialRows, "Collapse category");
  set(named(window, "shortcutSearch"), "text", "launcher");
  require(count() == 2, "Read-only search must expand matching groups");
  set(named(window, "shortcutSearch"), "text", "");
  require(count() < initialRows, "Restore collapsed category");
  page("about");
  page("shortcuts");
  auto* management = named(window, "manageShortcuts");
  shortcuts = qobject_cast<QQuickItem*>(named(window, "shortcutList"));
  auto* filter = named(window, "shortcutFilter");
  require(count() < initialRows, "Remember collapsed categories across visits");
  invoke(named(window, "shortcutGroup-shell"), "click");
  require(count() == initialRows, "Expand category");
  set(filter, "currentIndex", 5);
  require(count() == 0, "Unexpected custom actions");
  set(filter, "currentIndex", 0);
  invoke(management, "click");
  capture(window, "page");
  auto* create = shortcutItem(window, "createShortcut");
  click(window, create);
  verifyShortcutMenu(window, named(window, "shortcutChoices"), create);
  window->resize(1244, 800);
  capture(window, "wide");
  window->resize(924, 720);
  auto* shortcutPage = objectProperty(stack, "currentItem");
  auto* shortcutSearch = named(window, "shortcutSearch");
  QElapsedTimer searchTimer;
  searchTimer.start();
  set(shortcutSearch, "text", "launcher");
  require(count() == 2, "Shortcut search");
  QTextStream(stdout) << "SHORTCUT_SEARCH_US " << searchTimer.nsecsElapsed() / 1000 << Qt::endl;
  auto* editor = qobject_cast<ShortcutEditModel*>(objectProperty(shortcutPage, "editor"));
  require(editor != nullptr, "Shortcut editor missing");
  const auto* launcher = "shortcutLabel-shell.launcher";
  if (labwc) {
    verifyLabwcShortcuts(window, shortcutSearch, launcher);
  }
  set(shortcutSearch, "text", "launcher");
  editor->remove("shell.launcher", "");
  verifyShortcutFilters(filter, shortcuts);
  shortcutLabel(window, launcher, "Not assigned", "Not assigned");
  set(shortcutSearch, "text", "LNCHR");
  require(count() == 2, "Fuzzy unassigned action");
  set(shortcutSearch, "text", "lnchr shft sper");
  require(count() == 0, "Unassigned action has no keys");
  require(editor->assign("shell.launcher", "", "Super+r", false).isEmpty(), "Assign Super");
  require(editor->assign("shell.launcher", "", "Shift+F2", true).isEmpty(), "Assign Shift");
  require(count() == 0, "Separate bindings must not combine");
  require(editor->assign("shell.launcher", "Shift+F2", "Super+Shift+Tab", true).isEmpty(), "Assign both modifiers");
  require(count() == 2, "Fuzzy search updates on assignment");
  set(shortcutSearch, "text", "SHFT+SPER TAB");
  require(count() == 2, "Case-insensitive fuzzy key search");
  set(shortcutSearch, "text", "lnchr bcksp");
  require(editor->assign("shell.launcher", "", "Ctrl+BackSpace", true).isEmpty(), "Assign Backspace");
  require(count() == 2, "Fuzzy formatted key name");
  editor->remove("shell.launcher", "");
  require(count() == 0, "Fuzzy search updates on removal");
  set(shortcutSearch, "text", "");
  require(count() == initialRows, "Clear fuzzy search");
  for (const auto* combo : {"Super+r", "Super+F2"}) {
    require(editor->assign("shell.launcher", "", combo, false).isEmpty(), "Assign alternative");
  }
  set(shortcutSearch, "text", "Super+R / Super+F2");
  shortcutLabel(window, launcher, "Super+R / Super+F2", "Super plus R or Super plus F2");
  auto* label = qobject_cast<QQuickItem*>(named(window, launcher));
  capture(window, "alternatives");
  require(QTest::qWaitFor([&] { return label->implicitHeight() > 0; }), "Keycaps missing");
  const auto singleLine = label->implicitHeight();
  require(editor->assign("shell.launcher", "", "Super+Ctrl+Alt+Shift+F12", false).isEmpty(), "Long combination");
  require(editor->assign("shell.launcher", "", "Ctrl+Return", true).isEmpty(), "Return alternative");
  capture(window, "long");
  require(QTest::qWaitFor(
              [&] { return qobject_cast<QQuickItem*>(named(window, launcher))->implicitHeight() > singleLine; }),
          "Long shortcut alternatives must wrap");
  auto* actions = shortcutItem(window, "shortcutActions-shell.launcher");
  auto* heading = shortcutItem(window, "shortcutHeading");
  require(qAbs(heading->mapToScene({heading->width(), 0}).x() + 8 - actions->mapToScene({}).x()) < 1,
          "Shortcut heading alignment");
  label = shortcutItem(window, launcher);
  for (const auto* keyName : {"Ctrl", "Return"}) {
    auto* cap = visibleText(label, keyName);
    require((cap != nullptr) && !cap->property("wrap").toBool() && cap->width() >= cap->implicitWidth(),
            "Unbroken key name");
  }
  auto* last = visibleText(label, "Return");
  require(qAbs(last->mapToScene({last->width(), 0}).x() + 8 - actions->mapToScene({}).x()) <= 1,
          "Wrapped shortcut trailing edge");
  editor->remove("shell.launcher", "Ctrl+Return");
  set(shortcutSearch, "text", "hypr f12");
  require(count() == 2, "Fuzzy Hyper alias");
  set(shortcutSearch, "text", "Hyper+F12");
  shortcutLabel(window, launcher, "Super+R / Super+F2 / Hyper+F12",
                "Super plus R or Super plus F2 or Super plus Ctrl plus Alt plus Shift plus F12");
  QTest::qWait(50);
  auto* hyper = visibleText(shortcutItem(window, launcher), "Hyper");
  require(hyper != nullptr, "Hyper keycap");
  QTest::mouseMove(window, hyper->mapToScene(hyper->boundingRect().center()).toPoint());
  require(QTest::qWaitFor([&] { return visibleText(window->contentItem(), "Hyper = Super + Ctrl + Alt + Shift"); }),
          "Managed modifier tooltip");
  click(window, hyper);
  auto* sheet = named(window, "shortcutEditor");
  require(QTest::qWaitFor([&] { return sheet->property("opened").toBool(); }), "Open Hyper editor");
  shortcutLabel(window, "shortcutAlternative-Super+Ctrl+Alt+Shift+F12", "Super+Ctrl+Alt+Shift+F12",
                "Super plus Ctrl plus Alt plus Shift plus F12");
  invoke(sheet, "close");
  require(QTest::qWaitFor([&] { return !sheet->property("visible").toBool(); }), "Close Hyper editor");
  require(editor->assign("shell.launcher", "", "Ctrl+Alt+Shift+g", true).isEmpty(), "Meh binding");
  set(shortcutSearch, "text", "mh g");
  require(count() == 2, "Fuzzy Meh alias");
  set(shortcutSearch, "text", "Meh+G");
  invoke(management, "click");
  QTest::qWait(100);
  for (const auto& text : {QString("Hyper"), QString("Meh")}) {
    auto* cap = visibleText(shortcutItem(window, launcher), text);
    require((cap != nullptr) && !cap->property("wrap").toBool() && cap->width() >= cap->implicitWidth(),
            "Natural keycap width");
    QTest::mouseMove(window, cap->mapToScene(cap->boundingRect().center()).toPoint());
    const auto* const tip = text == "Hyper" ? "Hyper = Super + Ctrl + Alt + Shift" : "Meh = Ctrl + Alt + Shift";
    require(QTest::qWaitFor([&] { return visibleText(window->contentItem(), tip); }), "Read-only modifier tooltip");
  }
  QTest::mouseMove(window, {10, 10});
  invoke(management, "click");
  set(shortcutSearch, "text", "Super+R / Super+F2");
  editor->remove("shell.launcher", "Ctrl+Alt+Shift+g");
  editor->remove("shell.launcher", "Super+Ctrl+Alt+Shift+F12");
  shortcuts->forceActiveFocus();
  QTest::keyClick(window, Qt::Key_Home);
  QTest::keyClick(window, Qt::Key_Down);
  require(shortcuts->property("currentIndex").toInt() == 1, "Shortcut keyboard movement");
  auto* interpreter = named(window, "shortcutNavigation");
  set(interpreter, "vimNavigation", true);
  QTest::keyClick(window, Qt::Key_K);
  require(shortcuts->property("currentIndex").toInt() == 0, "Shortcut Vim up");
  QTest::keyClick(window, Qt::Key_J);
  require(shortcuts->property("currentIndex").toInt() == 1, "Shortcut Vim down");
  QTest::keyClick(window, Qt::Key_Menu);
  auto* context = named(window, "shortcutContext");
  actions = shortcutItem(window, "shortcutActions-shell.launcher");
  verifyShortcutMenu(window, context, actions);
  QTest::keyClick(window, Qt::Key_F10, Qt::ShiftModifier);
  verifyShortcutMenu(window, context, actions);
  const auto pointer = shortcutItem(window, "shortcutRow-shell.launcher")->mapToScene({60, 12}).toPoint();
  QTest::mouseClick(window, Qt::RightButton, Qt::NoModifier, pointer);
  require(QTest::qWaitFor([&] { return context->property("opened").toBool(); }), "Pointer context menu");
  auto* frame = qobject_cast<QQuickItem*>(objectProperty(context, "background"));
  require(frame->mapToScene({}).toPoint() == pointer, "Context menu at pointer");
  QTest::keyClick(window, Qt::Key_Escape);
  require(QTest::qWaitFor([&] { return !context->property("visible").toBool(); }), "Dismiss pointer menu");
  window->resize(924, 484);
  QTest::qWait(100);
  click(window, actions);
  verifyShortcutMenu(window, context, actions);
  window->resize(924, 720);
  shortcuts->forceActiveFocus();
  QTest::keyClick(window, Qt::Key_Return);
  auto* editDialog = named(window, "shortcutEditor");
  auto* background = objectProperty(editDialog, "background");
  auto* conflictDialog = named(window, "conflictDialog");
  auto* reference = objectProperty(conflictDialog, "background");
  const auto popupColor = [reference] { return reference->property("fillColor").value<QColor>(); };
  const auto originalColor = popupColor();
  require(originalColor.isValid(), "Conflict popup color unavailable");
  for (const auto* name :
       {"shortcutEditor", "shortcutRecorder", "shortcutApplications", "shortcutCommand", "shortcutReset"}) {
    auto* sheet = named(window, name);
    auto* frame = objectProperty(sheet, "background");
    require(frame->property("surfaceRole") == reference->property("surfaceRole") &&
                frame->property("borderColor") == reference->property("borderColor") &&
                sheet->property("padding") == conflictDialog->property("padding") &&
                objectProperty(sheet, "header")->property("implicitHeight") ==
                    objectProperty(conflictDialog, "header")->property("implicitHeight") &&
                objectProperty(sheet, "footer")->property("implicitHeight") ==
                    objectProperty(conflictDialog, "footer")->property("implicitHeight"),
            name);
  }
  QFile schemeFile(qEnvironmentVariable("HOLONIGHT_APPEARANCE_FILE"));
  require(schemeFile.open(QIODevice::WriteOnly), "Cannot write disposable light scheme");
  schemeFile.write("version = 2\n[theme]\nscheme = 'holonight-light'\n");
  schemeFile.close();
  require(QTest::qWaitFor([&] { return popupColor() != originalColor; }), "Light scheme did not load");
  require(QTest::qWaitFor([&] { return background->property("fillColor").value<QColor>() == popupColor(); }, 1000),
          "Open shortcut editor did not follow the light scheme");
  capture(window, "edit-light");
  shortcutLabel(window, "shortcutAlternative-Super+r", "Super+R", "Super plus R");
  shortcutLabel(window, "shortcutAlternative-Super+F2", "Super+F2", "Super plus F2");
  invoke(named(window, "addShortcut"), "click");
  auto* recorder = named(window, "shortcutRecorder");
  require(QTest::qWaitFor([&] { return recorder->property("opened").toBool(); }), "Recorder did not open");
  capture(window, "record-light");
  auto* recorderBackground = objectProperty(recorder, "background");
  require(recorderBackground->property("fillColor").value<QColor>() == popupColor(), "Recorder opened in wrong scheme");
  require(schemeFile.open(QIODevice::WriteOnly), "Cannot restore disposable dark scheme");
  schemeFile.write("version = 2\n[theme]\nscheme = 'holonight-dark'\n");
  schemeFile.close();
  require(QTest::qWaitFor([&] {
            return popupColor() == originalColor &&
                   recorderBackground->property("fillColor").value<QColor>() == originalColor;
          }),
          "Open recorder did not follow the dark scheme");
  QTest::keyPress(window, Qt::Key_Meta);
  shortcutLabel(window, "shortcutPreview", "Super", "Super");
  QTest::keyRelease(window, Qt::Key_Meta);
  QTest::keyClick(window, Qt::Key_Escape);
  require(QTest::qWaitFor([&] { return !recorder->property("visible").toBool(); }), "Recorder did not cancel");
  invoke(named(window, "editShortcut-shell.launcher"), "click");
  require(background->property("fillColor").value<QColor>() == originalColor, "Editor reopened in wrong scheme");
  invoke(named(window, "addShortcut"), "click");
  require(QTest::qWaitFor([&] { return recorder->property("opened").toBool(); }), "Recorder did not reopen");
  QTest::keyClick(window, Qt::Key_T, Qt::ControlModifier | Qt::AltModifier);
  shortcutLabel(window, "shortcutPreview", "Ctrl+Alt+T", "Ctrl plus Alt plus T");
  require(recorder->property("candidate") == "Ctrl+Alt+t", "Capture must stay canonical");
  invoke(named(window, "manualShortcut"), "click");
  auto* key = named(window, "manualShortcutKey");
  set(key, "text", "XF86AudioMute");
  shortcutLabel(window, "shortcutPreview", "XF86AudioMute", "XF86AudioMute");
  invoke(named(window, "manualModifier-Super"), "click");
  auto* preview = shortcutItem(window, "shortcutPreview");
  set(key, "text", "s");
  shortcutLabel(window, "shortcutPreview", "Super+S", "Super plus S");
  require(QTest::qWaitFor([&] {
            auto* super = visibleText(preview, "Super");
            auto* letter = visibleText(preview, "S");
            return super && letter && !super->property("wrap").toBool() && !letter->property("wrap").toBool() &&
                   super->y() == letter->y() && letter->x() >= super->x() + super->width() &&
                   super->height() == letter->height();
          }),
          "Super+S must show two unbroken keycaps on one line");
  const auto longKey = QString("W").repeated(80);
  set(key, "text", longKey);
  require(QTest::qWaitFor([&] {
            auto* super = visibleText(preview, "Super");
            auto* cap = visibleText(preview, longKey);
            return super && cap && cap->implicitWidth() > preview->width() && cap->property("wrap").toBool() &&
                   cap->x() + cap->width() <= preview->width() && cap->y() >= super->y() + super->height() &&
                   cap->height() > super->height();
          }),
          "Oversized key name must wrap inside the preview below Super");
  set(key, "text", "space");
  shortcutLabel(window, "shortcutPreview", "Super+Space", "Super plus Space");
  set(key, "text", "Page_Up");
  shortcutLabel(window, "shortcutPreview", "Super+Page Up", "Super plus Page Up");
  invoke(named(window, "manualModifier-Shift"), "click");
  set(key, "text", "2");
  shortcutLabel(window, "shortcutPreview", "Super+Shift+2", "Super plus Shift plus 2");
  capture(window, "manual");
  require(editor->assign("shell.clipboard", "", "Super+Shift+F8", false).isEmpty(), "Prepare reassignment");
  set(key, "text", "F8");
  invoke(named(window, "applyShortcut"), "click");
  require(recorder->property("visible").toBool() && named(window, "applyShortcut")->property("text") == "Reassign",
          "Replacement needs approval");
  window->resize(924, 480);
  capture(window, "approval");
  auto* viewport = qobject_cast<QQuickItem*>(objectProperty(recorder, "contentItem"));
  require(QTest::qWaitFor([&] {
            const auto top = preview->mapToItem(viewport, QPointF()).y();
            return top >= 0 && top + preview->height() <= viewport->height();
          }),
          "Reassignment keycaps outside the compact recorder");
  window->resize(924, 720);
  invoke(named(window, "applyShortcut"), "click");
  require(QTest::qWaitFor([&] { return !recorder->property("visible").toBool() && shortcuts->hasActiveFocus(); }),
          "Apply manual assignment and restore focus");
  set(shortcutSearch, "text", "");
  if (!qEnvironmentVariableIsEmpty("HOLONIGHT_SHORTCUT_CAPTURES")) {
    require(schemeFile.open(QIODevice::WriteOnly), "Switch to light shortcuts");
    schemeFile.write("version = 2\n[theme]\nscheme = 'holonight-light'\n");
    schemeFile.close();
    require(QTest::qWaitFor([&] { return popupColor() != originalColor; }), "Light shortcut list");
    capture(window, "page-light");
    window->resize(1244, 800);
    capture(window, "wide-light");
    window->resize(924, 720);
    require(schemeFile.open(QIODevice::WriteOnly), "Restore dark shortcuts");
    schemeFile.write("version = 2\n[theme]\nscheme = 'holonight-dark'\n");
    schemeFile.close();
    require(QTest::qWaitFor([&] { return popupColor() == originalColor; }), "Dark shortcut list");
  }
  verifyShortcutScroll(window, shortcuts);
  auto choose = [&](const QString& title) {
    invoke(named(window, "createShortcut"), "click");
    auto* item = visibleText(window->contentItem(), title);
    require(item, "Creation menu");
    invoke(item, "click");
  };
  choose("Launch application");
  auto* appSearch = qobject_cast<QQuickItem*>(named(window, "applicationSearch"));
  require(QTest::qWaitFor([&] { return appSearch->hasActiveFocus() && editor->applications().size() == 2; }),
          "Application helper");
  capture(window, "apps");
  set(appSearch, "text", "sample");
  QTest::keyClick(window, Qt::Key_Down);
  QTest::keyClick(window, Qt::Key_Return);
  require(QTest::qWaitFor([&] { return editDialog->property("opened").toBool(); }), "Application assignment");
  invoke(editDialog, "close");
  choose("Run custom command");
  auto* next = named(window, "shortcutCommandNext");
  invoke(next, "click");
  require(named(window, "shortcutCommand")->property("visible").toBool(), "Invalid command accepted");
  set(named(window, "shortcutCommandName"), "text", "Lnchr");
  set(named(window, "shortcutCommandLine"), "text", "echo example");
  capture(window, "command");
  invoke(next, "click");
  require(QTest::qWaitFor([&] { return editDialog->property("opened").toBool(); }), "Command assignment");
  invoke(editDialog, "close");
  set(filter, "currentIndex", 5);
  require(count() == 4, "Custom filter should include application and command");
  set(shortcutSearch, "text", "lnchr");
  verifyFilteredShortcutSearch(shortcutPage, filter, shortcuts);
  set(filter, "currentIndex", 5);
  set(shortcutSearch, "text", "");
  invoke(named(window, "resetShortcutProfile"), "click");
  auto* reset = named(window, "shortcutReset");
  require(reset->property("visible").toBool(), "Reset confirmation");
  capture(window, "reset");
  invoke(named(window, "confirmShortcutReset"), "click");
  require((count() == 0) && editor->managed(), "Profile reset");
  invoke(management, "click");
  verifyShortcutConflicts(window, editor);
}
void verifyConflictAndLayouts(QQuickWindow* window, QObject* coordinator, bool holonight, const QVariantList& pages,
                              const auto& page) {
  // Force a revision conflict before validation or adapter invocation. Only the
  // disposable appearance file is touched; no save reaches the native adapter.
  QFile appearance_file(qEnvironmentVariable("HOLONIGHT_APPEARANCE_FILE"));
  require(appearance_file.open(QIODevice::WriteOnly), "Cannot create disposable external revision");
  appearance_file.write("version = 2\n# external test revision\n[typography]\nui_size = 20\n");
  appearance_file.close();
  invoke(coordinator, "save");
  require(coordinator->property("conflictDomain").toString() == QStringLiteral("Appearance"),
          "Missing appearance conflict");
  QObject* dialog = nullptr;
  for (auto* child : window->findChildren<QObject*>()) {
    if (child->property("modal").toBool() && child->property("visible").toBool()) {
      dialog = child;
      break;
    }
  }
  require(dialog != nullptr, "Conflict dialog did not open");
  require(QTest::qWaitFor([&] { return dialog->property("opened").toBool(); }), "Conflict dialog transition");
  origin(dialog, holonight ? QStringLiteral("/QtQuick/Controls/Basic/Dialog.qml")
                           : QStringLiteral("/QtQuick/Controls/Fusion/Dialog.qml"));
  require(objectProperty(dialog, "background")->property("surfaceRole").isValid(),
          "Conflict frame lost Core appearance");
  const auto appearanceConflict = coordinator->property("conflicts").toList().first().toMap();
  const auto summary = QString("Before: %1\nExternal: %2\nPending: %3")
                           .arg(appearanceConflict["baseline"].toString(), appearanceConflict["disk"].toString(),
                                appearanceConflict["pending"].toString());
  require(visibleText(qobject_cast<QQuickItem*>(objectProperty(dialog, "contentItem")), summary) != nullptr,
          "Appearance conflict changed");
  invoke(coordinator, "cancelConflict");
  invoke(dialog, "close");
  require(coordinator->property("conflictDomain").toString().isEmpty(), "Conflict cancel");
  require(coordinator->property("isDirty").toBool(), "Conflict cancel discarded edits");
  QIcon::setFallbackSearchPaths({qEnvironmentVariable("XDG_DATA_HOME") + "/icons"});
  // Include pages normally hidden without AccountsService or a compositor.
  QList<QByteArray> layoutPages{"profile", "displays"};
  for (const auto& entry : pages) {
    layoutPages.append(entry.toMap()["key"].toByteArray());
  }
  for (const auto& key : layoutPages) {
    auto* current = qobject_cast<QQuickItem*>(page(key.constData()));
    for (int width : {924, 1244}) {
      window->resize(width, 800);
      require(QTest::qWaitFor([&] {
                const auto navWidth = named(window, "settingsNavFrame")->property("width").toReal();
                return current->width() == width - navWidth;
              }),
              "Page must fill the space beside navigation");
    }
  }
}
void verify(QQuickWindow* window) {
  require(QTest::qWaitForWindowExposed(window), "Settings window was not exposed");
  const bool holonight = qEnvironmentVariable("QT_QUICK_CONTROLS_STYLE") != QStringLiteral("Fusion");
  const QString style = holonight ? QStringLiteral("/Holonight/") : QStringLiteral("/QtQuick/Controls/Fusion/");
  const auto pages = named(window, "settingsNavPanel")->property("pages").value<QJSValue>().toVariant().toList();
  require(!pages.isEmpty(), "Settings navigation is missing");
  for (const auto& entry : pages) {
    require(entry.toMap().value(QStringLiteral("key")).toString() != QStringLiteral("profile"),
            "Profile navigation must be hidden without AccountsService");
  }
  auto* stack = named(window, "settingsContentStack");
  auto* appearance = objectProperty(window, "appearanceModel");
  auto* shell = objectProperty(window, "shellModel");
  auto* coordinator = objectProperty(window, "saveCoordinator");
  const auto page = [&](const char* key) {
    set(window, "currentPage", QString::fromLatin1(key));
    require(QTest::qWaitFor(
                [&] {
                  auto* current = stack->property("currentItem").value<QObject*>();
                  return current != nullptr &&
                         current->objectName() == QStringLiteral("contentPage-") + QString::fromLatin1(key) &&
                         !stack->property("busy").toBool();
                },
                3000),
            "Page transition did not complete");
    QTextStream(stdout) << "PAGE " << key << '\n';
    return objectProperty(stack, "currentItem");
  };

  require(window->findChild<QObject*>("settingsPreviewFrame") == nullptr, "Generic preview still present");
  const auto available = window->screen()->availableSize();
  require(window->size() == QSize(1244, 800).boundedTo(available), "Initial Settings size");
  require(window->minimumWidth() == std::min(924, available.width()), "Settings minimum width");
  window->resize(1244, 800);
  auto* search = qobject_cast<QQuickItem*>(named(window, "settingsSearch"));
  auto* nav_list = named(window, "navPageList");
  auto* footer = named(window, "settingsFooter");
  search->forceActiveFocus();
  set(search, "text", QStringLiteral("missing page"));
  require(nav_list->property("count").toInt() == 0, "Empty search");
  set(search, "text", QStringLiteral("BLUe"));
  require(nav_list->property("count").toInt() == 1 && window->property("currentPage") == "appearance",
          "Filtering changed the active page");
  QTest::keyClick(window, Qt::Key_Return);
  require(window->property("currentPage") == "bluetooth", "Search activation");
  page("bluetooth");
  require(!footer->property("visible").toBool(), "Clean Bluetooth footer");
  require(!named(window, "settingsContentHeader")->property("visible").toBool(), "Duplicate Bluetooth header");
  require(QMetaObject::invokeMethod(window, "requestPage", Q_ARG(QString, QStringLiteral("appearance"))),
          "External activation");
  require(window->property("currentPage") == "appearance", "Filter blocked external activation");
  page("appearance");
  search->forceActiveFocus();
  set(search, "text", QStringLiteral("a"));
  QTest::keyClick(window, Qt::Key_Down);
  require(nav_list->property("currentIndex").toInt() == 1, "Search cursor");
  auto* candidate = objectProperty(nav_list, "currentItem");
  require(candidate->property("keyboardCursor").toBool() && !candidate->property("selected").toBool(),
          "Search candidate should have only the keyboard cursor");
  QTest::keyClick(window, Qt::Key_Up);
  auto* active = objectProperty(nav_list, "currentItem");
  require(active->property("keyboardCursor").toBool() && active->property("selected").toBool(),
          "Checked page should retain the keyboard cursor");
  require(objectProperty(active, "leadingItem")->property("resolvedColor") == active->property("contentForeground"),
          "Checked page icon foreground");
  QTest::keyClick(window, Qt::Key_Escape);
  require(nav_list->property("count").toInt() == pages.size(), "Escape did not restore navigation");

  page("notifications");
  verifyNotifications(window);

  page("trash");
  auto* retention = named(window, "trashRetentionEnabled");
  auto* days = named(window, "trashRetentionDays");
  require(!retention->property("checked").toBool() && days->property("value").toInt() == 7, "Trash defaults");
  click(window, retention);
  set(days, "value", 14);
  invoke(days, "valueModified");
  require(coordinator->property("isDirty").toBool(), "Trash edits did not enable Save");
  page("notifications");
  require(footer->property("visible").toBool(), "Pending edits need Save");
  click(window, named(window, "saveButton"));
  page("trash");
  retention = named(window, "trashRetentionEnabled");
  const auto policy = holonightd::trash::readPolicy(holonightd::trash::policyPath());
  require(policy && policy->enabled && policy->retention_days == 14, "Trash Save did not write the policy");
  click(window, retention);
  click(window, named(window, "discardChangesButton"));
  require(retention->property("checked").toBool(), "Trash Discard did not reload the policy");
  require(!coordinator->property("isDirty").toBool(), "Trash Discard left unsaved edits");

  page("appearance");
  const bool show_titlebar = qEnvironmentVariable("XDG_CURRENT_DESKTOP") == "labwc";
  require(named(window, "titlebarSectionFrame")->property("visible").toBool() == show_titlebar, "Titlebar visibility");
  if (show_titlebar) {
    auto* model = objectProperty(coordinator, "titlebar");
    require(QTest::qWaitFor([&] { return model->property("editable").toBool(); }), "Titlebar unavailable");
    auto* close = qobject_cast<QQuickItem*>(named(window, "titlebarButton-close"));
    require((close != nullptr) && close->isEnabled(), "Missing Close button");
    auto* accessible = QAccessible::queryAccessibleInterface(close);
    require((accessible != nullptr) && accessible->text(QAccessible::Name).contains("Close"),
            "Missing accessible label");
    auto* current = objectProperty(stack, "currentItem");
    set(current, "contentY", close->mapToScene({}).y() - (window->height() / 2));
    QTest::qWait(60);
    auto* add = qobject_cast<QQuickItem*>(named(window, "titlebarAddLeft"));
    const auto start = close->mapToScene(close->boundingRect().center()).toPoint();
    const auto end = add->mapToScene(add->boundingRect().center()).toPoint();
    QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, start);
    for (int step = 1; step <= 10; ++step) {
      QTest::mouseMove(window, start + (end - start) * step / 10, 15);
    }
    QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, end);
    require(QTest::qWaitFor([&] { return model->property("left").toStringList().contains("close"); }, 1000),
            "Titlebar drag failed");
    close = qobject_cast<QQuickItem*>(named(window, "titlebarButton-close"));
    close->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window, Qt::Key_Delete);
    require(model->property("available").toStringList().contains("close"), "Keyboard removal failed");
    add->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window, Qt::Key_Space);
    QTest::qWait(150);
    QTest::keyClick(window, Qt::Key_Down);
    QTest::keyClick(window, Qt::Key_Return);
    require(QTest::qWaitFor([&] { return model->property("left").toStringList().size() == 2; }, 1000),
            "Keyboard add failed");
    page("about");
    page("appearance");
    require(model->property("right").toStringList().size() == 2, "Lost titlebar draft");
    invoke(coordinator, "discard");
    require(QTest::qWaitFor([&] { return model->property("editable").toBool(); }), "Titlebar discard");
    require(named(window, "titlebarPreview-close")->property("visible").toBool(), "Preview did not restore Close");
  }
  origin(named(window, "saveButton"), style + "Button.qml");
  origin(named(window, "settingsNavFrame"), QStringLiteral("/Holonight/Controls/HnSurfaceFrame.qml"));
  origin(named(window, "settingsContentHeaderTitle"), QStringLiteral("/Holonight/Controls/HnPanelHeader.qml"));
  auto* mode_switch = named(window, "darkModeSwitch");
  origin(mode_switch, style + "Switch.qml");
  require(mode_switch->property("sizeRole").isValid() == holonight, "Switch size-role compatibility");
  if (holonight) {
    require(mode_switch->property("sizeRole").toInt() == 2, "Switch must retain Large size role");
    require(mode_switch->property("implicitHeight").toReal() > 0, "Switch geometry");
  }
  set(appearance, "themeMode", QStringLiteral("light"));
  require(!mode_switch->property("checked").toBool(), "Switch model binding");
  set(mode_switch, "checked", true);
  invoke(mode_switch, "toggled");
  require(appearance->property("themeMode").toString() == QStringLiteral("dark"), "Switch editor binding");
  set(appearance, "uiFontSize", 17);
  auto* font_slider = named(window, "uiFontSizeSlider");
  origin(font_slider, style + "Slider.qml");
  require(font_slider->property("value").toInt() == 17, "Font slider model binding");
  set(font_slider, "value", 19);
  invoke(font_slider, "moved");
  require(appearance->property("uiFontSize").toInt() == 19, "Font slider editor binding");
  auto* font_combo = named(window, "uiFontCombo");
  require(font_combo->property("count").toInt() > 0, "Font ComboBox model");
  origin(font_combo, QStringLiteral("/Holonight/Controls/HnIconComboBox.qml"));
  auto* swatch = named(window, "themeFamilyCard");
  require(swatch->property("surfaceColor").isValid() && swatch->property("accentColor").isValid(),
          "Custom swatch painting tokens");
  // Keep popup overflow deterministic even on CI systems with very few fonts.
  QVariantList font_rows;
  for (int index = 0; index < 40; ++index) {
    font_rows.append(QVariantMap{{QStringLiteral("display"), QStringLiteral("Test Font %1").arg(index)}});
  }
  set(font_combo, "model", font_rows);
  set(font_combo, "currentIndex", 0);
  auto* popup = objectProperty(font_combo, "popup");
  invoke(popup, "open");
  require(QTest::qWaitFor([&] { return popup->property("opened").toBool(); }), "Font popup did not open");
  auto* list = objectProperty(popup, "contentItem");
  require(list->property("contentHeight").toReal() > list->property("height").toReal(), "Font popup overflow");
  set(list, "contentY", 30.0);
  require(list->property("contentY").toReal() > 0, "Font popup scrolling");
  set(font_combo, "currentIndex", 12);
  require(QMetaObject::invokeMethod(font_combo, "activated", Q_ARG(int, 12)), "Font selection signal");
  require(appearance->property("uiFont").toString() == QStringLiteral("Test Font 12"), "Font selection binding");
  invoke(popup, "close");
  require(QTest::qWaitFor([&] { return !popup->property("visible").toBool(); }), "Font popup did not close");

  auto* scrolling_page = objectProperty(stack, "currentItem");
  set(scrolling_page, "contentY", 0.0);
  click(window, named(window, "appearanceOverrideToggle"));
  require(named(window, "appearanceOverridePanel")->property("expanded").toBool(), "Overrides did not expand");
  require(QTest::qWaitFor([&] {
            return scrolling_page->property("contentHeight").toReal() > scrolling_page->property("height").toReal();
          }),
          "Expanded Appearance layout");
  scrollAppearance(window, scrolling_page);
  const auto navigate = [&](const char* key) {
    const QByteArray name = QByteArray("navDelegate-") + key;
    click(window, named(window, name.constData()));
    require(QTest::qWaitFor(
                [&] {
                  auto* current = stack->property("currentItem").value<QObject*>();
                  return current &&
                         current->objectName() == QStringLiteral("contentPage-") + QString::fromLatin1(key) &&
                         !stack->property("busy").toBool();
                },
                3000),
            "Navigation click transition did not complete");
    QTextStream(stdout) << "PAGE " << key << '\n';
  };
  navigate("bar");
  navigate("appearance");
  scrolling_page = objectProperty(stack, "currentItem");
  if (!named(window, "appearanceOverridePanel")->property("expanded").toBool()) {
    set(scrolling_page, "contentY", 0.0);
    click(window, named(window, "appearanceOverrideToggle"));
  }
  scrollAppearance(window, scrolling_page);
  navigate("bar");
  verifyBarAndWeather(window, stack, shell, style, page);
  verifyShortcuts(window, stack, page);
  page("keybindings");
  auto* navigation = named(window, "navigationStyleSelector");
  origin(navigation, style + "ComboBox.qml");
  require(navigation->property("currentIndex").toInt() == 0, "Navigation must default to Standard");
  set(navigation, "currentIndex", 1);
  require(QMetaObject::invokeMethod(navigation, "activated", Q_ARG(int, 1)), "Navigation activation");
  require(shell->property("navigationStyle").toString() == QStringLiteral("vim-navigation"),
          "Navigation selector did not stage Vim");
  invoke(named(window, "resetNavigationStyle"), "clicked");
  require(navigation->property("currentIndex").toInt() == 0, "Navigation reset did not restore Standard");

  page("integrations");
  origin(named(window, "refreshIntegrationsButton"), style + "Button.qml");
  page("bluetooth");

  require(named(window, "bluetoothPower") != nullptr, "Bluetooth power control missing");
  page("audio");
  require(!objectProperty(window, "audioController")->property("available").toBool(),
          "Audio endpoint must be unavailable");
  page("about");

  page("bluetooth");
  require(footer->property("visible").toBool(), "Pending changes unavailable on Bluetooth");
  verifyConflictAndLayouts(window, coordinator, holonight, pages, page);

  auto* fileTypes = page("fileTypes");
  // The acceptance runner isolates XDG_DATA_DIRS from the system MIME database.
  auto* typeModel = objectProperty(fileTypes, "editModel");
  QString error;
  require(QMetaObject::invokeMethod(typeModel, "edit", Q_RETURN_ARG(QString, error),
                                    Q_ARG(QString, QStringLiteral("application/x-hn-test")),
                                    Q_ARG(QString, QStringLiteral("Test document")), Q_ARG(QString, QString()),
                                    Q_ARG(QString, QStringLiteral("*.hntest")), Q_ARG(bool, true)) &&
              error.isEmpty(),
          "Stage a test file type");
  set(named(fileTypes, "fileTypeSearch"), "text", ".hntest");
  auto* typeList = named(fileTypes, "fileTypeList");
  require(QTest::qWaitFor([&] { return typeList->property("count").toInt() > 0; }), "File type search");
  auto* typeDialog = named(fileTypes, "fileTypeSettings");
  qobject_cast<QQuickItem*>(typeList)->forceActiveFocus(Qt::TabFocusReason);
  QTest::keyClick(window, Qt::Key_Return);
  require(QTest::qWaitFor([&] { return typeDialog->property("visible").toBool(); }), "Open file type with Enter");
  require(fileTypes->property("selected").toString() == "application/x-hn-test", "File type details");
  QTest::keyClick(window, Qt::Key_Escape);
  require(QTest::qWaitFor([&] { return !typeDialog->property("visible").toBool(); }), "Close file type with Escape");
  require(QMetaObject::invokeMethod(typeModel, "resetType", Q_ARG(QString, QStringLiteral("application/x-hn-test"))),
          "Reset test file type");
  QFile mappings(QStringLiteral("/proc/self/maps"));
  require(mappings.open(QIODevice::ReadOnly), "Cannot inspect plugin mappings");
  QTextStream(stdout) << "MAPS_BEGIN\n" << mappings.readAll() << "MAPS_END\nACCEPTANCE_OK\n";
}
void verifyKeyboard(QQuickWindow* window) {
  require(QTest::qWaitForWindowExposed(window), "Settings window was not exposed");
  auto* coordinator = objectProperty(window, "saveCoordinator");
  auto* keyboard = objectProperty(coordinator, "keyboard");
  set(window, "currentPage", "keybindings");
  QTest::qWait(400);
  require(named(window, "navigationStyleSelector")->property("visible").toBool(), "Navigation style hidden");
  auto* add = named(window, "addKeyboardLayout");
  if (qEnvironmentVariableIntValue("HOLONIGHT_KEYBOARD_ACCEPTANCE") == 0) {
    require(!add->property("visible").toBool(), "Unexpected keyboard controls");
    return;
  }
  require(QTest::qWaitFor([&] { return add->property("visible").toBool(); }), "Missing keyboard controls");
  const auto count = [&] { return keyboard->property("names").toStringList().size(); };
  require(count() == 2 && !coordinator->property("isDirty").toBool(), "Initial layouts");
  click(window, add);
  QTest::qWait(250);
  for (char key : QByteArray("ukrainian")) {
    QTest::keyClick(window, key);
  }
  QTest::keyClick(window, Qt::Key_Return);
  require(QTest::qWaitFor([&] { return count() == 3; }), "Search and add");
  QTest::qWait(300);
  invoke(coordinator, "discard");
  require(QTest::qWaitFor([&] { return count() == 2 && !coordinator->property("isBusy").toBool(); }), "Discard");
  set(keyboard, "initial", 1);
  set(keyboard, "scope", 1);
  invoke(coordinator, "save");
  require(QTest::qWaitFor([&] { return !coordinator->property("isBusy").toBool(); }), "Save pending");
  require(!coordinator->property("isDirty").toBool() && keyboard->property("initial").toInt() == 1 &&
              keyboard->property("scope").toInt() == 1,
          "Keyboard preferences were not saved");
}

void verifyDisplays(QQuickWindow* window) {
  auto* nav = named(window, "settingsNavPanel");
  const bool supported = qEnvironmentVariableIntValue("HOLONIGHT_DISPLAY_ACCEPTANCE") == 1;
  if (!supported) {
    QTest::qWait(350);
    require(!nav->property("displaysAvailable").toBool(), "Unexpected Displays page");
    return;
  }
  require(QTest::qWaitFor([&] { return nav->property("displaysAvailable").toBool(); }), "Missing Displays page");
  set(window, "currentPage", "displays");
  QTest::qWait(350);
  require(!named(window, "displayResolution")->property("enabled").toBool(), "Headless resolution editable");
  require(!named(window, "displayRefresh")->property("enabled").toBool(), "Headless refresh editable");
  auto* scale = named(window, "displayScale");
  require(scale->property("count").toInt() == 13, "Missing scale presets");
  // Only exercise compositor writes in the disposable headless harness.
  if (qEnvironmentVariableIsSet("HOLONIGHT_DISPLAY_RENDER")) {
    for (double factor : {1., 1.25, 1.5, 2., 1.}) {
      const QString mode = factor == 1. ? "1280x720" : "2560x1600";
      const QString offset = QString::number(static_cast<int>((factor == 1. ? 1280 : 2560) / factor)) + ",0";
      require(QProcess::execute("wlr-randr",
                                {
                                    "--output",
                                    "HEADLESS-2",
                                    "--custom-mode",
                                    mode,
                                    "--scale",
                                    QString::number(factor),
                                    "--pos",
                                    "0,0",
                                    "--output",
                                    "HEADLESS-1",
                                    "--custom-mode",
                                    mode,
                                    "--scale",
                                    QString::number(factor),
                                    "--pos",
                                    offset,
                                }) == 0,
              "Cannot set headless scale");
      require(QTest::qWaitFor([&] { return qFuzzyCompare(window->devicePixelRatio(), factor); }),
              "Missing scale event");
      QTest::qWait(250);
      const auto image = window->grabWindow();
      require(!image.isNull() && scale->property("visible").toBool(), "Display controls did not render");
      qInfo() << "Rendered Displays" << factor << image.size();
    }
  }
  auto* tile = qobject_cast<QQuickItem*>(named(window, "displayTile-1"));
  require((tile != nullptr) && tile->isVisible(), "Invisible output");
  click(window, tile);
  QTest::keyClick(window, Qt::Key_Down);
  auto* apply = named(window, "applyArrangement");
  require(apply->property("enabled").toBool(), "Keyboard move failed");
  QTest::keyClick(window, Qt::Key_Escape);
  require(!apply->property("enabled").toBool(), "Escape did not cancel");
  if (qEnvironmentVariableIsSet("HOLONIGHT_DISPLAY_RENDER")) {
    auto* page = named(window, "contentPage-displays");
    auto* model = objectProperty(page, "arrangement");
    const auto monitors = model->property("monitors").toList();
    const auto host = window->screen()->name();
    const int index = monitors.first().toMap()["name"].toString() == host ? 0 : 1;
    require(monitors.at(index).toMap()["name"].toString() == host, "Cannot identify Settings monitor");
    set(model, "selected", index);
    auto* toggle = qobject_cast<QQuickItem*>(named(window, "displayEnabled"));
    require((toggle != nullptr) && toggle->isVisible() && toggle->isEnabled(), "Missing enablement switch");
    toggle->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window, Qt::Key_Space);
    auto* enable = qobject_cast<QQuickItem*>(named(window, (index != 0) ? "enableDisplay-1" : "enableDisplay-0"));
    require((enable != nullptr) && enable->isVisible() && !scale->property("enabled").toBool(),
            "Disabled display controls");
    enable->forceActiveFocus(Qt::TabFocusReason);
    QTest::keyClick(window, Qt::Key_Space);
    require(!enable->isVisible() && !apply->property("enabled").toBool(), "Keyboard enable failed");
    QTest::keyClick(window, Qt::Key_Space);
    set(model, "selected", 1 - index);
    require(!toggle->isEnabled(), "Last screen can be disabled");
    invoke(model, "apply");
    require(QTest::qWaitFor([&] {
              return QGuiApplication::screens().size() == 1 && window->screen()->name() != host &&
                     window->isExposed() && named(window, "revertArrangement")->property("visible").toBool();
            }),
            "Settings confirmation did not follow the active screen");
    click(window, named(window, "revertArrangement"));
    require(
        QTest::qWaitFor([&] { return QGuiApplication::screens().size() == 2 && model->property("editable").toBool(); }),
        "Disable preview did not revert");
    click(window, tile);
  }
  const auto originalSize = window->size();
  window->resize(420, originalSize.height());
  QTest::qWait(200);
  require(QMetaObject::invokeMethod(scale, "activated", Q_ARG(int, 3)), "Select 125%");
  auto* page = named(window, "contentPage-displays");
  auto* model = objectProperty(page, "arrangement");
  require(model->property("canApply").toBool(), "Scale did not produce valid layout");
  invoke(model, "apply");
  require(QTest::qWaitFor([&] { return named(window, "compactRevert")->property("visible").toBool(); }),
          "Missing compact confirmation");
  auto* compact = qobject_cast<QQuickItem*>(named(window, "compactRevert"))->window();
  require((compact != nullptr) && compact != window, "Confirmation must fit independently");
  require(QTest::qWaitForWindowActive(compact), "Compact confirmation did not activate");
  QTest::keyClick(compact, Qt::Key_Escape);
  require(QTest::qWaitFor([&] { return model->property("editable").toBool(); }), "Compact Escape failed");
  window->resize(originalSize);
  QTest::qWait(250);
  const auto center = tile->mapToScene(tile->boundingRect().center()).toPoint();
  QTest::mousePress(window, Qt::LeftButton, Qt::NoModifier, center);
  QTest::mouseMove(window, center + QPoint(3, 40));
  QTest::mouseRelease(window, Qt::LeftButton, Qt::NoModifier, center + QPoint(3, 40));
  click(window, apply);
  QTest::qWait(350);
  click(window, named(window, "revertArrangement"));
  QTest::qWait(350);
  require(!apply->property("enabled").toBool(), "Revert failed");
  click(window, tile);
  QTest::keyClick(window, Qt::Key_Down);
  click(window, apply);
  QTest::qWait(350);
  click(window, named(window, "keepArrangement"));
  QTest::qWait(350);
  require(!apply->property("enabled").toBool(), "Keep left a dirty draft");
  click(window, named(window, "resetArrangement"));
  click(window, apply);
  QTest::qWait(350);
  click(window, named(window, "keepArrangement"));
  QTest::qWait(350);
}
}  // namespace

int main(int argc, char* argv[]) {
  SettingsApplication app(argc, argv);
  try {
    require(app.shouldRun(), "Settings did not become primary");
    QQuickWindow* window = nullptr;
    require(QTest::qWaitFor([&] {
              for (auto* candidate : QGuiApplication::allWindows()) {
                if (candidate->title() == QStringLiteral("HoloNight Settings")) {
                  window = qobject_cast<QQuickWindow*>(candidate);
                  return window != nullptr;
                }
              }
              return false;
            }),
            "Settings window missing");
    if (qEnvironmentVariableIsSet("HOLONIGHT_KEYBOARD_ACCEPTANCE")) {
      verifyKeyboard(window);
    } else if (qEnvironmentVariableIsSet("HOLONIGHT_DISPLAY_ACCEPTANCE")) {
      verifyDisplays(window);
    } else if (qEnvironmentVariableIsSet("HOLONIGHT_WEATHER_ACCEPTANCE")) {
      verifyWeather(window);
    } else if (qEnvironmentVariableIsSet("HOLONIGHT_CALENDAR_ACCEPTANCE")) {
      verifyCalendar(window);
    } else {
      verify(window);
    }
  } catch (const std::exception& error) {
    QTextStream(stderr) << "ACCEPTANCE_FAILED: " << error.what() << '\n';
    return 1;
  }
  return 0;
}

#include "settings_controls_acceptance.moc"
