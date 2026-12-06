// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors

#include "ProfileModel.h"

#include <QDBusMessage>
#include <QDBusObjectPath>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QDir>
#include <QImageReader>
#include <QStandardPaths>

#include <unistd.h>

namespace {
constexpr int kReadTimeoutMs = 1000;
constexpr int kRetryMs = 5000;
constexpr int kSaveTimeoutMs = 120000;
constexpr int kAvatarSize = 256;
const auto kService = QStringLiteral("org.freedesktop.Accounts");
const auto kUserInterface = QStringLiteral("org.freedesktop.Accounts.User");
}  // namespace

ProfileModel::ProfileModel(QObject* parent) : ProfileModel(QDBusConnection::systemBus(), parent) {}

ProfileModel::ProfileModel(const QDBusConnection& bus, QObject* parent) : QObject(parent), bus_(bus) {
  if (!bus_.isConnected()) {
    return;
  }

  retry_.setSingleShot(true);
  retry_.setInterval(kRetryMs);
  connect(&retry_, &QTimer::timeout, this, [this] {
    if (account_path_.isEmpty()) {
      resolveAccount();
    } else {
      refreshProfile();
    }
  });

  auto* watcher = new QDBusServiceWatcher(kService, bus_, QDBusServiceWatcher::WatchForOwnerChange, this);
  connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this,
          [this](const QString&, const QString&, const QString& owner) { setOwner(owner); });

  auto message =
      QDBusMessage::createMethodCall(QStringLiteral("org.freedesktop.DBus"), QStringLiteral("/org/freedesktop/DBus"),
                                     QStringLiteral("org.freedesktop.DBus"), QStringLiteral("GetNameOwner"));
  message << kService;
  auto* pending = new QDBusPendingCallWatcher(bus_.asyncCall(message, kReadTimeoutMs), this);
  connect(pending, &QDBusPendingCallWatcher::finished, this, [this, pending] {
    const QDBusPendingReply<QString> reply = *pending;
    pending->deleteLater();
    if (generation_ == 0 && !reply.isError()) {
      setOwner(reply.value());
    }
  });
}

void ProfileModel::setOwner(const QString& owner) {
  ++generation_;
  retry_.stop();
  if (!account_path_.isEmpty()) {
    bus_.disconnect(owner_, account_path_, kUserInterface, QStringLiteral("Changed"), this, SLOT(refreshProfile()));
  }
  owner_ = owner;
  account_path_.clear();
  available_ = false;
  for (Edit* edit : {&name_, &icon_}) {
    if (edit->saving) {
      edit->saving = false;
      edit->error = tr("AccountsService disconnected during the save. Try again.");
    }
  }
  emit changed();
  if (!owner_.isEmpty()) {
    resolveAccount();
  }
}

void ProfileModel::resolveAccount() {
  auto message = QDBusMessage::createMethodCall(owner_, QStringLiteral("/org/freedesktop/Accounts"), kService,
                                                QStringLiteral("FindUserById"));
  message << static_cast<qlonglong>(getuid());
  auto* pending = new QDBusPendingCallWatcher(bus_.asyncCall(message, kReadTimeoutMs), this);
  connect(pending, &QDBusPendingCallWatcher::finished, this, [this, pending, generation = generation_] {
    const QDBusPendingReply<QDBusObjectPath> reply = *pending;
    pending->deleteLater();
    if (generation != generation_) {
      return;
    }
    if (reply.isError() || reply.value().path().isEmpty()) {
      retry_.start();
      return;
    }
    account_path_ = reply.value().path();
    bus_.connect(owner_, account_path_, kUserInterface, QStringLiteral("Changed"), this, SLOT(refreshProfile()));
    refreshProfile();
  });
}

void ProfileModel::refreshProfile() {
  if (account_path_.isEmpty()) {
    return;
  }
  retry_.stop();
  auto message = QDBusMessage::createMethodCall(
      owner_, account_path_, QStringLiteral("org.freedesktop.DBus.Properties"), QStringLiteral("GetAll"));
  message << kUserInterface;
  auto* pending = new QDBusPendingCallWatcher(bus_.asyncCall(message, kReadTimeoutMs), this);
  connect(pending, &QDBusPendingCallWatcher::finished, this,
          [this, pending, generation = generation_, request = ++read_request_] {
            const QDBusPendingReply<QVariantMap> reply = *pending;
            pending->deleteLater();
            if (generation != generation_ || request != read_request_) {
              return;
            }

            const auto properties = reply.isError() ? QVariantMap{} : reply.value();
            if (!properties.contains(QStringLiteral("UserName"))) {
              available_ = false;
              // Resolve again in case the daemon replaced the account object.
              bus_.disconnect(owner_, account_path_, kUserInterface, QStringLiteral("Changed"), this,
                              SLOT(refreshProfile()));
              account_path_.clear();
              retry_.start();
              emit changed();
              return;
            }

            available_ = true;
            user_name_ = properties.value(QStringLiteral("UserName")).toString();
            if (!name_.dirty) {
              display_name_ = properties.value(QStringLiteral("RealName")).toString();
            }
            if (!icon_.dirty) {
              avatar_ = QUrl::fromLocalFile(properties.value(QStringLiteral("IconFile")).toString());
              avatar_file_.reset();
              emit avatarRefreshed();
            }
            emit changed();
          });
}

void ProfileModel::setDisplayName(const QString& name) {
  if (name_.saving || display_name_ == name) {
    return;
  }
  display_name_ = name;
  name_.dirty = true;
  name_.error.clear();
  emit changed();
}

void ProfileModel::selectAvatar(const QUrl& file) {
  if (!available_ || icon_.saving) {
    return;
  }
  QImageReader reader(file.toLocalFile());
  reader.setDecideFormatFromContent(true);
  reader.setAutoTransform(true);
  const auto format = reader.format();
  if (!file.isLocalFile() || (format != "png" && format != "jpeg")) {
    icon_.error = tr("Choose a local PNG or JPEG image.");
    emit changed();
    return;
  }

  const QSize size = reader.size();
  if (size.width() > kAvatarSize || size.height() > kAvatarSize) {
    reader.setScaledSize(size.scaled(kAvatarSize, kAvatarSize, Qt::KeepAspectRatio).expandedTo(QSize(1, 1)));
  }
  const QImage image = reader.read();
  if (image.isNull()) {
    icon_.error = tr("The selected image could not be read.");
    emit changed();
    return;
  }

  // The daemon can have a private /tmp and reads this file as the caller.
  const QString runtime = QStandardPaths::writableLocation(QStandardPaths::RuntimeLocation);
  if (runtime.isEmpty()) {
    icon_.error = tr("The avatar preview could not be created.");
    emit changed();
    return;
  }
  auto preview =
      std::make_shared<QTemporaryFile>(QDir(runtime).filePath(QStringLiteral("holonight-avatar-XXXXXX.png")));
  if (!preview->open() || !image.save(preview.get(), "PNG") || !preview->flush()) {
    icon_.error = tr("The avatar preview could not be created.");
    emit changed();
    return;
  }
  preview->close();
  avatar_file_ = std::move(preview);
  avatar_ = QUrl::fromLocalFile(avatar_file_->fileName());
  icon_.dirty = true;
  icon_.error.clear();
  emit avatarRefreshed();
  emit changed();
}

void ProfileModel::saveName() { save(name_, QStringLiteral("SetRealName"), display_name_.trimmed()); }

void ProfileModel::saveAvatar() {
  if (avatar_file_) {
    save(icon_, QStringLiteral("SetIconFile"), avatar_file_->fileName(), avatar_file_);
  }
}

void ProfileModel::save(Edit& edit, const QString& method, const QString& value, std::shared_ptr<QTemporaryFile> file) {
  if (!available_ || !edit.dirty || edit.saving) {
    return;
  }
  edit.saving = true;
  edit.error.clear();
  auto message = QDBusMessage::createMethodCall(owner_, account_path_, kUserInterface, method);
  message.setInteractiveAuthorizationAllowed(true);
  message << value;
  auto* pending = new QDBusPendingCallWatcher(bus_.asyncCall(message, kSaveTimeoutMs), this);
  // The watcher owns a reference to the PNG until the daemon finishes using it.
  connect(pending, &QDBusPendingCallWatcher::finished, this,
          [this, pending, &edit, generation = generation_, file = std::move(file)] {
            const QDBusPendingReply<> reply = *pending;
            pending->deleteLater();
            if (generation != generation_) {
              return;
            }
            edit.saving = false;
            if (reply.isError()) {
              edit.error = tr("Could not save changes. %1").arg(reply.error().message());
            } else {
              edit.dirty = false;
              refreshProfile();
            }
            emit changed();
          });
  emit changed();
}
