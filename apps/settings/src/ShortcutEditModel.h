// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include "ShortcutRecorder.h"

#include <QFileSystemWatcher>
#include <QVariantList>
#include <QtQml/qqml.h>

#include <holonight/config/shortcuts.h>
class ShortcutEditModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("Owned by SettingsSaveCoordinator")
  Q_PROPERTY(bool managed READ managed WRITE setManaged NOTIFY changed)
  Q_PROPERTY(QString status READ status NOTIFY changed)
  Q_PROPERTY(QVariantList rows READ rows NOTIFY changed)
  Q_PROPERTY(QVariantList applications READ applications NOTIFY changed)
 public:
  ShortcutEditModel();
  bool managed() const { return draft_.enabled; }
  void setManaged(bool);
  bool dirty() const { return draft_ != baseline_; }
  bool conflict() const { return dirty() && latest_.revision != document_.revision; }
  QVariantMap conflictRow() const;
  void resolve(bool keep);
  void save();
  QString status() const;
  QVariantList rows() const;
  QVariantList applications() const { return applications_; }
  Q_INVOKABLE void load();
  Q_INVOKABLE void record() { recorder_.start(); }
  Q_INVOKABLE void stop() { recorder_.stop(); }
  Q_INVOKABLE void reset(QString id);
  Q_INVOKABLE void remove(QString id, QString combo);
  Q_INVOKABLE QString assign(QString id, QString previous, QString combo, bool approve);
  Q_INVOKABLE QString command(QString id, QString name, QString line);
  Q_INVOKABLE void addApplication(QString desktop);
 signals:
  void changed();
  void saved(QString result);
  void actionReady(QString id);
  void preview(QString text);
  void captured(QString text);
  void cancelled();

 private:
  using Profile = HoloNight::Config::ShortcutProfile;
  using Document = HoloNight::Config::DocumentSnapshot;
  Profile baseline_, draft_;
  Document document_, latest_;
  QString session_, error_, source_, reserved_;
  QMap<QString, QString> native_, appNames_;
  QVariantList applications_;
  bool complete_ = false, loaded_ = false, applying_ = false, scanning_ = false;
  QFileSystemWatcher watcher_;
  ShortcutRecorder recorder_;
  void refresh();
  void inspect();
  void prune();
  QStringList keys(QString id) const;
};
