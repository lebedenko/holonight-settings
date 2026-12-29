// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once
#include <QKeyEvent>
#include <QObject>
struct zwp_keyboard_shortcuts_inhibitor_v1;
class ShortcutRecorder : public QObject {
  Q_OBJECT
 public:
  ShortcutRecorder() = default;
  Q_DISABLE_COPY_MOVE(ShortcutRecorder)
  ~ShortcutRecorder() override;
  void start();
  void stop();
  static QString combination(const QKeyEvent& event);
 signals:
  void preview(QString text);
  void captured(QString text);
  void cancelled();

 private:
  bool eventFilter(QObject* watched, QEvent* event) override;
  zwp_keyboard_shortcuts_inhibitor_v1* inhibitor_ = nullptr;
};
