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
  [[nodiscard]] bool managed() const { return draft_.enabled; }
  void setManaged(bool enabled);
  [[nodiscard]] bool dirty() const { return draft_ != baseline_; }
  [[nodiscard]] bool conflict() const { return dirty() && latest_.revision != document_.revision; }
  [[nodiscard]] QVariantMap conflictRow() const;
  void resolve(bool keep);
  void save();
  [[nodiscard]] QString status() const;
  [[nodiscard]] QVariantList rows() const;
  [[nodiscard]] QVariantList applications() const { return applications_; }
  Q_INVOKABLE void load();
  Q_INVOKABLE [[nodiscard]] static QVariantList fuzzySearch(QString query, const QVariantList& candidates);
  Q_INVOKABLE void record() { recorder_.start(); }
  Q_INVOKABLE void stop() { recorder_.stop(); }
  Q_INVOKABLE void reset(const QString& actionId);
  Q_INVOKABLE void remove(const QString& actionId, const QString& combo);
  Q_INVOKABLE QString assign(const QString& actionId, const QString& previous, const QString& text, bool approve);
  Q_INVOKABLE QString command(QString actionId, const QString& name, const QString& line);
  Q_INVOKABLE void addApplication(const QString& desktop);
 signals:
  void changed();
  void saved(QString result);
  void actionReady(QString actionId);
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
  [[nodiscard]] QString replacementPrompt(const QString& owner, const QString& native, bool recognized) const;
  [[nodiscard]] QStringList keys(const QString& actionId) const;
};
