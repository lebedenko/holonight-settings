// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors

#pragma once

#include <QDBusConnection>
#include <QImage>
#include <QObject>
#include <QQmlEngine>
#include <QTemporaryFile>
#include <QTimer>
#include <QUrl>
#include <QVariantList>

#include <memory>

class ProfileModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(bool available READ available NOTIFY changed)
  Q_PROPERTY(bool localAccount READ localAccount NOTIFY changed)
  Q_PROPERTY(QString userName READ userName NOTIFY changed)
  Q_PROPERTY(QString displayName READ displayName NOTIFY changed)
  Q_PROPERTY(bool hasAvatar READ hasAvatar NOTIFY avatarChanged)
  Q_PROPERTY(bool avatarDirty READ avatarDirty NOTIFY changed)
  Q_PROPERTY(bool nameSaving READ nameSaving NOTIFY changed)
  Q_PROPERTY(bool avatarSaving READ avatarSaving NOTIFY changed)
  Q_PROPERTY(QString nameError READ nameError NOTIFY changed)
  Q_PROPERTY(QString avatarError READ avatarError NOTIFY changed)

 public:
  explicit ProfileModel(QObject* parent = nullptr);
  explicit ProfileModel(const QDBusConnection& bus, QObject* parent = nullptr);
  ProfileModel(QDBusConnection bus, QString avatar_directory, QObject* parent = nullptr);

  [[nodiscard]] bool available() const { return available_; }
  [[nodiscard]] bool localAccount() const { return available_ && local_account_; }
  [[nodiscard]] QString userName() const { return user_name_; }
  [[nodiscard]] QString displayName() const { return display_name_; }
  [[nodiscard]] const QImage& avatarImage() const { return avatar_image_; }
  [[nodiscard]] bool hasAvatar() const { return !avatar_image_.isNull(); }
  [[nodiscard]] bool avatarDirty() const { return avatar_file_ != nullptr; }
  [[nodiscard]] bool nameSaving() const { return name_.saving; }
  [[nodiscard]] bool avatarSaving() const { return icon_.saving; }
  [[nodiscard]] QString nameError() const { return name_.error; }
  [[nodiscard]] QString avatarError() const { return icon_.error; }

  Q_INVOKABLE [[nodiscard]] QVariantList installedAvatars() const;
  Q_INVOKABLE void selectAvatar(const QUrl& file);
  Q_INVOKABLE void saveName(const QString& name);
  Q_INVOKABLE void saveAvatar();

 Q_SIGNALS:
  void changed();
  void avatarChanged();

 private Q_SLOTS:
  void refreshProfile();

 private:
  struct Edit {
    bool saving{false};
    QString error;
  };

  void setOwner(const QString& owner);
  void resolveAccount();
  void readSavedAvatar(const QString& path);
  void save(Edit& edit, const QString& method, const QString& value, std::shared_ptr<QTemporaryFile> file = {});

  QDBusConnection bus_;
  QString avatar_directory_;
  QTimer retry_;
  QString owner_;
  QString account_path_;
  quint64 generation_{0};
  quint64 read_request_{0};
  bool available_{false};
  bool local_account_{false};
  QString user_name_;
  QString display_name_;
  QImage avatar_image_;
  Edit name_;
  Edit icon_;
  std::shared_ptr<QTemporaryFile> avatar_file_;
};
