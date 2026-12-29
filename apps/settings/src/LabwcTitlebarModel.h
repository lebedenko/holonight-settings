// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
#pragma once
#include "AppearanceAdapterClient.h"

class LabwcTitlebarModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("Owned by SettingsSaveCoordinator")
  Q_PROPERTY(QStringList left READ left NOTIFY changed)
  Q_PROPERTY(QStringList right READ right NOTIFY changed)
  Q_PROPERTY(QStringList available READ available NOTIFY changed)
  Q_PROPERTY(QString path READ path NOTIFY changed)
  Q_PROPERTY(bool editable READ editable NOTIFY changed)
  Q_PROPERTY(bool loading READ loading NOTIFY changed)
  Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
  Q_PROPERTY(bool conflict READ conflict NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)
 public:
  explicit LabwcTitlebarModel(QString executable = {});
  [[nodiscard]] QStringList left() const { return left_; }
  [[nodiscard]] QStringList right() const { return right_; }
  [[nodiscard]] QStringList available() const;
  [[nodiscard]] QString path() const { return path_; }
  [[nodiscard]] bool editable() const { return writable_ && !loading_ && !conflict(); }
  [[nodiscard]] bool loading() const { return loading_; }
  [[nodiscard]] bool dirty() const { return !baseline_.isEmpty() && layout() != baseline_; }
  [[nodiscard]] bool conflict() const { return !external_.isEmpty(); }
  [[nodiscard]] QString error() const { return error_; }
  [[nodiscard]] QVariantMap conflictRow() const;
  void resolve(bool keep);
  Q_INVOKABLE void refresh();
  void discard();
  void save();
  Q_INVOKABLE void place(const QString& buttonId, bool onRight, int index = -1);
  Q_INVOKABLE void remove(const QString& buttonId);
 Q_SIGNALS:
  void changed();
  void saved(const QString& result);

 private:
  [[nodiscard]] QString layout() const;
  void loadLayout(const QString& value);
  void receive(const AppearanceAdapterResponse& response);
  void fail(const QString& message);
  AppearanceAdapterClient client_;
  QStringList left_, right_;
  QString path_, baseline_, external_, external_path_, error_;
  bool loading_ = false, writable_ = false, saving_ = false, external_writable_ = false;
};
