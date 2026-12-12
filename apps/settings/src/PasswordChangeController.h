// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors

#pragma once

#include <QProcess>
#include <QTimer>
#include <QtQmlIntegration/qqmlintegration.h>

#include <cstdint>

class PasswordChangeController : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(bool active READ active NOTIFY changed)
  Q_PROPERTY(Prompt prompt READ prompt NOTIFY changed)
  Q_PROPERTY(QString message READ message NOTIFY changed)

 public:
  enum class Prompt : std::uint8_t { None, CurrentPassword, NewPassword, ConfirmPassword };
  Q_ENUM(Prompt)

  explicit PasswordChangeController(QObject* parent = nullptr);
  explicit PasswordChangeController(const QString& program, QObject* parent = nullptr);
  ~PasswordChangeController() override;

  [[nodiscard]] bool active() const { return active_; }
  [[nodiscard]] Prompt prompt() const { return prompt_; }
  [[nodiscard]] QString message() const { return message_; }

  Q_INVOKABLE void start();
  Q_INVOKABLE void submit(const QString& password);
  Q_INVOKABLE void cancel();

 Q_SIGNALS:
  void changed();

 private:
  Q_DISABLE_COPY_MOVE(PasswordChangeController)

  void readOutput();
  void finish(const QString& message);
  void interrupt(const QString& message);

  QProcess process_;
  QTimer response_timeout_;
  QByteArray output_;
  QString message_;
  QString interruption_;
  Prompt prompt_{Prompt::None};
  Prompt submitted_{Prompt::None};
  bool active_{false};
};
