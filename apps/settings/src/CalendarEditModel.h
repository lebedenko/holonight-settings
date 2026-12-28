// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
#pragma once

#include <QObject>
#include <QVariantMap>
#include <QtQml/qqml.h>

#include <functional>
#include <holonight/config/document.h>

class CalendarEditModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("Owned by the preferences file service")
  Q_PROPERTY(QVariantList accounts READ accounts NOTIFY changed)
  Q_PROPERTY(QVariantMap statuses MEMBER statuses_ NOTIFY statusChanged)
  Q_PROPERTY(bool testing MEMBER testing_ NOTIFY testingChanged)
 public:
  CalendarEditModel();
  struct Keyring {
    std::function<bool(const QString&, const QString&)> store;
    std::function<bool(const QString&)> clear;
  };
  explicit CalendarEditModel(Keyring keyring);
  void read(const HoloNight::Config::DocumentSnapshot& snapshot, bool discard);
  [[nodiscard]] bool dirty() const { return draft_ != original_; }
  [[nodiscard]] QVariantList accounts() const;
  [[nodiscard]] QVariantList conflicts() const;
  void resolve(const QString& key, bool keep);
  HoloNight::Config::SaveResult save(const QString& path, const HoloNight::Config::EditBatch& edits,
                                     const HoloNight::Config::DocumentSchema& schema);
  Q_INVOKABLE void setColor(const QString& key, const QString& id, const QString& color);
  Q_INVOKABLE QString indicatorColor(const QString& value, const QString& background) const;
  Q_INVOKABLE QVariantMap editor(const QString& key) const;
  Q_INVOKABLE QString apply(const QString& key, const QVariantMap& fields);
  Q_INVOKABLE void remove(const QString& key);
  Q_INVOKABLE void probe(const QString& key, const QVariantMap& fields);
  Q_INVOKABLE void cancelProbe();
  Q_INVOKABLE void sync(const QString& key);
  static QString normalizeUrl(QString url, bool dav);
 Q_SIGNALS:
  void changed();
  void statusChanged();
  void testingChanged();
  void tested(const QString& error, const QStringList& names);
 private Q_SLOTS:
  void refresh();

 private:
  using Accounts = QMap<QString, QVariantMap>;
  Keyring keyring_;
  Accounts original_, draft_, disk_;
  QMap<QString, HoloNight::Config::TableFields> baseline_, latest_;
  QVariantMap statuses_;
  QMap<QString, QVariantList> discovered_;
  QVariantList collections(const QString& key) const;
  QVariantList probe_collections_;
  bool testing_{false};
  int probe_id_{0};
  int refresh_id_{0};
};
