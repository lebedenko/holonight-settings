// SPDX-License-Identifier: GPL-3.0-or-later
#include "ShortcutEditModel.h"

#include <QElapsedTimer>
#include <QGuiApplication>
#include <QProcessEnvironment>
#include <QSignalSpy>
#include <QTemporaryDir>

#include <algorithm>
#include <gtest/gtest.h>
#include <iostream>
namespace C = HoloNight::Config;
namespace {
struct ShortcutTest : testing::Test {
  QTemporaryDir dir;
  const QProcessEnvironment original = QProcessEnvironment::systemEnvironment();
  void SetUp() override {
    ASSERT_TRUE(dir.isValid());
    qputenv("XDG_CONFIG_HOME", dir.path().toUtf8());
    qputenv("XDG_CURRENT_DESKTOP", "labwc");
    qputenv("HOLONIGHT_LABWC_VARIANT", "desktop");
    qunsetenv("HOLONIGHT_SESSION_RUN_DIR");
    qputenv("PATH", dir.path().toUtf8());
  }
  void TearDown() override {
    for (const auto* key :
         {"XDG_CONFIG_HOME", "XDG_CURRENT_DESKTOP", "HOLONIGHT_LABWC_VARIANT", "HOLONIGHT_SESSION_RUN_DIR", "PATH"}) {
      if (original.contains(key)) {
        qputenv(key, original.value(key).toUtf8());
      } else {
        qunsetenv(key);
      }
    }
  }
};
TEST_F(ShortcutTest, FuzzySearchKeepsBindingsSeparate) {
  const auto candidate = [](const QString& actionId, const QStringList& keys) {
    const QVariantMap row{
        {"action", actionId},
        {"name", "Toggle launcher"},
        {"category", "Shell"},
        {"keys", keys},
    };
    return QVariantMap{{"row", row}, {"displayed", keys}};
  };
  const auto first = candidate("first", {"Super+Shift+Tab", "Super+Shift+F2"});
  const auto second = candidate("second", {"Super+R", "Shift+F2"});
  const auto third = candidate("third", {});
  const QVariantList candidates{first, second, third};
  for (const auto* query :
       {"shft sper", "shfit spuer", "spuer+shfit", "sper shft", "shft+sper", "SHFT SPER", "lnchr shft sper"}) {
    EXPECT_EQ(ShortcutEditModel::fuzzySearch(query, candidates), QVariantList{first.value("row")});
  }
  const QVariantList all{first.value("row"), second.value("row"), third.value("row")};
  EXPECT_EQ(ShortcutEditModel::fuzzySearch("shll lnchr", candidates), all);
}
TEST_F(ShortcutTest, FuzzySearchPreservesOrderBeyondDefaultLimit) {
  QVariantList candidates;
  QVariantList expected;
  for (int i = 0; i < 100; ++i) {
    const QVariantMap row{{"action", QString::number(i)}, {"name", "Launcher"}};
    candidates.append(QVariantMap{{"row", row}});
    expected.append(row);
  }
  EXPECT_EQ(ShortcutEditModel::fuzzySearch("lnchr", candidates), expected);
}
TEST_F(ShortcutTest, SearchTimingIncludesRebuildingBindings) {
  for (int count : {30, 100, 200}) {
    QVariantList candidates;
    for (int i = 0; i < count; ++i) {
      const auto actionId = QString::number(i);
      const QStringList keys{i == 0 ? QStringLiteral("Super+Shift+Tab") : QStringLiteral("Ctrl+Alt+F") + actionId};
      const QVariantMap row{
          {"action", "shell.workspace." + actionId},
          {"name", "Switch workspace " + actionId},
          {"category", "Shell"},
          {"keys", keys},
      };
      candidates.append(QVariantMap{{"row", row}, {"displayed", keys}});
    }
    for (const auto* query : {"shft sper", "shfit spuer"}) {
      QVector<qint64> samples;
      QElapsedTimer timer;
      for (int sample = 0; sample < 100; ++sample) {
        timer.start();
        const auto matches = ShortcutEditModel::fuzzySearch(query, candidates);
        samples.append(timer.nsecsElapsed());
        ASSERT_EQ(matches.size(), 1);
        ASSERT_EQ(matches.first(), candidates.first().toMap().value("row"));
      }
      std::ranges::sort(samples);
      std::cout << "bindings=" << count << " query=" << query << " p95_us=" << samples[94] / 1000 << '\n';
    }
  }
}
TEST_F(ShortcutTest, OpenTerminalIsRestorable) {
  ShortcutEditModel model;
  model.load();
  auto terminal = [&] {
    for (const auto& item : model.rows()) {
      if (item.toMap()["action"] == "app.terminal") {
        return item.toMap();
      }
    }
    return QVariantMap{};
  };
  EXPECT_EQ(terminal()["name"].toString(), "Open Terminal");
  EXPECT_EQ(terminal()["category"].toString(), "Applications");
  EXPECT_FALSE(terminal()["removable"].toBool());
  EXPECT_EQ(terminal()["keys"].toStringList(), QStringList{"Super+Return"});
  model.setManaged(true);
  EXPECT_TRUE(model.assign("app.terminal", "Super+Return", "Super+t", false).isEmpty());
  EXPECT_TRUE(model.assign("app.terminal", "", "Ctrl+t", false).isEmpty());
  EXPECT_EQ(terminal()["keys"].toStringList(), (QStringList{"Super+t", "Ctrl+t"}));
  model.remove("app.terminal", "");
  EXPECT_TRUE(terminal()["keys"].toStringList().isEmpty());
  EXPECT_EQ(terminal()["defaults"].toStringList(), QStringList{"Super+Return"});
  EXPECT_TRUE(terminal()["overridden"].toBool());
  EXPECT_FALSE(terminal()["conflicting"].toBool());
  model.reset("app.terminal");
  EXPECT_FALSE(terminal()["overridden"].toBool());
  EXPECT_EQ(terminal()["keys"].toStringList(), QStringList{"Super+Return"});
}
TEST_F(ShortcutTest, AlternativesApprovalAndReset) {
  ShortcutEditModel model;
  model.load();
  EXPECT_FALSE(model.managed());
  EXPECT_FALSE(model.dirty());
  model.setManaged(true);
  EXPECT_FALSE(model.assign("shell.launcher", "", "Super+space", true).isEmpty());
  EXPECT_TRUE(model.assign("shell.launcher", "", "Alt+F4", false).startsWith("replace:"));
  EXPECT_TRUE(model.assign("shell.launcher", "", "Alt+F4", true).isEmpty());
  EXPECT_TRUE(model.assign("shell.launcher", "", "Shift+Super+Q", false).isEmpty());
  EXPECT_TRUE(model.assign("shell.launcher", "Alt+F4", "Ctrl+r", false).isEmpty());
  EXPECT_TRUE(model.assign("shell.clipboard", "", "Super+Shift+q", false).startsWith("replace:"));
  EXPECT_TRUE(model.assign("shell.clipboard", "", "Super+Shift+q", true).isEmpty());
  model.save();
  EXPECT_FALSE(model.dirty());
  auto saved = C::readShortcuts();
  ASSERT_TRUE(saved);
  EXPECT_EQ(saved.value->bindings.at("shell.launcher"), (std::vector<std::string>{"Ctrl+r"}));
  EXPECT_EQ(saved.value->approved, (std::set<std::string>{"Super+Shift+q"}));
  model.remove("shell.clipboard", "Super+Shift+q");
  model.reset("shell.launcher");
  model.save();
  saved = C::readShortcuts();
  ASSERT_TRUE(saved);
  EXPECT_TRUE(saved.value->approved.empty());
  EXPECT_TRUE(saved.value->bindings.at("shell.clipboard").empty());
  EXPECT_FALSE(saved.value->bindings.contains("shell.launcher"));
  model.reset("");
  model.save();
  EXPECT_TRUE(C::readShortcuts().value->bindings.empty());
}
TEST_F(ShortcutTest, PersonalHyprlandCanApproveAnInactiveKeyWithoutChangingIt) {
  qputenv("XDG_CURRENT_DESKTOP", "Hyprland");
  qputenv("HOLONIGHT_SESSION_RUN_DIR", dir.path().toUtf8());
  QFile ipc(dir.filePath("hyprctl"));
  ASSERT_TRUE(ipc.open(QIODevice::WriteOnly));
  ipc.write(R"sh(#!/bin/sh
if [ "$2" = binds ]; then
  echo '[{"modmask":64,"key":"V","dispatcher":"HL.Dispatcher(float)"},
         {"modmask":64,"keycode":68,"description":"HoloNight managed: shell.clipboard [symbol]"},
         {"modmask":64,"keycode":75,"description":"HoloNight managed: shell.sidebar"}]'
else
  echo '{"str":"caps:escape,grp:win_space_toggle"}'
fi
)sh");
  ipc.close();
  ASSERT_TRUE(ipc.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
  auto doc = C::readDocument(*C::resolveShortcutsPath().value);
  C::ShortcutProfile profile;
  profile.enabled = true;
  profile.bindings["shell.clipboard"] = {"Super+v", "Super+F2"};
  profile.approved.insert("Super+F2");
  ASSERT_EQ(C::stageShortcuts(*doc.value, profile).result.status, C::SaveStatus::Success);
  ShortcutEditModel model;
  model.load();
  auto issue = [&](bool conflicting) {
    for (const auto& row : model.rows()) {
      if (row.toMap()["action"] == "shell.clipboard") {
        EXPECT_EQ(row.toMap()["conflicting"].toBool(), conflicting);
        EXPECT_FALSE(row.toMap()["unavailable"].toBool());
        return row.toMap()["issue"].toString();
      }
    }
    return QString("missing");
  };
  EXPECT_EQ(issue(true), "Super+v inactive (HL.Dispatcher(float))");
  EXPECT_EQ(model.assign("shell.clipboard", "Super+v", "Super+V", false), "replace:a personal Hyprland shortcut");
  EXPECT_FALSE(model.dirty());
  EXPECT_EQ(*C::readShortcuts().value, profile);
  EXPECT_FALSE(model.assign("shell.clipboard", "Super+v", "Super+space", true).isEmpty());
  EXPECT_TRUE(model.assign("shell.clipboard", "Super+v", "Super+V", true).isEmpty());
  EXPECT_TRUE(model.dirty());
  EXPECT_TRUE(issue(false).isEmpty());
  EXPECT_TRUE(model.assign("shell.sidebar", "", "Super+F9", false).isEmpty());
}

TEST_F(ShortcutTest, ExternalEditsAndFailedApply) {
  ShortcutEditModel model;
  model.load();
  model.setManaged(true);
  ASSERT_TRUE(model.command("", "Example", "echo 'a b'").isEmpty());
  auto doc = C::readDocument(*C::resolveShortcutsPath().value);
  C::ShortcutProfile other;
  other.bindings["window.close"] = {};
  ASSERT_EQ(C::stageShortcuts(*doc.value, other).result.status, C::SaveStatus::Success);
  model.save();
  EXPECT_TRUE(model.conflict());
  EXPECT_TRUE(model.dirty());
  model.resolve(true);
  EXPECT_FALSE(model.conflict());
  qputenv("HOLONIGHT_SESSION_RUN_DIR", dir.path().toUtf8());
  QSignalSpy done(&model, &ShortcutEditModel::saved);
  model.save();
  ASSERT_TRUE(!done.empty() || done.wait(2000));
  EXPECT_TRUE(model.dirty());
  EXPECT_EQ(*C::readShortcuts().value, other);
  model.resolve(false);
  EXPECT_FALSE(model.dirty());
  EXPECT_FALSE(model.managed());
}
void writeProfile(const C::ShortcutProfile& profile) {
  auto doc = C::readDocument(*C::resolveShortcutsPath().value);
  ASSERT_TRUE(doc);
  ASSERT_EQ(C::stageShortcuts(*doc.value, profile).result.status, C::SaveStatus::Success);
}

QVariantMap field(const ShortcutEditModel& model, const QString& action, const QString& label) {
  for (const auto& group : model.conflictRow()["changes"].toList()) {
    if (group.toMap()["action"].toString() != action) {
      continue;
    }
    for (const auto& item : group.toMap()["fields"].toList()) {
      if (item.toMap()["label"] == label) {
        return item.toMap();
      }
    }
  }
  return {};
}

TEST_F(ShortcutTest, ThreeNamesAndRepeatedExternalChanges) {
  C::ShortcutProfile profile;
  profile.bindings["custom.test"] = {"Super+F9", "Super+F10"};
  profile.names["custom.test"] = "external";
  profile.commands["custom.test"] = {"echo", "example"};
  writeProfile(profile);
  ShortcutEditModel model;
  model.load();
  ASSERT_TRUE(model.command("custom.test", "draft", "echo example").isEmpty());
  profile.names["custom.test"] = "disk";
  writeProfile(profile);
  model.save();
  ASSERT_TRUE(model.conflict());
  auto changes = model.conflictRow()["changes"].toList();
  ASSERT_EQ(changes.size(), 1);
  EXPECT_EQ(changes.first().toMap()["name"], "external");
  EXPECT_EQ(changes.first().toMap()["fields"].toList().size(), 1);
  EXPECT_EQ(field(model, "custom.test", "Action name")["values"].toList(), (QVariantList{"external", "disk", "draft"}));
  model.resolve(true);
  EXPECT_TRUE(model.dirty());
  model.remove("custom.test", "Super+F10");
  profile.names["custom.test"] = "newer";
  writeProfile(profile);
  model.save();
  EXPECT_EQ(field(model, "custom.test", "Action name")["values"].toList(), (QVariantList{"disk", "newer", "draft"}));
  EXPECT_EQ(field(model, "custom.test", "Shortcuts")["values"].toList(),
            (QVariantList{QStringList{"Super+F9", "Super+F10"}, QStringList{"Super+F9", "Super+F10"},
                          QStringList{"Super+F9"}}));
  profile.names["custom.test"] = "latest";
  writeProfile(profile);
  model.save();
  EXPECT_EQ(field(model, "custom.test", "Action name")["values"].toList(), (QVariantList{"disk", "latest", "draft"}));
  model.resolve(false);
  EXPECT_FALSE(model.dirty());
}

TEST_F(ShortcutTest, ProfileFieldsAndActionIdentity) {
  C::ShortcutProfile profile;
  profile.bindings["window.close"] = {"Alt+F4"};
  profile.approved.insert("Alt+F4");
  profile.bindings["app.test"] = {};
  profile.applications["app.test"] = "one.desktop";
  profile.bindings["custom.first"] = {};
  profile.names["custom.first"] = "Example";
  profile.commands["custom.first"] = {"echo", "original"};
  writeProfile(profile);
  ShortcutEditModel model;
  model.load();
  model.setManaged(true);
  model.reset("window.close");
  model.reset("custom.first");
  profile.bindings["window.close"] = {};
  profile.approved.clear();
  profile.applications["app.test"] = "two.desktop";
  profile.commands["custom.first"] = {"echo", "changed argument"};
  profile.bindings["custom.second"] = {};
  profile.names["custom.second"] = "Example";
  profile.commands["custom.second"] = {"echo"};
  writeProfile(profile);
  model.save();
  auto changes = model.conflictRow()["changes"].toList();
  ASSERT_EQ(changes.size(), 5);
  EXPECT_EQ(changes[2].toMap()["name"], "Example (custom.first)");
  EXPECT_EQ(changes[3].toMap()["name"], "Example (custom.second)");
  EXPECT_EQ(field(model, "", "Management")["values"].toList(), (QVariantList{"Off", "Off", "On"}));
  EXPECT_EQ(field(model, "window.close", "Shortcuts")["values"].toList(),
            (QVariantList{QStringList{"Alt+F4"}, "Disabled", "Use defaults"}));
  auto approval = field(model, "window.close", "Replacement approval");
  EXPECT_EQ(approval["combination"], "Alt+F4");
  EXPECT_EQ(approval["values"].toList(), (QVariantList{"Approved", "Not approved", "Not approved"}));
  EXPECT_EQ(field(model, "app.test", "Application")["values"].toList(),
            (QVariantList{"one.desktop", "two.desktop", "one.desktop"}));
  auto command = field(model, "custom.first", "Command");
  EXPECT_EQ(command["values"].toList(), (QVariantList{"Unchanged", "Modified", "Removed"}));
  EXPECT_EQ(command["commands"].toStringList().value(1), "'echo' 'changed argument'");
  EXPECT_EQ(field(model, "custom.second", "Action")["values"].toList(),
            (QVariantList{"Not present", "Present", "Not present"}));
  EXPECT_EQ(field(model, "custom.second", "Command")["values"].toList().value(1), "Added");
}

TEST_F(ShortcutTest, FailedApplyPreservesNewerRevision) {
  C::ShortcutProfile profile;
  profile.bindings["custom.test"] = {"Super+F9", "Super+F10"};
  profile.names["custom.test"] = "rollback";
  profile.commands["custom.test"] = {"echo"};
  writeProfile(profile);
  const auto path = QString::fromStdString(C::resolveShortcutsPath().value->string());
  QFile helper(dir.filePath("holonight-shortcut"));
  ASSERT_TRUE(helper.open(QIODevice::WriteOnly));
  helper.write(
      "#!/bin/sh\n[ \"$1\" = apply ] || exit 1\n/bin/cp \"$XDG_CONFIG_HOME/newer\" "
      "\"$XDG_CONFIG_HOME/holonight/shortcuts.toml\"\nexit 1\n");
  helper.close();
  ASSERT_TRUE(helper.setPermissions(QFile::ReadOwner | QFile::ExeOwner));
  QFile baseline(path);
  ASSERT_TRUE(baseline.open(QIODevice::ReadOnly));
  const auto newer = baseline.readAll().replace("rollback", "newer");
  QFile competing(dir.filePath("newer"));
  ASSERT_TRUE(competing.open(QIODevice::WriteOnly));
  competing.write(newer);
  competing.close();
  qputenv("HOLONIGHT_SESSION_RUN_DIR", dir.path().toUtf8());
  ShortcutEditModel model;
  model.load();
  model.remove("custom.test", "Super+F10");
  QSignalSpy done(&model, &ShortcutEditModel::saved);
  model.save();
  ASSERT_TRUE(!done.empty() || done.wait(2000));
  EXPECT_TRUE(done.first().first().toString().contains("rollback refused"));
  EXPECT_TRUE(model.conflict());
  EXPECT_EQ(C::readShortcuts().value->names.at("custom.test"), "newer");
  EXPECT_EQ(field(model, "custom.test", "Action name")["values"].toList(),
            (QVariantList{"rollback", "newer", "rollback"}));
  EXPECT_EQ(field(model, "custom.test", "Shortcuts")["values"].toList().value(2).toStringList(),
            QStringList{"Super+F9"});
}

TEST_F(ShortcutTest, CommentOnlyRevisionStillShowsDraft) {
  writeProfile({});
  ShortcutEditModel model;
  model.load();
  model.setManaged(true);
  QFile file(QString::fromStdString(C::resolveShortcutsPath().value->string()));
  ASSERT_TRUE(file.open(QIODevice::Append));
  file.write("\n# comment\n");
  file.close();
  model.save();
  ASSERT_TRUE(model.conflict());
  EXPECT_TRUE(model.conflictRow()["sameSettings"].toBool());
  EXPECT_EQ(model.conflictRow()["changes"].toList().size(), 1);
}
TEST_F(ShortcutTest, PhysicalPositionIgnoresGroupShiftAndRepeat) {
  ShortcutRecorder recorder;
  QSignalSpy captured(&recorder, &ShortcutRecorder::captured);
  QSignalSpy cancelled(&recorder, &ShortcutRecorder::cancelled);
  recorder.start();
  QKeyEvent repeat(QEvent::KeyPress, Qt::Key_A, Qt::ShiftModifier, 38, 65, 0, {}, true);
  QCoreApplication::sendEvent(qGuiApp, &repeat);
  EXPECT_TRUE(captured.isEmpty());
  QKeyEvent key(QEvent::KeyPress, Qt::Key_Q, Qt::ShiftModifier, 38, 81, 0);
  QCoreApplication::sendEvent(qGuiApp, &key);
  ASSERT_EQ(captured.count(), 1);
  EXPECT_EQ(captured.first().first().toString(), "Shift+a");
  recorder.start();
  QKeyEvent escape(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
  QCoreApplication::sendEvent(qGuiApp, &escape);
  EXPECT_EQ(cancelled.count(), 1);
  QCoreApplication::sendEvent(qGuiApp, &key);
  EXPECT_EQ(captured.count(), 1);
}
}  // namespace
