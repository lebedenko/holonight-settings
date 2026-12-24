// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

#include <OutputArrangement.h>

class DisplayArrangementModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(bool supportsEnablement READ supportsEnablement NOTIFY changed)
  Q_PROPERTY(bool configurable READ configurable NOTIFY changed)
  Q_PROPERTY(int selected READ selected WRITE select NOTIFY changed)
  Q_PROPERTY(QVariantMap configuration READ configuration NOTIFY changed)
  Q_PROPERTY(bool available READ available NOTIFY changed)
  Q_PROPERTY(bool editable READ editable NOTIFY changed)
  Q_PROPERTY(bool dirty READ dirty NOTIFY changed)
  Q_PROPERTY(bool canApply READ canApply NOTIFY changed)
  Q_PROPERTY(bool previewing READ previewing NOTIFY changed)
  Q_PROPERTY(int seconds READ seconds NOTIFY changed)
  Q_PROPERTY(QString message READ message NOTIFY changed)
  Q_PROPERTY(QVariantList monitors READ monitors NOTIFY changed)
  Q_PROPERTY(QRect bounds READ bounds NOTIFY changed)

 public:
  explicit DisplayArrangementModel(QObject* parent = nullptr);
  DisplayArrangementModel(OutputArrangement* api, QObject* parent);
  bool supportsEnablement() const { return supportsEnablement_; }
  Q_INVOKABLE void setEnabled(int index, bool enabled);
  bool configurable() const { return configurable_; }
  int selected() const { return selected_; }
  void select(int index);
  QVariantMap configuration() const;
  Q_INVOKABLE void setMode(quint32 id);
  Q_INVOKABLE void setScale(double percentage);
  bool available() const { return api_ && api_->available(); }
  bool editable() const { return available() && !pending_ && !busy_ && !previewing_; }
  bool dirty() const { return draft_ != committed_; }
  bool canApply() const { return editable() && dirty() && validation().isEmpty(); }
  bool previewing() const { return previewing_; }
  int seconds() const { return seconds_; }
  QString message() const;
  QVariantList monitors() const;
  QRect bounds() const;
  Q_INVOKABLE void move(int index, QPoint position, int tolerance);
  Q_INVOKABLE void step(int index, int dx, int dy);
  Q_INVOKABLE void reset();
  Q_INVOKABLE void cancel();
  Q_INVOKABLE void apply();
  Q_INVOKABLE void finish(bool keep);

 Q_SIGNALS:
  void changed();
  void snapshotReplaced();

 private:
  qsizetype activeCount() const;
  void resizeSelected();
  void refresh();
  void result(OutputArrangement::Result status);
  QString validation() const;
  OutputArrangement* api_;
  QList<DesktopOutput> committed_;
  QList<DesktopOutput> draft_;
  quint32 generation_ = 0;
  int selected_ = 0;
  bool supportsEnablement_ = false;
  bool configurable_ = false;
  bool pending_ = false;
  bool busy_ = false;
  bool previewing_ = false;
  QString notice_;
  QTimer timer_;
  int seconds_ = 0;
};
