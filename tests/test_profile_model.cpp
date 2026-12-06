// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
#include "ProfileModel.h"

#include <QDBusContext>
#include <QDBusObjectPath>
#include <QFileInfo>
#include <QImage>
#include <QTemporaryDir>
#include <QUuid>
#include <QtTest>

#include <gtest/gtest.h>
#include <unistd.h>

namespace {
constexpr auto kService = "org.freedesktop.Accounts";
constexpr auto kManagerPath = "/org/freedesktop/Accounts";
constexpr auto kUserPath = "/org/freedesktop/Accounts/User1";

class FakeManager : public QObject {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Accounts")

 public Q_SLOTS:
  QDBusObjectPath FindUserById(qlonglong uid) {
    EXPECT_EQ(uid, getuid());
    return QDBusObjectPath(kUserPath);
  }
};

class FakeUser : public QObject, protected QDBusContext {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Accounts.User")
  Q_PROPERTY(QString UserName MEMBER username CONSTANT)
  Q_PROPERTY(QString RealName MEMBER name)
  Q_PROPERTY(QString IconFile MEMBER icon)

 public:
  QString username = QStringLiteral("test-user");
  QString name = QStringLiteral("Original Name");
  QString icon;
  QString icon_destination;
  bool deny_name = false;
  bool deny_icon = false;
  int name_calls = 0;
  int icon_calls = 0;

 Q_SIGNALS:
  void Changed();

 public Q_SLOTS:
  void SetRealName(const QString& value) {
    ++name_calls;
    if (deny_name) {
      sendErrorReply(QDBusError::AccessDenied, QStringLiteral("Name denied"));
      return;
    }
    name = value;
    emit Changed();
  }

  void SetIconFile(const QString& value) {
    ++icon_calls;
    const QImage image(value, "PNG");
    EXPECT_EQ(image.size(), QSize(256, 128));
    if (deny_icon) {
      sendErrorReply(QDBusError::AccessDenied, QStringLiteral("Avatar denied"));
      return;
    }
    EXPECT_TRUE(image.save(icon_destination, "PNG"));
    icon = icon_destination;
    emit Changed();
  }
};

class ProfileModelTest : public testing::Test {
 protected:
  const QString connection_name = QUuid::createUuid().toString(QUuid::WithoutBraces);
  QDBusConnection server = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connection_name);
  FakeManager manager;
  FakeUser user;
  QTemporaryDir directory;

  void SetUp() override {
    if (!server.isConnected()) {
      GTEST_SKIP() << "A private session bus is required";
    }
    ASSERT_TRUE(directory.isValid());
    user.icon_destination = directory.filePath(QStringLiteral("stored.png"));
    ASSERT_TRUE(server.registerService(kService));
    ASSERT_TRUE(server.registerObject(kManagerPath, &manager, QDBusConnection::ExportAllSlots));
    ASSERT_TRUE(server.registerObject(kUserPath, &user, QDBusConnection::ExportAllContents));
  }

  void TearDown() override { QDBusConnection::disconnectFromBus(connection_name); }

  QUrl createAvatar() const {
    const auto path = directory.filePath(QStringLiteral("input.jpg"));
    QImage image(800, 400, QImage::Format_RGB32);
    image.fill(Qt::red);
    EXPECT_TRUE(image.save(path, "JPEG"));
    return QUrl::fromLocalFile(path);
  }
};
}  // namespace

TEST_F(ProfileModelTest, SavesEachFieldIndependentlyAndKeepsDeniedAvatarForRetry) {
  ProfileModel model(QDBusConnection::sessionBus());
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.available(); }));
  EXPECT_EQ(model.userName(), user.username);

  model.selectAvatar(createAvatar());
  const QUrl preview = model.avatar();
  ASSERT_TRUE(preview.isLocalFile());
  ASSERT_TRUE(model.avatarDirty());
  model.setDisplayName(QStringLiteral("  New Name  "));
  model.saveName();
  EXPECT_TRUE(model.nameSaving());
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.displayName() == QStringLiteral("New Name"); }));
  EXPECT_FALSE(model.nameDirty());
  EXPECT_EQ(user.icon_calls, 0);
  EXPECT_EQ(model.avatar(), preview);

  user.deny_icon = true;
  model.saveAvatar();
  EXPECT_TRUE(model.avatarSaving());
  ASSERT_TRUE(QTest::qWaitFor([&] { return !model.avatarError().isEmpty(); }));
  EXPECT_EQ(user.name, QStringLiteral("New Name"));
  EXPECT_EQ(user.name_calls, 1);
  EXPECT_TRUE(model.avatarDirty());
  EXPECT_TRUE(QFileInfo::exists(preview.toLocalFile()));

  user.deny_icon = false;
  model.saveAvatar();
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.avatar().toLocalFile() == user.icon_destination; }));
  EXPECT_FALSE(model.avatarDirty());
  EXPECT_FALSE(QFileInfo::exists(preview.toLocalFile()));
}

TEST_F(ProfileModelTest, RejectsInvalidImagesAndAllowsClearingTheNameAfterDenial) {
  ProfileModel model(QDBusConnection::sessionBus());
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.available(); }));
  model.selectAvatar(QUrl::fromLocalFile(directory.filePath(QStringLiteral("invalid.png"))));
  EXPECT_FALSE(model.avatarError().isEmpty());
  EXPECT_FALSE(model.avatarDirty());
  model.saveAvatar();
  EXPECT_EQ(user.icon_calls, 0);

  model.setDisplayName(QStringLiteral("  "));
  user.deny_name = true;
  model.saveName();
  ASSERT_TRUE(QTest::qWaitFor([&] { return !model.nameError().isEmpty(); }));
  EXPECT_TRUE(model.nameDirty());
  EXPECT_EQ(model.displayName(), QStringLiteral("  "));
  EXPECT_EQ(user.name, QStringLiteral("Original Name"));

  user.deny_name = false;
  model.saveName();
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.displayName().isEmpty(); }));
  EXPECT_TRUE(user.name.isEmpty());
}

TEST_F(ProfileModelTest, RefreshesCleanFieldsAndKeepsDraftAcrossServiceLoss) {
  ProfileModel model(QDBusConnection::sessionBus());
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.available(); }));
  user.name = QStringLiteral("External Name");
  emit user.Changed();
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.displayName() == user.name; }));
  model.setDisplayName(QStringLiteral("Draft"));

  ASSERT_TRUE(server.unregisterService(kService));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !model.available(); }));
  model.saveName();
  EXPECT_EQ(user.name_calls, 0);

  user.name = QStringLiteral("Updated While Away");
  ASSERT_TRUE(server.registerService(kService));
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.available(); }));
  EXPECT_EQ(model.displayName(), QStringLiteral("Draft"));
  EXPECT_TRUE(model.nameDirty());
}

#include "test_profile_model.moc"
