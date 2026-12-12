// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors

#include "PasswordChangeController.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include <gtest/gtest.h>

namespace {
constexpr auto kFakePasswd = R"(#!/bin/sh
[ "$#" = 0 ] && [ "$LC_ALL" = C ] || exit 99
printf 'Changing password for test-user.\nCurrent pass' >&2
sleep 0.05
printf 'word: ' >&2
IFS= read -r current || exit 90
[ "$current" = 'old' ] || exit 1
printf 'New password: ' >&2
IFS= read -r new || exit 90
[ "$new" != 'weak' ] || { printf '\nBAD PASSWORD\n'; exit 1; }
if [ "$new" = 'retry' ]; then
    printf '\nBAD PASSWORD\nNew password: ' >&2
    IFS= read -r new || exit 90
fi
printf 'Retype new password: ' >&2
IFS= read -r confirm || exit 90
[ "$new" = "$confirm" ] || exit 1
sleep 0.1
exit 0
)";

class PasswordChangeTest : public testing::Test {
 protected:
  [[nodiscard]] QString command() const { return directory_.filePath(QStringLiteral("passwd")); }
  [[nodiscard]] QString missingCommand() const { return directory_.filePath(QStringLiteral("missing")); }

  void SetUp() override {
    ASSERT_TRUE(directory_.isValid());
    QFile script(command());
    ASSERT_TRUE(script.open(QIODevice::WriteOnly));
    ASSERT_EQ(script.write(kFakePasswd), static_cast<qint64>(qstrlen(kFakePasswd)));
    ASSERT_TRUE(script.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner));
  }

 private:
  QTemporaryDir directory_;
};
}  // namespace

TEST_F(PasswordChangeTest, SendsOneResponsePerPromptAndWaitsForSuccessfulExit) {
  using enum PasswordChangeController::Prompt;
  PasswordChangeController controller(command());
  controller.start();
  controller.submit(QStringLiteral("unsolicited"));
  controller.start();
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.prompt() == CurrentPassword; }));
  controller.submit(QStringLiteral("old\nunsolicited"));
  EXPECT_EQ(controller.prompt(), CurrentPassword);
  controller.submit(QStringLiteral("old"));
  controller.submit(QStringLiteral("unsolicited"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.prompt() == NewPassword; }));
  controller.submit(QStringLiteral("retry"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.prompt() == NewPassword; }));
  EXPECT_TRUE(controller.message().contains(QStringLiteral("rejected")));
  controller.submit(QStringLiteral("new"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.prompt() == ConfirmPassword; }));
  controller.submit(QStringLiteral("new"));
  EXPECT_TRUE(controller.active());
  EXPECT_TRUE(controller.message().isEmpty());
  ASSERT_TRUE(QTest::qWaitFor([&] { return !controller.active(); }));
  EXPECT_EQ(controller.message(), QStringLiteral("Password changed."));
}

TEST_F(PasswordChangeTest, ReportsWrongCurrentPasswordAndPolicyFailure) {
  using enum PasswordChangeController::Prompt;
  PasswordChangeController controller(command());
  controller.start();
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.prompt() == CurrentPassword; }));
  controller.submit(QStringLiteral("wrong"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !controller.active(); }));
  EXPECT_TRUE(controller.message().contains(QStringLiteral("current password was rejected")));
  controller.start();
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.prompt() == CurrentPassword; }));
  controller.submit(QStringLiteral("old"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.prompt() == NewPassword; }));
  controller.submit(QStringLiteral("weak"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !controller.active(); }));
  EXPECT_TRUE(controller.message().contains(QStringLiteral("password rules")));
}

TEST_F(PasswordChangeTest, CancelsAndAllowsRetry) {
  using enum PasswordChangeController::Prompt;
  PasswordChangeController controller(command());
  controller.start();
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.prompt() == CurrentPassword; }));
  controller.cancel();
  EXPECT_EQ(controller.prompt(), None);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !controller.active(); }));
  EXPECT_TRUE(controller.message().contains(QStringLiteral("cancelled")));
  controller.start();
  ASSERT_TRUE(QTest::qWaitFor([&] { return controller.prompt() == CurrentPassword; }));
}

TEST_F(PasswordChangeTest, ReportsLaunchFailure) {
  PasswordChangeController controller(missingCommand());
  controller.start();
  ASSERT_TRUE(QTest::qWaitFor([&] { return !controller.active(); }));
  EXPECT_TRUE(controller.message().contains(QStringLiteral("Could not start")));
}
