// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors

#include "PasswordChangeController.h"

#include <QRegularExpression>

namespace {
constexpr int kResponseTimeoutMs = 30000;
constexpr int kMaxOutputBytes = 4096;
}  // namespace

PasswordChangeController::PasswordChangeController(QObject* parent)
    : PasswordChangeController(QStringLiteral("/usr/bin/passwd"), parent) {}

PasswordChangeController::PasswordChangeController(const QString& program, QObject* parent) : QObject(parent) {
  // Parse the standard shadow/PAM prompts in a stable locale. No login argument
  // is passed, so passwd uses the current real user ID.
  auto environment = QProcessEnvironment::systemEnvironment();
  environment.insert(QStringLiteral("LC_ALL"), QStringLiteral("C"));
  process_.setProcessEnvironment(environment);
  process_.setProcessChannelMode(QProcess::MergedChannels);
  process_.setProgram(program);
  process_.setUnixProcessParameters(QProcess::UnixProcessFlag::CreateNewSession |
                                    QProcess::UnixProcessFlag::DisableCoreDumps);

  response_timeout_.setSingleShot(true);
  response_timeout_.setInterval(kResponseTimeoutMs);
  connect(&response_timeout_, &QTimer::timeout, this, [this] {
    interrupt(
        tr("The password tool stopped responding or requested an unsupported prompt. Try again or run passwd in a "
           "terminal."));
  });
  connect(&process_, &QProcess::readyReadStandardOutput, this, &PasswordChangeController::readOutput);
  connect(&process_, &QProcess::errorOccurred, this, [this](QProcess::ProcessError error) {
    if (error == QProcess::FailedToStart) {
      finish(tr("Could not start the system password tool. Check that /usr/bin/passwd is installed."));
    } else if (error == QProcess::WriteError || error == QProcess::ReadError) {
      interrupt(tr("Communication with the password tool failed. Try again."));
    }
  });
  connect(&process_, &QProcess::finished, this, [this](int code, QProcess::ExitStatus status) {
    if (status == QProcess::NormalExit && code == 0) {
      finish(tr("Password changed."));
    } else if (!interruption_.isEmpty()) {
      finish(interruption_);
    } else if (submitted_ == Prompt::CurrentPassword) {
      finish(tr("The current password was rejected. Check it and try again."));
    } else if (submitted_ == Prompt::NewPassword || submitted_ == Prompt::ConfirmPassword) {
      finish(
          tr("The new password was rejected. Check that it meets your system’s password rules and that both entries "
             "match."));
    } else {
      finish(tr("The password tool could not start a password change. Try running passwd in a terminal."));
    }
  });
}

PasswordChangeController::~PasswordChangeController() {
  process_.disconnect(this);
  if (process_.state() != QProcess::NotRunning) {
    process_.kill();
  }
}

void PasswordChangeController::start() {
  if (active_) {
    return;
  }
  active_ = true;
  submitted_ = Prompt::None;
  message_.clear();
  interruption_.clear();
  response_timeout_.start();
  emit changed();
  process_.start();
}

void PasswordChangeController::submit(const QString& password) {
  if (prompt_ == Prompt::None || !interruption_.isEmpty()) {
    return;
  }
  if (password.contains(u'\n') || password.contains(u'\r') || password.contains(QChar::Null)) {
    message_ = tr("Enter a password without line breaks or null characters.");
    emit changed();
    return;
  }

  submitted_ = prompt_;
  prompt_ = Prompt::None;
  message_.clear();
  output_.clear();
  response_timeout_.start();
  auto response = password.toUtf8();
  response.append('\n');
  process_.write(response);
  response.fill('\0');
  emit changed();
}

void PasswordChangeController::cancel() { interrupt(tr("Password change cancelled. Start again to retry.")); }

void PasswordChangeController::readOutput() {
  const auto data = process_.readAllStandardOutput();
  if (!active_ || prompt_ != Prompt::None || !interruption_.isEmpty()) {
    return;
  }
  output_.append(data);
  if (output_.size() > kMaxOutputBytes) {
    output_ = output_.right(kMaxOutputBytes);
  }

  // Prompts can be split across reads and are usually not newline-terminated.
  // Inspect only the last line and never show or log raw PAM output.
  static const QRegularExpression current(
      QStringLiteral(R"(^\s*(?:\(current\)\s+(?:UNIX\s+)?password|(?:current|old)\s+(?:UNIX\s+)?password):[ \t]*$)"),
      QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression next(QStringLiteral(R"(^\s*(?:enter\s+)?new\s+(?:UNIX\s+)?password:[ \t]*$)"),
                                       QRegularExpression::CaseInsensitiveOption);
  static const QRegularExpression confirm(
      QStringLiteral(R"(^\s*(?:retype|repeat)\s+(?:new\s+)?(?:UNIX\s+)?password:[ \t]*$)"),
      QRegularExpression::CaseInsensitiveOption);
  const auto line = QString::fromLatin1(output_.sliced(output_.lastIndexOf('\n') + 1));
  if ((submitted_ == Prompt::None || submitted_ == Prompt::CurrentPassword) && current.match(line).hasMatch()) {
    prompt_ = Prompt::CurrentPassword;
    if (submitted_ == Prompt::CurrentPassword) {
      message_ = tr("The current password was rejected. Try again.");
    }
  } else if (next.match(line).hasMatch()) {
    prompt_ = Prompt::NewPassword;
    if (submitted_ == Prompt::NewPassword || submitted_ == Prompt::ConfirmPassword) {
      message_ = tr("The new password was rejected. Choose a different password and check that both entries match.");
    }
  } else if (submitted_ == Prompt::NewPassword && confirm.match(line).hasMatch()) {
    prompt_ = Prompt::ConfirmPassword;
  }
  if (prompt_ != Prompt::None) {
    response_timeout_.stop();
    emit changed();
  }
}

void PasswordChangeController::interrupt(const QString& message) {
  if (!active_ || !interruption_.isEmpty()) {
    return;
  }
  interruption_ = message;
  prompt_ = Prompt::None;
  response_timeout_.stop();
  process_.kill();
  emit changed();
}

void PasswordChangeController::finish(const QString& message) {
  response_timeout_.stop();
  output_.clear();
  message_ = message;
  prompt_ = Prompt::None;
  active_ = false;
  emit changed();
}
