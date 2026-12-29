// SPDX-License-Identifier: GPL-3.0-or-later
#include "NotificationSettingsClient.h"

#include <QDBusConnection>
#include <QDBusMessage>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

#include <algorithm>

namespace {
constexpr auto kService = "org.holonight.Shell";
constexpr auto kPath = "/org/holonight/Shell/NotificationSettings1";
constexpr auto kInterface = "org.holonight.Shell.NotificationSettings1";

QDBusPendingCallWatcher* call(QObject* parent, const QString& method, const QVariantList& arguments = {}) {
  auto message = QDBusMessage::createMethodCall(kService, kPath, kInterface, method);
  message.setAutoStartService(false);
  message.setArguments(arguments);
  return new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(message, 5000), parent);
}

bool validSnapshot(const QJsonObject& data) {
  if (!data["rules"].isArray() || !data["daemonConflict"].isBool() || !data["daemonConflictOwner"].isString()) {
    return false;
  }
  return std::ranges::all_of(data["rules"].toArray(), [](const QJsonValue& value) {
    const auto rule = value.toObject();
    const int filter = rule["urgencyFilter"].toInt(-1);
    return !rule["appName"].toString().isEmpty() && rule["displayName"].isString() && rule["displayIcon"].isString() &&
           rule["enabled"].isBool() && filter >= 0 && filter <= 3;
  });
}
}  // namespace

NotificationSettingsClient::NotificationSettingsClient(QObject* parent) : QObject(parent) {
  auto bus = QDBusConnection::sessionBus();
  auto* watcher = new QDBusServiceWatcher(kService, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
  connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, [this] {
    ++generation_;
    snapshot_.clear();
    error_.clear();
    emit changed();
    refresh();
  });
  bus.connect(kService, kPath, kInterface, "Changed", this, SLOT(refresh()));
  refresh();
}

void NotificationSettingsClient::refresh() {
  auto* pending = call(this, "Snapshot");
  connect(pending, &QDBusPendingCallWatcher::finished, this, [this, pending, requestId = ++request_] {
    pending->deleteLater();
    if (requestId != request_) {
      return;
    }
    const QDBusPendingReply<QString> reply = *pending;
    const auto data = reply.isError() ? QJsonObject{} : QJsonDocument::fromJson(reply.value().toUtf8()).object();
    if (!validSnapshot(data)) {
      snapshot_.clear();
      error_ = tr("Notification settings are unavailable. Check that HoloNight Shell is running.");
    } else {
      if (snapshot_.isEmpty()) {
        error_.clear();
      }
      snapshot_ = data.toVariantMap();
    }
    emit changed();
  });
}

void NotificationSettingsClient::update(const QString& method, const QVariantList& arguments) {
  auto* pending = call(this, method, arguments);
  connect(pending, &QDBusPendingCallWatcher::finished, this, [this, pending, generation = generation_] {
    pending->deleteLater();
    if (generation != generation_) {
      return;
    }
    const QDBusPendingReply<bool> reply = *pending;
    error_ = reply.isError() || !reply.value() ? tr("Could not update notification settings.") : QString{};
    emit changed();
    refresh();
  });
}

void NotificationSettingsClient::setEnabled(const QString& appName, bool enabled) {
  update("SetEnabled", {appName, enabled});
}

void NotificationSettingsClient::setUrgencyFilter(const QString& appName, int filter) {
  update("SetUrgencyFilter", {appName, filter});
}
