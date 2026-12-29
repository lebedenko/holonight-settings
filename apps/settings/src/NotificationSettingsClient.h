// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QVariantMap>
#include <QtQml/qqml.h>

class NotificationSettingsClient : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(QVariantMap snapshot READ snapshot NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)

 public:
  explicit NotificationSettingsClient(QObject* parent = nullptr);
  [[nodiscard]] QVariantMap snapshot() const { return snapshot_; }
  [[nodiscard]] QString error() const { return error_; }
  Q_INVOKABLE void setEnabled(const QString& appName, bool enabled);
  Q_INVOKABLE void setUrgencyFilter(const QString& appName, int filter);

 public Q_SLOTS:
  void refresh();

 Q_SIGNALS:
  void changed();

 private:
  void update(const QString& method, const QVariantList& arguments);
  QVariantMap snapshot_;
  QString error_;
  quint64 generation_ = 0;
  quint64 request_ = 0;
};
