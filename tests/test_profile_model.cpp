// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
#include "PasswordChangeController.h"
#include "ProfileAvatar.h"
#include "ProfileModel.h"

#include <QDBusContext>
#include <QDBusObjectPath>
#include <QFileInfo>
#include <QImage>
#include <QQmlComponent>
#include <QQuickItem>
#include <QQuickWindow>
#include <QScopeGuard>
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
  static QDBusObjectPath FindUserById(qlonglong uid) {
    EXPECT_EQ(uid, getuid());
    return QDBusObjectPath(kUserPath);
  }
};

class FakeUser : public QObject, protected QDBusContext {
  Q_OBJECT
  Q_CLASSINFO("D-Bus Interface", "org.freedesktop.Accounts.User")
  Q_PROPERTY(bool LocalAccount MEMBER local_account CONSTANT)
  Q_PROPERTY(QString UserName MEMBER username CONSTANT)
  Q_PROPERTY(QString RealName MEMBER name)
  Q_PROPERTY(QString IconFile MEMBER icon)

 public:
  bool local_account = true;
  QString username = QStringLiteral("test-user");
  QString name = QStringLiteral("Original Name");
  QString icon;
  QString icon_destination;
  QString last_avatar_source;
  bool unreadable_icon = false;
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
    last_avatar_source = value;
    const QImage image(value, "PNG");
    EXPECT_EQ(image.size(), QSize(256, 128));
    if (deny_icon) {
      sendErrorReply(QDBusError::AccessDenied, QStringLiteral("Avatar denied"));
      return;
    }
    EXPECT_TRUE(image.save(icon_destination, "PNG"));
    icon = unreadable_icon ? icon_destination + QStringLiteral("-missing") : icon_destination;
    emit Changed();
  }
};

class FakePasswordChangeController : public PasswordChangeController {
  Q_OBJECT

 public:
  explicit FakePasswordChangeController(QObject* parent = nullptr)
      : PasswordChangeController(QStringLiteral("/usr/bin/false"), parent) {}
};

class ProfileModelTest : public testing::Test {
 protected:
  [[nodiscard]] FakeUser& user() { return user_; }
  [[nodiscard]] const QTemporaryDir& directory() const { return directory_; }
  [[nodiscard]] QDBusConnection& server() { return server_; }

  void SetUp() override {
    if (!server_.isConnected()) {
      GTEST_SKIP() << "A private session bus is required";
    }
    ASSERT_TRUE(directory_.isValid());
    user_.icon_destination = directory_.filePath(QStringLiteral("stored"));
    ASSERT_TRUE(server_.registerService(kService));
    ASSERT_TRUE(server_.registerObject(kManagerPath, &manager_, QDBusConnection::ExportAllSlots));
    ASSERT_TRUE(server_.registerObject(kUserPath, &user_, QDBusConnection::ExportAllContents));
  }

  void TearDown() override { QDBusConnection::disconnectFromBus(connection_name_); }

  [[nodiscard]] QUrl createAvatar(const QColor& color = Qt::red) const {
    const auto path = directory_.filePath(QStringLiteral("input.jpg"));
    QImage image(800, 400, QImage::Format_RGB32);
    image.fill(color);
    EXPECT_TRUE(image.save(path, "JPEG"));
    return QUrl::fromLocalFile(path);
  }

 private:
  const QString connection_name_ = QUuid::createUuid().toString(QUuid::WithoutBraces);
  QDBusConnection server_ = QDBusConnection::connectToBus(QDBusConnection::SessionBus, connection_name_);
  FakeManager manager_;
  FakeUser user_;
  QTemporaryDir directory_;
};
}  // namespace

TEST_F(ProfileModelTest, SavesEachFieldIndependentlyAndKeepsDeniedAvatarForRetry) {
  ProfileModel model(QDBusConnection::sessionBus());
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.available(); }));
  EXPECT_EQ(model.userName(), user().username);
  EXPECT_TRUE(model.localAccount());

  model.selectAvatar(createAvatar());
  const QImage preview = model.avatarImage();
  ASSERT_FALSE(preview.isNull());
  ASSERT_TRUE(model.avatarDirty());
  model.saveName(QStringLiteral("  New Name  "));
  EXPECT_EQ(model.displayName(), QStringLiteral("Original Name"));
  EXPECT_TRUE(model.nameSaving());
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.displayName() == QStringLiteral("New Name"); }));
  EXPECT_EQ(user().icon_calls, 0);
  EXPECT_EQ(model.avatarImage(), preview);

  user().deny_icon = true;
  model.saveAvatar();
  EXPECT_TRUE(model.avatarSaving());
  ASSERT_TRUE(QTest::qWaitFor([&] { return !model.avatarError().isEmpty(); }));
  EXPECT_EQ(user().name, QStringLiteral("New Name"));
  EXPECT_EQ(user().name_calls, 1);
  EXPECT_TRUE(model.avatarDirty());
  EXPECT_TRUE(QFileInfo::exists(user().last_avatar_source));

  user().deny_icon = false;
  model.saveAvatar();
  ASSERT_TRUE(QTest::qWaitFor([&] { return !model.avatarDirty(); }));
  EXPECT_FALSE(model.avatarDirty());
  EXPECT_FALSE(QFileInfo::exists(user().last_avatar_source));
}

TEST_F(ProfileModelTest, RejectsInvalidImagesAndAllowsClearingTheNameAfterDenial) {
  ProfileModel model(QDBusConnection::sessionBus());
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.available(); }));
  model.selectAvatar(QUrl::fromLocalFile(directory().filePath(QStringLiteral("invalid.png"))));
  EXPECT_FALSE(model.avatarError().isEmpty());
  EXPECT_FALSE(model.avatarDirty());
  model.saveAvatar();
  EXPECT_EQ(user().icon_calls, 0);

  user().deny_name = true;
  model.saveName(QStringLiteral("  "));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !model.nameError().isEmpty(); }));
  EXPECT_EQ(model.displayName(), QStringLiteral("Original Name"));
  EXPECT_EQ(user().name, QStringLiteral("Original Name"));

  user().deny_name = false;
  model.saveName(QStringLiteral("  "));
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.displayName().isEmpty(); }));
  EXPECT_TRUE(user().name.isEmpty());
}

TEST_F(ProfileModelTest, RefreshesCleanFieldsAndKeepsDraftAcrossServiceLoss) {
  ProfileModel model(QDBusConnection::sessionBus());
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.available(); }));
  user().name = QStringLiteral("External Name");
  emit user().Changed();
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.displayName() == user().name; }));
  model.selectAvatar(createAvatar());
  const QImage draft = model.avatarImage();

  ASSERT_TRUE(server().unregisterService(kService));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !model.available(); }));
  model.saveName(QStringLiteral("  "));
  EXPECT_EQ(user().name_calls, 0);

  user().name = QStringLiteral("Updated While Away");
  ASSERT_TRUE(server().registerService(kService));
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.available(); }));
  EXPECT_EQ(model.displayName(), user().name);
  EXPECT_TRUE(model.avatarDirty());
  EXPECT_EQ(model.avatarImage(), draft);
}

TEST_F(ProfileModelTest, DiscoversReadablePngAndJpegAvatars) {
  ProfileModel model(QDBusConnection::sessionBus(), directory().path());
  EXPECT_TRUE(model.installedAvatars().isEmpty());
  const auto jpeg = createAvatar();
  const auto png = directory().filePath(QStringLiteral("also.PNG"));
  ASSERT_TRUE(QImage(jpeg.toLocalFile()).save(png, "PNG"));
  QFile invalid(directory().filePath(QStringLiteral("invalid.png")));
  ASSERT_TRUE(invalid.open(QIODevice::WriteOnly));
  ASSERT_GT(invalid.write("not an image"), 0);
  invalid.close();
  EXPECT_EQ(model.installedAvatars(), QVariantList({QUrl::fromLocalFile(png), jpeg}));
}

TEST_F(ProfileModelTest, AvatarPickerKeyboardAndCancellation) {
  const bool native_dialogs_disabled = QCoreApplication::testAttribute(Qt::AA_DontUseNativeDialogs);
  QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs);
  const auto restore_dialogs = qScopeGuard([native_dialogs_disabled] {
    QCoreApplication::setAttribute(Qt::AA_DontUseNativeDialogs, native_dialogs_disabled);
  });
  qmlRegisterType<ProfileAvatar>("HolonightSettings", 1, 0, "ProfileAvatar");
  qmlRegisterType<ProfileModel>("HolonightSettings", 1, 0, "ProfileModel");
  qmlRegisterType<FakePasswordChangeController>("HolonightSettings", 1, 0, "PasswordChangeController");

  ProfileModel model(QDBusConnection::sessionBus(), directory().path());
  ASSERT_TRUE(QTest::qWaitFor([&] { return model.available(); }));
  QQmlEngine engine;
  QQmlComponent component(&engine);
  component.setData(R"(
import QtQuick
import HolonightSettings
import Holonight.Core
import "qml" as Settings

Window {
    required property ProfileModel profile
    width: 540
    height: 440
    color: HoloniightPalette.surface
    visible: true
    Settings.ProfilePage { anchors.fill: parent; profileModel: profile }
}
)",
                    QUrl::fromLocalFile(QStringLiteral(TEST_SOURCE_DIR "/apps/settings/profile_fixture.qml")));
  const std::unique_ptr<QObject> window(
      component.createWithInitialProperties({{QStringLiteral("profile"), QVariant::fromValue(&model)}}));
  ASSERT_NE(window, nullptr) << qPrintable(component.errorString());
  auto* quick_window = qobject_cast<QQuickWindow*>(window.get());
  ASSERT_NE(quick_window, nullptr);
  ASSERT_TRUE(QTest::qWaitForWindowExposed(quick_window));
  auto* change = window->findChild<QQuickItem*>(QStringLiteral("changeAvatar"));
  auto* picker = window->findChild<QObject*>(QStringLiteral("avatarPicker"));
  auto* grid = window->findChild<QQuickItem*>(QStringLiteral("avatarGrid"));
  auto* open_files = window->findChild<QQuickItem*>(QStringLiteral("openFiles"));
  auto* files = window->findChild<QObject*>(QStringLiteral("avatarFileDialog"));
  ASSERT_NE(change, nullptr);
  ASSERT_NE(picker, nullptr);
  ASSERT_NE(grid, nullptr);
  ASSERT_NE(open_files, nullptr);
  ASSERT_NE(files, nullptr);

  change->forceActiveFocus(Qt::TabFocusReason);
  QTest::keyClick(quick_window, Qt::Key_Space);
  ASSERT_TRUE(QTest::qWaitFor([&] { return picker->property("opened").toBool(); }));
  EXPECT_EQ(grid->property("count").toInt(), 0);
  ASSERT_TRUE(open_files->hasActiveFocus());
  QTest::keyClick(quick_window, Qt::Key_Space);
  ASSERT_TRUE(QTest::qWaitFor([&] { return files->property("visible").toBool(); }));
  ASSERT_TRUE(QMetaObject::invokeMethod(files, "reject"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !files->property("visible").toBool(); }));
  // Offscreen has no window manager to reactivate the owner of the closed dialog.
  quick_window->requestActivate();
  EXPECT_FALSE(model.avatarDirty());

  const auto jpeg = createAvatar();
  QImage other(jpeg.toLocalFile());
  other.fill(QColor(245, 8, 8));
  ASSERT_TRUE(other.save(directory().filePath(QStringLiteral("other.png")), "PNG"));
  model.selectAvatar(jpeg);
  const QImage draft = model.avatarImage();
  ASSERT_TRUE(model.avatarDirty());

  const auto previewColorAt = [&](QPointF offset) {
    const auto frame = quick_window->grabWindow();
    if (frame.isNull()) {
      return QColor{};
    }
    const QPoint pixel = (change->mapToScene(offset) * frame.devicePixelRatio()).toPoint();
    return frame.pixelColor(pixel);
  };
  const auto centerColor = [&] { return previewColorAt(QPointF(change->width() / 2, change->height() / 2)); };
  const auto isRed = [](const QColor& color) { return color.red() > 220 && color.green() < 30 && color.blue() < 30; };
  ASSERT_TRUE(QTest::qWaitFor([&] { return isRed(centerColor()); }));
  EXPECT_FALSE(isRed(previewColorAt(QPointF(8, 8))));

  ASSERT_TRUE(QTest::qWaitFor([&] { return change->hasActiveFocus(); }))
      << "Window active: " << quick_window->isActive() << "; Avatar focus requested: " << change->hasFocus()
      << "; File dialog visible: " << files->property("visible").toBool();
  QTest::keyClick(quick_window, Qt::Key_Space);
  ASSERT_TRUE(QTest::qWaitFor([&] { return picker->property("opened").toBool(); }));
  ASSERT_TRUE(grid->hasActiveFocus());
  QTest::keyClick(quick_window, Qt::Key_Escape);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !picker->property("visible").toBool(); }));
  EXPECT_EQ(model.avatarImage(), draft);

  QTest::keyClick(quick_window, Qt::Key_Space);
  ASSERT_TRUE(QTest::qWaitFor([&] { return picker->property("opened").toBool(); }));
  QTest::keyClick(quick_window, Qt::Key_Tab);
  ASSERT_TRUE(open_files->hasActiveFocus());
  QTest::keyClick(quick_window, Qt::Key_Space);
  ASSERT_TRUE(QTest::qWaitFor([&] { return files->property("visible").toBool(); }));
  ASSERT_TRUE(QMetaObject::invokeMethod(files, "reject"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !files->property("visible").toBool(); }));
  // Offscreen has no window manager to reactivate the owner of the closed dialog.
  quick_window->requestActivate();
  EXPECT_EQ(model.avatarImage(), draft);

  ASSERT_TRUE(QTest::qWaitFor([&] { return change->hasActiveFocus(); }))
      << "Window active: " << quick_window->isActive() << "; Avatar focus requested: " << change->hasFocus()
      << "; File dialog visible: " << files->property("visible").toBool();
  QTest::keyClick(quick_window, Qt::Key_Space);
  ASSERT_TRUE(QTest::qWaitFor([&] { return picker->property("opened").toBool(); }));
  QTest::keyClick(quick_window, Qt::Key_Right);
  EXPECT_EQ(grid->property("currentIndex").toInt(), 1);
  QTest::keyClick(quick_window, Qt::Key_Return);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !picker->property("visible").toBool(); }));
  EXPECT_NE(model.avatarImage(), draft);
  ASSERT_TRUE(model.avatarDirty());
  auto* save_avatar = window->findChild<QQuickItem*>(QStringLiteral("saveAvatar"));
  ASSERT_NE(save_avatar, nullptr);
  const auto activate = [&](QQuickItem* button, Qt::Key key = Qt::Key_Space) {
    button->forceActiveFocus(Qt::TabFocusReason);
    EXPECT_TRUE(button->hasActiveFocus());
    QTest::keyClick(quick_window, key);
  };

  user().deny_icon = true;
  activate(save_avatar);
  EXPECT_TRUE(model.avatarSaving() || !model.avatarError().isEmpty());
  EXPECT_TRUE(isRed(centerColor()));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !model.avatarError().isEmpty(); }));
  EXPECT_TRUE(save_avatar->isEnabled());
  EXPECT_TRUE(isRed(centerColor()));

  user().deny_icon = false;
  user().unreadable_icon = true;
  activate(save_avatar);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !model.avatarError().isEmpty(); }));
  EXPECT_TRUE(save_avatar->isVisible());
  EXPECT_TRUE(save_avatar->isEnabled());
  EXPECT_TRUE(QFileInfo::exists(user().last_avatar_source));
  EXPECT_TRUE(isRed(centerColor()));

  user().unreadable_icon = false;
  activate(save_avatar);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !save_avatar->isVisible(); }));
  ASSERT_TRUE(QTest::qWaitFor([&] { return isRed(centerColor()); }));
  EXPECT_FALSE(isRed(previewColorAt(QPointF(8, 8))));
  EXPECT_FALSE(QFileInfo::exists(user().last_avatar_source));
  EXPECT_EQ(user().icon, user().icon_destination);
  EXPECT_TRUE(QFileInfo(user().icon).suffix().isEmpty());

  model.selectAvatar(createAvatar(Qt::blue));
  activate(save_avatar);
  ASSERT_TRUE(QTest::qWaitFor([&] { return !save_avatar->isVisible(); }));
  const auto isBlue = [](const QColor& color) { return color.blue() > 220 && color.red() < 30 && color.green() < 30; };
  ASSERT_TRUE(QTest::qWaitFor([&] { return isBlue(centerColor()); }));
  EXPECT_EQ(user().icon, user().icon_destination);

  ProfileModel fresh(QDBusConnection::sessionBus());
  ASSERT_TRUE(QTest::qWaitFor([&] { return fresh.available(); }));
  ASSERT_TRUE(fresh.hasAvatar());
  EXPECT_TRUE(isBlue(fresh.avatarImage().pixelColor(128, 64)));

  QImage external(256, 128, QImage::Format_RGB32);
  external.fill(Qt::red);
  ASSERT_TRUE(external.save(user().icon, "PNG"));
  emit user().Changed();
  ASSERT_TRUE(QTest::qWaitFor([&] { return isRed(centerColor()); }));

  const auto screenshot = qEnvironmentVariable("SETTINGS_PROFILE_SCREENSHOT");
  if (!screenshot.isEmpty()) {
    EXPECT_TRUE(quick_window->grabWindow().save(screenshot));
  }

  auto* change_name = window->findChild<QQuickItem*>(QStringLiteral("changeName"));
  auto* name_dialog = window->findChild<QObject*>(QStringLiteral("nameDialog"));
  auto* name_field = window->findChild<QQuickItem*>(QStringLiteral("nameField"));
  auto* username = window->findChild<QQuickItem*>(QStringLiteral("usernameRow"));
  auto* password = window->findChild<QQuickItem*>(QStringLiteral("changePassword"));
  auto* password_dialog = window->findChild<QObject*>(QStringLiteral("passwordDialog"));
  ASSERT_NE(change_name, nullptr);
  ASSERT_NE(name_dialog, nullptr);
  ASSERT_NE(name_field, nullptr);
  ASSERT_NE(username, nullptr);
  ASSERT_NE(password, nullptr);
  ASSERT_NE(password_dialog, nullptr);

  activate(change_name, Qt::Key_Return);
  ASSERT_TRUE(QTest::qWaitFor([&] { return name_dialog->property("opened").toBool(); }));
  EXPECT_TRUE(name_field->hasActiveFocus());
  EXPECT_EQ(name_field->property("text").toString(), user().name);
  ASSERT_TRUE(name_field->setProperty("text", QStringLiteral("Discarded")));
  QTest::keyClick(quick_window, Qt::Key_Escape);
  ASSERT_TRUE(QTest::qWaitFor([&] { return change_name->hasActiveFocus(); }));
  EXPECT_EQ(user().name_calls, 0);
  EXPECT_EQ(model.displayName(), QStringLiteral("Original Name"));

  activate(change_name);
  ASSERT_TRUE(QTest::qWaitFor([&] { return name_dialog->property("opened").toBool(); }));
  EXPECT_EQ(name_field->property("text").toString(), user().name);
  ASSERT_TRUE(name_field->setProperty("text", QStringLiteral("Updated Name")));
  user().deny_name = true;
  QTest::keyClick(quick_window, Qt::Key_Return);
  EXPECT_EQ(model.displayName(), QStringLiteral("Original Name"));
  ASSERT_TRUE(QTest::qWaitFor([&] { return !model.nameError().isEmpty(); }));
  EXPECT_TRUE(name_dialog->property("opened").toBool());
  EXPECT_EQ(name_field->property("text").toString(), QStringLiteral("Updated Name"));
  EXPECT_EQ(change_name->property("value").toString(), QStringLiteral("Original Name"));

  user().deny_name = false;
  QTest::keyClick(quick_window, Qt::Key_Return);
  ASSERT_TRUE(QTest::qWaitFor([&] { return change_name->hasActiveFocus(); }));
  EXPECT_EQ(model.displayName(), QStringLiteral("Updated Name"));
  EXPECT_EQ(change_name->property("value").toString(), model.displayName());

  EXPECT_FALSE(username->property("activeFocusOnTab").toBool());
  QTest::keyClick(quick_window, Qt::Key_Tab);
  ASSERT_TRUE(password->hasActiveFocus());
  EXPECT_TRUE(password->property("visualFocus").toBool());
  QTest::keyClick(quick_window, Qt::Key_Space);
  ASSERT_TRUE(QTest::qWaitFor([&] { return password_dialog->property("opened").toBool(); }));
  QTest::keyClick(quick_window, Qt::Key_Escape);
  ASSERT_TRUE(QTest::qWaitFor([&] { return password->hasActiveFocus(); }));
}

#include "test_profile_model.moc"
