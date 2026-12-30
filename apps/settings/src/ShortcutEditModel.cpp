// SPDX-License-Identifier: GPL-3.0-or-later
#include "ShortcutEditModel.h"

#include <QCoreApplication>
#include <QDir>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include <QSet>
#include <QStandardPaths>
#include <QTimer>
#include <QUuid>

#include <array>
#include <holonight/search/index.h>
#include <holonight_system/compositor/CompositorFactory.h>
#include <holonight_system/compositor/KeyboardShortcuts.h>
namespace C = HoloNight::Config;
namespace K = KeyboardShortcuts;
namespace {
QString q(const std::string& text) { return QString::fromStdString(text); }
QString quotedCommand(const std::vector<std::string>& argv) {
  QStringList args;
  for (const auto& arg : argv) {
    args << "'" + q(arg).replace("'", "'\\''") + "'";
  }
  return args.join(' ');
}
QString helper() {
  auto local = QCoreApplication::applicationDirPath() + "/holonight-shortcut";
  return QFileInfo(local).isExecutable() ? local : QStandardPaths::findExecutable("holonight-shortcut");
}
QString read(const QString& path) {
  QFile file(path);
  return file.open(QIODevice::ReadOnly) ? QString::fromUtf8(file.readAll()) : QString{};
}
QString output(const QString& program, const QStringList& args) {
  if (program.isEmpty()) {
    return {};
  }
  QProcess process;
  process.start(program, args);
  if (!process.waitForFinished(2000) || process.exitStatus() != QProcess::NormalExit || (process.exitCode() != 0)) {
    return {};
  }
  return QString::fromUtf8(process.readAllStandardOutput());
}
QString title(const QString& actionId) {
  static const QMap<QString, QString> titles{
      {"shell.launcher", QObject::tr("Toggle launcher")},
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
      {"window.focus.down", QObject::tr("Focus down")},
  };
  if (actionId.startsWith("workspace.activate.")) {
    return QObject::tr("Switch to workspace %1").arg(actionId.section('.', -1));
  }
  if (actionId.startsWith("workspace.move-window.")) {
    return QObject::tr("Move window to workspace %1").arg(actionId.section('.', -1));
  }
  return titles.value(actionId, actionId);
}
QString category(const QString& actionId) {
  if (actionId.startsWith("shell.")) {
    return QObject::tr("HoloNight Shell");
  }
  if (actionId.startsWith("app.")) {
    return QObject::tr("Applications");
  }
  if (actionId.startsWith("window.")) {
    return QObject::tr("Windows");
  }
  if (actionId.startsWith("workspace.")) {
    return QObject::tr("Workspaces");
  }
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
  if (session_ == "labwc" && qEnvironmentVariable("HOLONIGHT_LABWC_VARIANT") == "desktop") {
    session_ = "desktop";
  }
  inspect();
  const QString executable = helper();
  if (!executable.isEmpty() && !scanning_) {
    scanning_ = true;
    auto* scan = new QProcess(this);
    connect(scan, &QProcess::finished, this, [this, scan](int code, QProcess::ExitStatus status) {
      scanning_ = false;
      scan->deleteLater();
      if (code || status != QProcess::NormalExit) {
        return;
      }
      const auto catalog = QJsonDocument::fromJson(scan->readAllStandardOutput());
      if (!catalog.isArray()) {
        return;
      }
      applications_ = catalog.array().toVariantList();
      appNames_.clear();
      for (const auto& item : applications_) {
        const auto row = item.toMap();
        appNames_[row["id"].toString()] = row["name"].toString();
      }
      emit changed();
    });
    connect(scan, &QProcess::errorOccurred, this, [this, scan](QProcess::ProcessError error) {
      if (error != QProcess::FailedToStart) {
        return;
      }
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
  if (path == ":bundled:") {
    source_ = path;
  } else {
    source_ = QDir::isAbsolutePath(path) ? read(path) : QString{};
  }
  bool optionsKnown = true;
  bool layoutToggle = source_.contains("grp:win_space_toggle");
  if (session_ == "hyprland" && path != ":bundled:") {
    auto ipc = output("hyprctl", {"-j", "binds"});
    if (QJsonDocument::fromJson(ipc.toUtf8()).isArray()) {
      source_ = std::move(ipc);
    }
    const auto options = output("hyprctl", {"-j", "getoption", "input:kb_options"});
    const auto value = QJsonDocument::fromJson(options.toUtf8()).object().value("str");
    optionsKnown = value.isString();
    if (optionsKnown) {
      layoutToggle = value.toString().split(',').contains("grp:win_space_toggle");
    }
  }
  native_ = K::inspect(session_, source_, &complete_);
  if (!optionsKnown || (source_.isEmpty() && session_ != "desktop" && session_ != "labwc")) {
    complete_ = false;
  }
  reserved_ = K::layoutShortcut(session_);
  if (layoutToggle) {
    reserved_ = "Super+space";
  }
}
void ShortcutEditModel::refresh() {
  if (applying_) {
    return;
  }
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
  while (!parent.exists() && !parent.isRoot()) {
    parent = QFileInfo(parent.absolutePath()).absoluteDir();
  }
  if (!watcher_.directories().contains(parent.path())) {
    if (!watcher_.directories().empty()) {
      watcher_.removePaths(watcher_.directories());
    }
    watcher_.addPath(parent.path());
  }
  if (latest_.revision.exists && !watcher_.files().contains(file)) {
    watcher_.addPath(file);
  }
  emit changed();
}
void ShortcutEditModel::resolve(bool keep) {
  if (!loaded_) {
    return;
  }
  refresh();
  if (!error_.isEmpty()) {
    if (!keep) {
      draft_ = baseline_;
    }
    emit changed();
    return;
  }
  document_ = latest_;
  baseline_ = *C::decodeShortcuts(document_).value;
  if (!keep) {
    draft_ = baseline_;
  }
  emit changed();
}
namespace {
std::map<std::string, QString> actionNames(const std::array<const C::ShortcutProfile*, 3>& profiles,
                                           const QMap<QString, QString>& appNames, QMap<QString, int>& counts) {
  // All commands and application entries have a binding, even when disabled.
  std::map<std::string, QString> names;
  for (const auto* profile : profiles) {
    for (const auto& [actionId, keys] : profile->bindings) {
      if (names.contains(actionId)) {
        continue;
      }
      QString name = title(q(actionId));
      if (profile->names.contains(actionId)) {
        name = q(profile->names.at(actionId));
      }
      if (profile->applications.contains(actionId)) {
        const auto desktop = q(profile->applications.at(actionId));
        name = appNames.value(desktop, desktop);
      }
      names[actionId] = name;
      ++counts[name];
    }
  }
  return names;
}

void compareAction(const std::string& actionId, const auto& compare, const auto& add, bool command, bool application,
                   const QMap<QString, QString>& appNames) {
  using Profile = C::ShortcutProfile;
  const auto absent = ShortcutEditModel::tr("Not present");
  if (command || application) {
    add(compare(ShortcutEditModel::tr("Action"), [&](const Profile& profile) {
      return profile.bindings.contains(actionId) ? ShortcutEditModel::tr("Present") : absent;
    }));
  }
  if (command) {
    add(compare(ShortcutEditModel::tr("Action name"), [&](const Profile& profile) {
      return profile.names.contains(actionId) ? q(profile.names.at(actionId)) : absent;
    }));
  }
  if (application) {
    add(compare(ShortcutEditModel::tr("Application"), [&](const Profile& profile) {
      if (!profile.applications.contains(actionId)) {
        return ShortcutEditModel::tr("Not present");
      }
      auto desktop = q(profile.applications.at(actionId));
      return appNames.contains(desktop) ? ShortcutEditModel::tr("%1 (%2)").arg(appNames[desktop], desktop) : desktop;
    }));
  }
}
void compareKeys(const std::string& actionId, const auto& compare, const auto& add, bool custom) {
  using Profile = C::ShortcutProfile;
  const auto absent = ShortcutEditModel::tr("Not present");
  std::set<std::string> keys;
  add(compare(ShortcutEditModel::tr("Shortcuts"), [&](const Profile& profile) -> QVariant {
    if (!profile.bindings.contains(actionId)) {
      return custom ? absent : ShortcutEditModel::tr("Use defaults");
    }
    const auto& alternatives = profile.bindings.at(actionId);
    if (alternatives.empty()) {
      return ShortcutEditModel::tr("Disabled");
    }
    QStringList result;
    for (const auto& key : alternatives) {
      result << q(key);
      keys.insert(key);
    }
    return result;
  }));
  for (const auto& key : keys) {
    add(compare(ShortcutEditModel::tr("Replacement approval"),
                [&](const Profile& profile) {
                  return profile.approved.contains(key) ? ShortcutEditModel::tr("Approved")
                                                        : ShortcutEditModel::tr("Not approved");
                },
                {{"combination", q(key)}}));
  }
}
void compareCommand(const std::string& actionId, const auto& compare, const auto& add, const auto& profiles,
                    const C::ShortcutProfile& baseline) {
  using Profile = C::ShortcutProfile;
  const auto absent = ShortcutEditModel::tr("Not present");

  auto field = compare(ShortcutEditModel::tr("Command"), [&](const Profile& profile) {
    if (!profile.commands.contains(actionId)) {
      return baseline.commands.contains(actionId) ? ShortcutEditModel::tr("Removed") : absent;
    }
    if (!baseline.commands.contains(actionId)) {
      return ShortcutEditModel::tr("Added");
    }
    return profile.commands.at(actionId) == baseline.commands.at(actionId) ? ShortcutEditModel::tr("Unchanged")
                                                                           : ShortcutEditModel::tr("Modified");
  });
  if (!field.isEmpty()) {
    QStringList lines;
    for (const auto* profile : profiles) {
      lines << (profile->commands.contains(actionId) ? quotedCommand(profile->commands.at(actionId)) : absent);
    }
    field.insert("commands", lines);
    add(field);
  }
}
}  // namespace
QVariantMap ShortcutEditModel::conflictRow() const {
  const auto decoded = C::decodeShortcuts(latest_);
  const auto& disk = *decoded.value;
  const std::array<const Profile*, 3> profiles = {&baseline_, &disk, &draft_};
  QVariantList changes;
  auto compare = [&](const QString& label, auto value, QVariantMap field = {}) {
    QVariantList values{value(baseline_), value(disk), value(draft_)};
    if (values[0] == values[1] && values[0] == values[2]) {
      return QVariantMap{};
    }
    field.insert("label", label);
    field.insert("values", values);
    return field;
  };
  auto management =
      compare(tr("Management"), [](const Profile& profile) { return profile.enabled ? tr("On") : tr("Off"); });
  if (!management.isEmpty()) {
    changes.append(QVariantMap{{"name", QString{}}, {"fields", QVariantList{management}}});
  }

  QMap<QString, int> counts;
  const auto names = actionNames(profiles, appNames_, counts);
  for (const auto& [actionId, name] : names) {
    QVariantList fields;
    auto add = [&](const QVariantMap& field) {
      if (!field.isEmpty()) {
        fields.append(field);
      }
    };
    const bool command =
        std::ranges::any_of(profiles, [&](const auto* profile) { return profile->commands.contains(actionId); });
    const bool application =
        std::ranges::any_of(profiles, [&](const auto* profile) { return profile->applications.contains(actionId); });
    compareAction(actionId, compare, add, command, application, appNames_);
    compareKeys(actionId, compare, add, command || application);
    if (command) {
      compareCommand(actionId, compare, add, profiles, baseline_);
    }
    if (!fields.empty()) {
      changes.append(QVariantMap{
          {"action", q(actionId)},
          {"name", counts[name] > 1 ? tr("%1 (%2)").arg(name, q(actionId)) : name},
          {"fields", fields},
      });
    }
  }
  return {
      {"domain", "Shortcuts"},
      {"property", "profile"},
      {"label", tr("Shortcut profile")},
      {"sameSettings", baseline_ == disk},
      {"changes", changes},
  };
}
QString ShortcutEditModel::status() const {
  if (!error_.isEmpty()) {
    return error_;
  }
  if (conflict()) {
    return tr("Shortcuts changed on disk. Save to resolve or discard your edits.");
  }
  QStringList info;
  if (qEnvironmentVariableIsEmpty("HOLONIGHT_SESSION_RUN_DIR")) {
    info << tr("Changes apply in a managed HoloNight session.");
  }
  if (!complete_) {
    info << tr("Some native bindings could not be checked. Dynamic configuration may conflict.");
  }
  return info.join(" ");
}
void ShortcutEditModel::setManaged(bool enabled) {
  draft_.enabled = enabled;
  emit changed();
}
QStringList ShortcutEditModel::keys(const QString& actionId) const {
  auto binding = draft_.bindings.find(actionId.toStdString());
  if (binding == draft_.bindings.end()) {
    auto result = native_.keys(actionId);
    for (const auto& [other, list] : draft_.bindings) {
      for (const auto& key : list) {
        if (draft_.approved.contains(key)) {
          result.removeAll(q(key));
        }
      }
    }
    return result;
  }
  QStringList result;
  for (const auto& key : binding->second) {
    result << q(key);
  }
  return result;
}
QVariantList ShortcutEditModel::rows() const {
  QStringList ids = K::actions();
  QList<K::Binding> bindings;
  for (const auto& [actionId, list] : draft_.bindings) {
    if (!ids.contains(q(actionId))) {
      ids << q(actionId);
    }
    for (const auto& key : list) {
      bindings.append({.id = q(actionId), .combo = q(key), .approved = draft_.approved.contains(key)});
    }
  }
  auto conflicts = K::render(session_, bindings, source_, reserved_).conflicts;
  QVariantList rows;
  for (const auto& actionId : ids) {
    auto key = actionId.toStdString();
    QString name = title(actionId);
    QString line;
    QStringList issues;
    if (draft_.applications.contains(key)) {
      auto desktop = q(draft_.applications.at(key));
      name = appNames_.value(desktop, desktop);
      if (!scanning_ && !appNames_.contains(desktop)) {
        issues << tr("Application unavailable");
      }
    }
    if (draft_.commands.contains(key)) {
      name = q(draft_.names.at(key));
      line = quotedCommand(draft_.commands.at(key));
    }
    if (!K::available(session_, actionId)) {
      issues << tr("Unavailable in this session");
    }
    auto combos = keys(actionId);
    const bool unavailable = !issues.isEmpty();
    const bool conflicting = std::ranges::any_of(combos, [&](const auto& combo) { return conflicts.contains(combo); });
    for (const auto& combo : combos) {
      if (conflicts.contains(combo)) {
        issues << tr("%1 inactive (%2)").arg(combo, title(conflicts[combo]));
      }
    }
    rows.append(QVariantMap{
        {"action", actionId},
        {"name", name},
        {"category", category(actionId)},
        {"keys", combos},
        {"defaults", native_.keys(actionId)},
        {"unavailable", unavailable},
        {"conflicting", conflicting},
        {"line", line},
        {"issue", issues.join(" · ")},
        {"removable", draft_.commands.contains(key) || draft_.applications.contains(key)},
        {"overridden", draft_.bindings.contains(key)},
    });
  }
  return rows;
}
QVariantList ShortcutEditModel::fuzzySearch(QString query, const QVariantList& candidates) {
  QVector<HolonightSearch::Record> records;
  for (const auto& candidate : candidates) {
    const auto data = candidate.toMap();
    const auto row = data.value("row").toMap();
    const auto action = row.value("action").toString();
    const auto keys = row.value("keys").toStringList();
    const auto displayed = data.value("displayed").toStringList();
    const HolonightSearch::Record metadata{
        .id = action,
        .fields =
            {
                {.name = "name", .text = row.value("name").toString()},
                {.name = "category", .text = row.value("category").toString()},
                {.name = "id", .text = action},
            },
    };
    if (keys.isEmpty()) {
      records.append(metadata);
    }
    for (qsizetype i = 0; i < keys.size(); ++i) {
      auto binding = metadata;
      binding.fields.append({.name = "raw", .text = keys.at(i)});
      binding.fields.append({.name = "displayed", .text = displayed.value(i)});
      records.append(std::move(binding));
    }
  }

  HolonightSearch::Index index;
  index.replace("shortcuts", std::move(records));
  query.replace('+', ' ');
  QSet<QString> matched;
  for (const auto& result : index.search(
           query.toLower(),
           {.limit = static_cast<int>(index.size()), .order = HolonightSearch::Order::Input, .adjacentSwaps = true})) {
    matched.insert(result.id);
  }
  QVariantList rows;
  for (const auto& candidate : candidates) {
    const auto row = candidate.toMap().value("row").toMap();
    if (matched.remove(row.value("action").toString())) {
      rows.append(row);
    }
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
void ShortcutEditModel::reset(const QString& actionId) {
  if (actionId.isEmpty()) {
    draft_ = Profile{};
    draft_.enabled = true;
  } else {
    auto key = actionId.toStdString();
    draft_.bindings.erase(key);
    draft_.commands.erase(key);
    draft_.applications.erase(key);
    draft_.names.erase(key);
  }
  prune();
}
void ShortcutEditModel::remove(const QString& actionId, const QString& combo) {
  auto list = keys(actionId);
  auto& out = draft_.bindings[actionId.toStdString()];
  out.clear();
  if (!combo.isEmpty()) {
    for (const auto& item : list) {
      if (item != combo) {
        out.push_back(item.toStdString());
      }
    }
  }
  prune();
}
QString ShortcutEditModel::replacementPrompt(const QString& owner, const QString& native, bool recognized) const {
  auto conflict = owner.isEmpty() ? title(native) : title(owner);
  if (owner.isEmpty() && session_ == "hyprland" && !recognized && conflict == native) {
    conflict = tr("a personal Hyprland shortcut");
  }
  for (const auto& row : rows()) {
    if (row.toMap()["action"].toString() == owner) {
      conflict = row.toMap()["name"].toString();
    }
  }
  return "replace:" + conflict;
}
QString ShortcutEditModel::assign(const QString& actionId, const QString& previous, const QString& text, bool approve) {
  auto result = C::normalizeShortcut(text.trimmed().toStdString());
  if (!result) {
    return tr("Enter a single key with optional modifiers.");
  }
  auto combo = q(*result.value);
  if (combo == reserved_) {
    return tr("Reserved for keyboard layout switching.");
  }
  auto list = keys(actionId);
  if (list.contains(combo) && combo != previous) {
    return tr("Already assigned to this action.");
  }
  QString owner;
  for (const auto& [other, items] : draft_.bindings) {
    if (q(other) != actionId && std::ranges::find(items, *result.value) != items.end()) {
      owner = q(other);
    }
  }
  auto native = native_.value(combo);
  const bool recognized = session_ == "labwc" || session_ == "desktop" || source_ == ":bundled:" ||
                          (session_ == "hyprland" && combo == "Super+Return" && native == "app.terminal");
  if (!approve && (!owner.isEmpty() || (!native.isEmpty() && (!recognized || native != actionId)))) {
    return replacementPrompt(owner, native, recognized);
  }
  if (!owner.isEmpty()) {
    std::erase(draft_.bindings[owner.toStdString()], *result.value);
  }
  if (approve) {
    draft_.approved.insert(*result.value);
  }
  const auto index = list.indexOf(previous);
  if (index < 0) {
    list << combo;
  } else {
    list[index] = combo;
  }
  auto& out = draft_.bindings[actionId.toStdString()];
  out.clear();
  for (const auto& item : list) {
    out.push_back(item.toStdString());
  }
  prune();
  return {};
}
QString ShortcutEditModel::command(QString actionId, const QString& name, const QString& line) {
  auto parsed = C::parseShortcutCommand(line.toStdString());
  if (!parsed) {
    return q(parsed.diagnostics.front().message);
  }
  if (name.trimmed().isEmpty()) {
    return tr("Enter a command name.");
  }
  if (!actionId.isEmpty() && !draft_.commands.contains(actionId.toStdString())) {
    return tr("This command has been removed.");
  }
  if (actionId.isEmpty()) {
    actionId = "custom." + QUuid::createUuid().toString(QUuid::WithoutBraces);
  }
  auto key = actionId.toStdString();
  draft_.commands[key] = *parsed.value;
  draft_.names[key] = name.trimmed().toStdString();
  draft_.bindings.try_emplace(key);
  emit changed();
  emit actionReady(q(key));
  return {};
}
void ShortcutEditModel::addApplication(const QString& desktop) {
  if (!appNames_.contains(desktop)) {
    return;
  }
  for (const auto& [actionId, app] : draft_.applications) {
    if (q(app) == desktop) {
      emit actionReady(q(actionId));
      return;
    }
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
  auto finish = [this, staged, submitted = draft_](int code, const QString& diagnostic) {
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
    if (error != QProcess::FailedToStart) {
      return;
    }
    process->deleteLater();
    finish(1, process->errorString());
  });
  QTimer::singleShot(40000, process, &QProcess::kill);
  process->start(helper(), {"apply", session_});
}
