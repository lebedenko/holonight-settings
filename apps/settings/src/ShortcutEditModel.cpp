// SPDX-License-Identifier: GPL-3.0-or-later
#include "ShortcutEditModel.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

#include <holonight_system/compositor/CompositorFactory.h>
#include <holonight_system/compositor/KeyboardShortcuts.h>
namespace C = HoloNight::Config;
namespace K = KeyboardShortcuts;
namespace {
QString q(const std::string& text) { return QString::fromStdString(text); }
QString quotedCommand(const std::vector<std::string>& argv) {
  QStringList args;
  for (const auto& arg : argv) args << "'" + q(arg).replace("'", "'\\''") + "'";
  return args.join(' ');
}
QString helper() {
  auto local = QCoreApplication::applicationDirPath() + "/holonight-shortcut";
  return QFileInfo(local).isExecutable() ? local : QStandardPaths::findExecutable("holonight-shortcut");
}
QString read(QString path) {
  QFile f(path);
  return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString{};
}
QString output(QString program, QStringList args) {
  if (program.isEmpty()) return {};
  QProcess p;
  p.start(program, args);
  if (!p.waitForFinished(2000) || p.exitStatus() != QProcess::NormalExit || p.exitCode()) return {};
  return QString::fromUtf8(p.readAllStandardOutput());
}
QString title(QString id) {
  static const QMap<QString, QString> titles{{"shell.launcher", QObject::tr("Toggle launcher")},
                                             {"shell.clipboard", QObject::tr("Toggle clipboard")},
                                             {"shell.workspace-overview", QObject::tr("Toggle workspace overview")},
                                             {"shell.window-overview", QObject::tr("Toggle window overview")},
                                             {"shell.sidebar", QObject::tr("Open sidebar")},
                                             {"app.files", QObject::tr("Files")},
                                             {"app.settings", QObject::tr("Settings")},
                                             {"app.terminal", QObject::tr("Open Terminal")},
                                             {"window.close", QObject::tr("Close window")},
                                             {"window.minimize", QObject::tr("Minimize window")},
                                             {"window.maximize", QObject::tr("Maximize window")},
                                             {"window.fullscreen", QObject::tr("Toggle fullscreen")},
                                             {"window.next", QObject::tr("Next window")},
                                             {"window.previous", QObject::tr("Previous window")},
                                             {"window.show-desktop", QObject::tr("Show desktop")},
                                             {"workspace.previous", QObject::tr("Previous workspace")},
                                             {"workspace.next", QObject::tr("Next workspace")},
                                             {"window.focus.left", QObject::tr("Focus left")},
                                             {"window.focus.right", QObject::tr("Focus right")},
                                             {"window.focus.up", QObject::tr("Focus up")},
                                             {"window.focus.down", QObject::tr("Focus down")}};
  if (id.startsWith("workspace.activate.")) return QObject::tr("Switch to workspace %1").arg(id.section('.', -1));
  if (id.startsWith("workspace.move-window."))
    return QObject::tr("Move window to workspace %1").arg(id.section('.', -1));
  return titles.value(id, id);
}
QString category(QString id) {
  if (id.startsWith("shell.")) return QObject::tr("HoloNight Shell");
  if (id.startsWith("app.")) return QObject::tr("Applications");
  if (id.startsWith("window.")) return QObject::tr("Windows");
  if (id.startsWith("workspace.")) return QObject::tr("Workspaces");
  return QObject::tr("Custom commands");
}
}  // namespace
ShortcutEditModel::ShortcutEditModel() {
  connect(&watcher_, &QFileSystemWatcher::fileChanged, this, &ShortcutEditModel::refresh);
  connect(&watcher_, &QFileSystemWatcher::directoryChanged, this, &ShortcutEditModel::refresh);
  connect(&recorder_, &ShortcutRecorder::preview, this, &ShortcutEditModel::preview);
  connect(&recorder_, &ShortcutRecorder::captured, this, &ShortcutEditModel::captured);
  connect(&recorder_, &ShortcutRecorder::cancelled, this, &ShortcutEditModel::cancelled);
}
void ShortcutEditModel::load() {
  loaded_ = true;
  session_ = selectCompositorBackend(QProcessEnvironment::systemEnvironment());
  if (session_ == "labwc" && qEnvironmentVariable("HOLONIGHT_LABWC_VARIANT") == "desktop") session_ = "desktop";
  inspect();
  const QString executable = helper();
  if (!executable.isEmpty() && !scanning_) {
    scanning_ = true;
    auto* scan = new QProcess(this);
    connect(scan, &QProcess::finished, this, [this, scan](int code, QProcess::ExitStatus status) {
      scanning_ = false;
      scan->deleteLater();
      if (code || status != QProcess::NormalExit) return;
      const auto catalog = QJsonDocument::fromJson(scan->readAllStandardOutput());
      if (!catalog.isArray()) return;
      applications_ = catalog.array().toVariantList();
      appNames_.clear();
      for (const auto& item : applications_) {
        const auto row = item.toMap();
        appNames_[row["id"].toString()] = row["name"].toString();
      }
      emit changed();
    });
    connect(scan, &QProcess::errorOccurred, this, [this, scan](QProcess::ProcessError error) {
      if (error != QProcess::FailedToStart) return;
      scanning_ = false;
      scan->deleteLater();
    });
    QTimer::singleShot(5000, scan, &QProcess::kill);
    scan->start(executable, {"applications"});
  }
  refresh();
}
void ShortcutEditModel::inspect() {
  auto dir = qEnvironmentVariable("HOLONIGHT_SESSION_RUN_DIR");
  auto path = dir.isEmpty() ? QString{} : read(dir + "/shortcuts.native");
  source_ = path == ":bundled:" ? path : QDir::isAbsolutePath(path) ? read(path) : QString{};
  bool optionsKnown = true;
  bool layoutToggle = source_.contains("grp:win_space_toggle");
  if (session_ == "hyprland" && path != ":bundled:") {
    auto ipc = output("hyprctl", {"-j", "binds"});
    if (QJsonDocument::fromJson(ipc.toUtf8()).isArray()) source_ = ipc;
    const auto options = output("hyprctl", {"-j", "getoption", "input:kb_options"});
    const auto value = QJsonDocument::fromJson(options.toUtf8()).object().value("str");
    optionsKnown = value.isString();
    if (optionsKnown) layoutToggle = value.toString().split(',').contains("grp:win_space_toggle");
  }
  native_ = K::inspect(session_, source_, &complete_);
  if (!optionsKnown || (source_.isEmpty() && session_ != "desktop" && session_ != "labwc")) complete_ = false;
  reserved_ = K::layoutShortcut(session_);
  if (layoutToggle) reserved_ = "Super+space";
}
void ShortcutEditModel::refresh() {
  if (applying_) return;
  auto path = C::resolveShortcutsPath();
  auto doc = path ? C::readDocument(*path.value) : C::Result<Document>{};
  auto profile = doc ? C::decodeShortcuts(*doc.value) : C::Result<Profile>{};
  if (!profile) {
    error_ = tr("Cannot read shortcuts.toml. Correct the document before saving.");
    emit changed();
    return;
  }
  error_.clear();
  latest_ = *doc.value;
  if (!dirty()) {
    document_ = latest_;
    baseline_ = draft_ = *profile.value;
  }
  QString file = q(path.value->string());
  auto parent = QFileInfo(file).absoluteDir();
  while (!parent.exists() && !parent.isRoot()) parent = QFileInfo(parent.absolutePath()).absoluteDir();
  if (!watcher_.directories().contains(parent.path())) {
    if (!watcher_.directories().empty()) watcher_.removePaths(watcher_.directories());
    watcher_.addPath(parent.path());
  }
  if (latest_.revision.exists && !watcher_.files().contains(file)) watcher_.addPath(file);
  emit changed();
}
void ShortcutEditModel::resolve(bool keep) {
  if (!loaded_) return;
  refresh();
  if (!error_.isEmpty()) {
    if (!keep) draft_ = baseline_;
    emit changed();
    return;
  }
  document_ = latest_;
  baseline_ = *C::decodeShortcuts(document_).value;
  if (!keep) draft_ = baseline_;
  emit changed();
}
QVariantMap ShortcutEditModel::conflictRow() const {
  const auto decoded = C::decodeShortcuts(latest_);
  const auto& disk = *decoded.value;
  const Profile* profiles[] = {&baseline_, &disk, &draft_};
  QVariantList changes;
  auto compare = [&](const QString& label, auto value, QVariantMap field = {}) {
    QVariantList values{value(baseline_), value(disk), value(draft_)};
    if (values[0] == values[1] && values[0] == values[2]) return QVariantMap{};
    field.insert("label", label);
    field.insert("values", values);
    return field;
  };
  auto management = compare(tr("Management"), [](const Profile& p) { return p.enabled ? tr("On") : tr("Off"); });
  if (!management.isEmpty()) changes.append(QVariantMap{{"name", QString{}}, {"fields", QVariantList{management}}});

  // All commands and application entries have a binding, even when disabled.
  std::map<std::string, QString> names;
  QMap<QString, int> counts;
  for (auto* profile : profiles) {
    for (const auto& [id, keys] : profile->bindings) {
      if (names.contains(id)) continue;
      QString name = title(q(id));
      if (profile->names.contains(id)) name = q(profile->names.at(id));
      if (profile->applications.contains(id)) {
        const auto desktop = q(profile->applications.at(id));
        name = appNames_.value(desktop, desktop);
      }
      names[id] = name;
      ++counts[name];
    }
  }
  const auto absent = tr("Not present");
  for (const auto& [id, name] : names) {
    QVariantList fields;
    auto add = [&](const QVariantMap& field) {
      if (!field.isEmpty()) fields.append(field);
    };
    const bool command = std::ranges::any_of(profiles, [&](auto* p) { return p->commands.contains(id); });
    const bool application = std::ranges::any_of(profiles, [&](auto* p) { return p->applications.contains(id); });
    if (command || application)
      add(compare(tr("Action"), [&](const Profile& p) { return p.bindings.contains(id) ? tr("Present") : absent; }));
    if (command) {
      add(compare(tr("Action name"),
                  [&](const Profile& p) { return p.names.contains(id) ? q(p.names.at(id)) : absent; }));
    }
    if (application)
      add(compare(tr("Application"), [&](const Profile& p) {
        if (!p.applications.contains(id)) return absent;
        auto desktop = q(p.applications.at(id));
        return appNames_.contains(desktop) ? tr("%1 (%2)").arg(appNames_[desktop], desktop) : desktop;
      }));
    std::set<std::string> keys;
    add(compare(tr("Shortcuts"), [&](const Profile& p) -> QVariant {
      if (!p.bindings.contains(id)) return command || application ? absent : tr("Use defaults");
      const auto& alternatives = p.bindings.at(id);
      if (alternatives.empty()) return tr("Disabled");
      QStringList result;
      for (const auto& key : alternatives) {
        result << q(key);
        keys.insert(key);
      }
      return result;
    }));
    for (const auto& key : keys) {
      add(compare(tr("Replacement approval"),
                  [&](const Profile& p) { return p.approved.contains(key) ? tr("Approved") : tr("Not approved"); },
                  {{"combination", q(key)}}));
    }
    if (command) {
      auto field = compare(tr("Command"), [&](const Profile& p) {
        if (!p.commands.contains(id)) return baseline_.commands.contains(id) ? tr("Removed") : absent;
        if (!baseline_.commands.contains(id)) return tr("Added");
        return p.commands.at(id) == baseline_.commands.at(id) ? tr("Unchanged") : tr("Modified");
      });
      if (!field.isEmpty()) {
        QStringList lines;
        for (auto* p : profiles) lines << (p->commands.contains(id) ? quotedCommand(p->commands.at(id)) : absent);
        field.insert("commands", lines);
        add(field);
      }
    }
    if (!fields.empty())
      changes.append(QVariantMap{
          {"action", q(id)}, {"name", counts[name] > 1 ? tr("%1 (%2)").arg(name, q(id)) : name}, {"fields", fields}});
  }
  return {{"domain", "Shortcuts"},
          {"property", "profile"},
          {"label", tr("Shortcut profile")},
          {"sameSettings", baseline_ == disk},
          {"changes", changes}};
}
QString ShortcutEditModel::status() const {
  if (!error_.isEmpty()) return error_;
  if (conflict()) return tr("Shortcuts changed on disk. Save to resolve or discard your edits.");
  QStringList info;
  if (qEnvironmentVariableIsEmpty("HOLONIGHT_SESSION_RUN_DIR"))
    info << tr("Changes apply in a managed HoloNight session.");
  if (!complete_) info << tr("Some native bindings could not be checked. Dynamic configuration may conflict.");
  return info.join(" ");
}
void ShortcutEditModel::setManaged(bool enabled) {
  draft_.enabled = enabled;
  emit changed();
}
QStringList ShortcutEditModel::keys(QString id) const {
  auto it = draft_.bindings.find(id.toStdString());
  if (it == draft_.bindings.end()) {
    auto result = native_.keys(id);
    for (const auto& [other, list] : draft_.bindings)
      for (const auto& key : list)
        if (draft_.approved.contains(key)) result.removeAll(q(key));
    return result;
  }
  QStringList result;
  for (const auto& key : it->second) result << q(key);
  return result;
}
QVariantList ShortcutEditModel::rows() const {
  QStringList ids = K::actions();
  QList<K::Binding> bindings;
  for (const auto& [id, list] : draft_.bindings) {
    if (!ids.contains(q(id))) ids << q(id);
    for (const auto& key : list) bindings.append({q(id), q(key), draft_.approved.contains(key)});
  }
  auto conflicts = K::render(session_, bindings, source_, reserved_).conflicts;
  QVariantList rows;
  for (const auto& id : ids) {
    auto key = id.toStdString();
    QString name = title(id), line;
    QStringList issues;
    if (draft_.applications.contains(key)) {
      auto desktop = q(draft_.applications.at(key));
      name = appNames_.value(desktop, desktop);
      if (!scanning_ && !appNames_.contains(desktop)) issues << tr("Application unavailable");
    }
    if (draft_.commands.contains(key)) {
      name = q(draft_.names.at(key));
      line = quotedCommand(draft_.commands.at(key));
    }
    if (!K::available(session_, id)) issues << tr("Unavailable in this session");
    auto combos = keys(id);
    const bool unavailable = !issues.isEmpty();
    const bool conflicting = std::ranges::any_of(combos, [&](const auto& combo) { return conflicts.contains(combo); });
    for (const auto& combo : combos)
      if (conflicts.contains(combo)) issues << tr("%1 inactive (%2)").arg(combo, title(conflicts[combo]));
    rows.append(QVariantMap{{"action", id},
                            {"name", name},
                            {"category", category(id)},
                            {"keys", combos},
                            {"defaults", native_.keys(id)},
                            {"unavailable", unavailable},
                            {"conflicting", conflicting},
                            {"line", line},
                            {"issue", issues.join(" · ")},
                            {"removable", draft_.commands.contains(key) || draft_.applications.contains(key)},
                            {"overridden", draft_.bindings.contains(key)}});
  }
  return rows;
}
void ShortcutEditModel::prune() {
  std::erase_if(draft_.approved, [this](const auto& key) {
    return std::ranges::none_of(
        draft_.bindings, [&](const auto& pair) { return std::ranges::find(pair.second, key) != pair.second.end(); });
  });
  emit changed();
}
void ShortcutEditModel::reset(QString id) {
  if (id.isEmpty()) {
    draft_ = Profile{};
    draft_.enabled = true;
  } else {
    auto key = id.toStdString();
    draft_.bindings.erase(key);
    draft_.commands.erase(key);
    draft_.applications.erase(key);
    draft_.names.erase(key);
  }
  prune();
}
void ShortcutEditModel::remove(QString id, QString combo) {
  auto list = keys(id);
  auto& out = draft_.bindings[id.toStdString()];
  out.clear();
  if (!combo.isEmpty())
    for (const auto& item : list)
      if (item != combo) out.push_back(item.toStdString());
  prune();
}
QString ShortcutEditModel::assign(QString id, QString previous, QString text, bool approve) {
  auto result = C::normalizeShortcut(text.trimmed().toStdString());
  if (!result) return tr("Enter a single key with optional modifiers.");
  auto combo = q(*result.value);
  if (combo == reserved_) return tr("Reserved for keyboard layout switching.");
  auto list = keys(id);
  if (list.contains(combo) && combo != previous) return tr("Already assigned to this action.");
  QString owner;
  for (const auto& [other, items] : draft_.bindings)
    if (q(other) != id && std::ranges::find(items, *result.value) != items.end()) owner = q(other);
  auto native = native_.value(combo);
  const bool recognized = session_ == "labwc" || session_ == "desktop" || source_ == ":bundled:" ||
                          (session_ == "hyprland" && combo == "Super+Return" && native == "app.terminal");
  if (!approve && (!owner.isEmpty() || (!native.isEmpty() && (!recognized || native != id)))) {
    auto conflict = owner.isEmpty() ? title(native) : title(owner);
    if (owner.isEmpty() && session_ == "hyprland" && !recognized && conflict == native)
      conflict = tr("a personal Hyprland shortcut");
    for (const auto& row : rows())
      if (row.toMap()["action"].toString() == owner) conflict = row.toMap()["name"].toString();
    return "replace:" + conflict;
  }
  if (!owner.isEmpty()) std::erase(draft_.bindings[owner.toStdString()], *result.value);
  if (approve) draft_.approved.insert(*result.value);
  int index = list.indexOf(previous);
  if (index < 0)
    list << combo;
  else
    list[index] = combo;
  auto& out = draft_.bindings[id.toStdString()];
  out.clear();
  for (const auto& item : list) out.push_back(item.toStdString());
  prune();
  return {};
}
QString ShortcutEditModel::command(QString id, QString name, QString line) {
  auto parsed = C::parseShortcutCommand(line.toStdString());
  if (!parsed) return q(parsed.diagnostics.front().message);
  if (name.trimmed().isEmpty()) return tr("Enter a command name.");
  if (!id.isEmpty() && !draft_.commands.contains(id.toStdString())) return tr("This command has been removed.");
  if (id.isEmpty()) id = "custom." + QUuid::createUuid().toString(QUuid::WithoutBraces);
  auto key = id.toStdString();
  draft_.commands[key] = *parsed.value;
  draft_.names[key] = name.trimmed().toStdString();
  draft_.bindings.try_emplace(key);
  emit changed();
  emit actionReady(q(key));
  return {};
}
void ShortcutEditModel::addApplication(QString desktop) {
  if (!appNames_.contains(desktop)) return;
  for (const auto& [id, app] : draft_.applications)
    if (q(app) == desktop) {
      emit actionReady(q(id));
      return;
    }
  auto key = ("app." + QUuid::createUuid().toString(QUuid::WithoutBraces)).toStdString();
  draft_.applications[key] = desktop.toStdString();
  draft_.bindings.try_emplace(key);
  emit changed();
  emit actionReady(q(key));
}
void ShortcutEditModel::save() {
  refresh();
  if (!error_.isEmpty() || conflict()) {
    emit saved(status());
    return;
  }
  inspect();
  auto staged = C::stageShortcuts(document_, draft_);
  auto finish = [this, staged, submitted = draft_](int code, QString diagnostic) {
    applying_ = false;
    const auto& result = staged.result;
    QString message;
    if (code == 0 || code == 2) {
      document_ = latest_ = *result.snapshot;
      baseline_ = submitted;
      message = code == 0 ? tr("Shortcuts applied.") : tr("Shortcuts saved for the next managed session.");
    } else if (result.snapshot && staged.previous &&
               C::restoreDocument(document_.path, result.snapshot->revision, *staged.previous).status !=
                   C::SaveStatus::Success) {
      message = tr("Shortcut rollback refused. Check changes on disk.");
    } else {
      message = tr("Shortcuts were not applied. Previous profile retained.");
    }
    refresh();
    emit saved((message + " " + diagnostic).trimmed());
  };
  if (staged.result.status != C::SaveStatus::Success) {
    const auto& errors = staged.result.diagnostics;
    finish(1, errors.empty() ? QString{} : q(errors.front().message));
    return;
  }
  if (qEnvironmentVariableIsEmpty("HOLONIGHT_SESSION_RUN_DIR")) {
    finish(2, {});
    return;
  }
  applying_ = true;
  auto* process = new QProcess(this);
  connect(process, &QProcess::finished, this, [process, finish](int code, QProcess::ExitStatus status) {
    process->deleteLater();
    finish(status == QProcess::NormalExit ? code : 1, QString::fromUtf8(process->readAllStandardError()));
  });
  connect(process, &QProcess::errorOccurred, this, [process, finish](QProcess::ProcessError error) {
    if (error != QProcess::FailedToStart) return;
    process->deleteLater();
    finish(1, process->errorString());
  });
  QTimer::singleShot(40000, process, &QProcess::kill);
  process->start(helper(), {"apply", session_});
}
