#include "FileTypesModel.h"

#include <QDir>
#include <QDomDocument>
#include <QMimeDatabase>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>
#include <QStandardPaths>
#include <QTemporaryDir>
#include <QXmlStreamWriter>

#include <algorithm>
#include <ranges>

#pragma push_macro("signals")
#undef signals
#include <gio/gio.h>
#pragma pop_macro("signals")

namespace {
using Definition = FileTypesModel::Definition;
using Associations = FileTypesModel::Associations;
constexpr auto defaults = "Default Applications";
constexpr auto added = "Added Associations";
constexpr auto removed = "Removed Associations";

// GIO returns null-terminated string arrays, including a null pointer for an absent list.
struct StringListEnd {
  friend bool operator==(const char* const* value, StringListEnd /*end*/) {
    return value == nullptr || *value == nullptr;
  }
};

auto strings(const char* const* values) { return std::ranges::subrange(values, StringListEnd{}); }

QStringList entries(GKeyFile* file, const char* group, const QString& name) {
  g_auto(GStrv) values = g_key_file_get_string_list(file, group, name.toUtf8().constData(), nullptr, nullptr);
  QStringList result;
  for (const auto* value : strings(values)) {
    result.append(QString::fromUtf8(value));
  }
  return result;
}

void writeEntries(GKeyFile* file, const char* group, const QString& name, const QStringList& values) {
  const auto key = name.toUtf8();
  if (values.isEmpty()) {
    g_key_file_remove_key(file, group, key.constData(), nullptr);
  } else {
    g_key_file_set_value(file, group, key.constData(), (values.join(';') + ';').toUtf8().constData());
  }
}

bool readKeyFile(GKeyFile* file, const QString& path) {
  return !QFile::exists(path) ||
         g_key_file_load_from_file(file, QFile::encodeName(path).constData(),
                                   static_cast<GKeyFileFlags>(G_KEY_FILE_KEEP_COMMENTS | G_KEY_FILE_KEEP_TRANSLATIONS),
                                   nullptr) != 0;
}

bool writeFile(const QString& path, const QByteArray& bytes) {
  QSaveFile file(path);
  return QDir().mkpath(QFileInfo(path).absolutePath()) && file.open(QIODevice::WriteOnly) &&
         file.write(bytes) == bytes.size() && file.commit();
}

QByteArray serialize(const QMap<QString, Definition>& definitions) {
  QByteArray bytes;
  QXmlStreamWriter xml(&bytes);
  xml.setAutoFormatting(true);
  xml.writeStartDocument();
  xml.writeStartElement("mime-info");
  xml.writeDefaultNamespace("http://www.freedesktop.org/standards/shared-mime-info");
  for (auto it = definitions.cbegin(); it != definitions.cend(); ++it) {
    xml.writeStartElement("mime-type");
    xml.writeAttribute("type", it.key());
    xml.writeTextElement("comment", it->description);
    if (!it->icon.isEmpty()) {
      xml.writeEmptyElement("icon");
      xml.writeAttribute("name", it->icon);
    }
    xml.writeEmptyElement("glob-deleteall");
    for (const auto& pattern : it->patterns) {
      xml.writeEmptyElement("glob");
      xml.writeAttribute("pattern", pattern);
    }
    xml.writeEndElement();
  }
  xml.writeEndElement();
  xml.writeEndDocument();
  return bytes;
}

bool matches(const QString& pattern, const QString& filename) {
  return QRegularExpression::fromWildcard(pattern, Qt::CaseInsensitive, QRegularExpression::NonPathWildcardConversion)
      .match(filename)
      .hasMatch();
}
}  // namespace

FileTypesModel::FileTypesModel(QObject* parent) : QObject(parent) {}

bool FileTypesModel::isDirty() const { return pending_ != saved_ || pending_apps_ != saved_apps_; }

void FileTypesModel::open() {
  if (types_.isEmpty()) {
    load();
  }
}

void FileTypesModel::load() {
  package_ =
      QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + "/mime/packages/holonight-settings.xml";
  associations_ = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation) + "/mimeapps.list";
  package_revision_ = readFileRevision(package_);
  associations_revision_ = readFileRevision(associations_);
  error_.clear();
  saved_.clear();
  saved_apps_.clear();
  inherited_.clear();
  magic_.clear();
  defaults_.clear();
  supported_.clear();
  app_names_.clear();
  app_icons_.clear();
  applications_.clear();

  loadDefinitions();
  loadInheritedRules();
  loadAssociations();
  loadApplications();
  refresh();
}

void FileTypesModel::loadDefinitions() {
  QFile package(package_);
  if (package.exists()) {
    QDomDocument xml;
    if (!package.open(QIODevice::ReadOnly) || !xml.setContent(&package) ||
        xml.documentElement().tagName() != "mime-info") {
      error_ = tr("Unable to read the user MIME package.");
    }
    for (auto type = xml.documentElement().firstChildElement("mime-type"); !type.isNull();
         type = type.nextSiblingElement("mime-type")) {
      Definition definition;
      definition.description = type.firstChildElement("comment").text();
      definition.icon = type.firstChildElement("icon").attribute("name");
      for (auto glob = type.firstChildElement("glob"); !glob.isNull(); glob = glob.nextSiblingElement("glob")) {
        definition.patterns << glob.attribute("pattern");
      }
      saved_[type.attribute("type")] = definition;
    }
  }
  pending_ = saved_;
  for (const auto& type : QMimeDatabase().allMimeTypes()) {
    inherited_[type.name()] = {.description = type.comment(), .icon = type.iconName(), .patterns = type.globPatterns()};
  }
}

void FileTypesModel::loadInheritedRules() {
  // The generated per-type XML omits magic rules and includes our overrides.
  // Read the source packages to recover the rules that remain after a reset.
  for (const auto& name : saved_.keys()) {
    inherited_.remove(name);
  }
  auto directories = QStandardPaths::standardLocations(QStandardPaths::GenericDataLocation);
  std::ranges::reverse(directories);
  for (const auto& directory : directories) {
    const QDir packages(directory + "/mime/packages");
    for (const auto& path : packages.entryList({"*.xml"}, QDir::Files)) {
      QFile source(packages.filePath(path));
      QDomDocument xml;
      if (source.fileName() == package_ || !source.open(QIODevice::ReadOnly) || !xml.setContent(&source)) {
        continue;
      }
      readPackageRules(xml);
    }
  }
}

void FileTypesModel::readPackageRules(const QDomDocument& xml) {
  for (auto type = xml.documentElement().firstChildElement("mime-type"); !type.isNull();
       type = type.nextSiblingElement("mime-type")) {
    const auto name = type.attribute("type");
    if (!type.firstChildElement("magic-deleteall").isNull()) {
      magic_.remove(name);
    }
    for (auto rule = type.firstChildElement("magic"); !rule.isNull(); rule = rule.nextSiblingElement("magic")) {
      QString text;
      QTextStream stream(&text);
      rule.save(stream, 2);
      magic_[name] << text.trimmed();
    }
    if (!saved_.contains(name)) {
      continue;
    }
    auto& definition = inherited_[name];
    const auto comment = type.firstChildElement("comment");
    if (!comment.isNull()) {
      definition.description = comment.text();
    }
    const auto icon = type.firstChildElement("icon");
    if (!icon.isNull()) {
      definition.icon = icon.attribute("name");
    }
    if (!type.firstChildElement("glob-deleteall").isNull()) {
      definition.patterns.clear();
    }
    for (auto glob = type.firstChildElement("glob"); !glob.isNull(); glob = glob.nextSiblingElement("glob")) {
      definition.patterns << glob.attribute("pattern");
    }
  }
}

void FileTypesModel::loadAssociations() {
  g_autoptr(GKeyFile) file = g_key_file_new();
  if (!readKeyFile(file, associations_)) {
    error_ = tr("Unable to read mimeapps.list.");
  }
  for (const auto* group : {defaults, added, removed}) {
    g_auto(GStrv) keys = g_key_file_get_keys(file, group, nullptr, nullptr);
    for (const auto* key : strings(keys)) {
      const auto name = QString::fromUtf8(key);
      saved_apps_[name] = {
          .defaults = entries(file, defaults, name),
          .added = entries(file, added, name),
          .removed = entries(file, removed, name),
      };
    }
  }
  pending_apps_ = saved_apps_;
}

void FileTypesModel::loadApplications() {
  GList* apps = g_app_info_get_all();
  for (auto* node = apps; node != nullptr; node = node->next) {
    auto* app = G_APP_INFO(node->data);
    const auto appId = QString::fromUtf8(g_app_info_get_id(app));
    if (appId.isEmpty()) {
      continue;
    }
    app_names_[appId] = QString::fromUtf8(g_app_info_get_display_name(app));
    auto* icon = g_app_info_get_icon(app);
    if (G_IS_THEMED_ICON(icon)) {
      app_icons_[appId] = QString::fromUtf8(*g_themed_icon_get_names(G_THEMED_ICON(icon)));
    }
    const auto* supported = g_app_info_get_supported_types(app);
    for (const auto* type : strings(supported)) {
      supported_[QString::fromUtf8(type)] << appId;
    }
    if (g_app_info_should_show(app) != 0) {
      applications_.append(QVariantMap{{"id", appId}, {"name", app_names_[appId]}, {"icon", app_icons_.value(appId)}});
    }
  }
  g_list_free_full(apps, g_object_unref);
  std::ranges::sort(applications_, [](const QVariant& left, const QVariant& right) {
    return left.toMap().value("name").toString().localeAwareCompare(right.toMap().value("name").toString()) < 0;
  });
  for (const auto& name : inherited_.keys() + saved_.keys()) {
    g_autoptr(GAppInfo) app = g_app_info_get_default_for_type(name.toUtf8().constData(), FALSE);
    if (app != nullptr) {
      defaults_[name] = QString::fromUtf8(g_app_info_get_id(app));
    }
  }
}

QString FileTypesModel::defaultApp(const QString& name) const {
  const auto choices = pending_apps_.value(name);
  const auto appId = choices.defaults.value(0);
  if (!appId.isEmpty() && (choices != saved_apps_.value(name) || !defaults_.contains(name))) {
    return app_names_.value(appId, tr("%1 (unavailable)").arg(appId));
  }
  if (choices != saved_apps_.value(name) &&
      (saved_apps_.value(name).defaults != choices.defaults || choices.removed.contains(defaults_.value(name)))) {
    return tr("System default after saving");
  }
  return app_names_.value(defaults_.value(name),
                          appId.isEmpty() ? tr("No default app") : tr("%1 (unavailable)").arg(appId));
}

void FileTypesModel::refresh() {
  types_.clear();
  auto definitions = inherited_;
  definitions.insert(pending_);
  for (auto it = definitions.cbegin(); it != definitions.cend(); ++it) {
    const auto& name = it.key();
    const auto app = defaultApp(name);
    const auto patterns = it->patterns.join(" ");
    const auto choices = pending_apps_.value(name);
    const auto default_id = choices == saved_apps_.value(name) ? defaults_.value(name) : choices.defaults.value(0);
    const bool custom =
        pending_.contains(name) || pending_apps_.contains(name) || saved_.contains(name) || saved_apps_.contains(name);
    types_.append(QVariantMap{
        {"name", name},
        {"description", it->description},
        {"patterns", patterns},
        {"icon", it->icon},
        {"app", app},
        {"appIcon", app_icons_.value(default_id)},
        {"custom", custom},
    });
  }
  Q_EMIT changed();
}

QVariantMap FileTypesModel::details(const QString& name) const {
  const auto definition = pending_.value(name, inherited_.value(name));
  const auto choices = pending_apps_.value(name);
  auto ids = choices.added + supported_.value(name) + choices.defaults;
  const auto current = choices != saved_apps_.value(name) ? choices.defaults.value(0) : defaults_.value(name);
  if (!current.isEmpty()) {
    ids.prepend(current);
  }
  ids.removeDuplicates();
  QVariantList apps;
  for (const auto& appId : ids) {
    if (!choices.removed.contains(appId)) {
      auto label = app_names_.value(appId, tr("%1 (unavailable)").arg(appId));
      if (std::ranges::count_if(ids, [&](const QString& other) { return app_names_.value(other) == label; }) > 1) {
        label += " (" + appId + ")";
      }
      apps.append(QVariantMap{
          {"id", appId},
          {"available", app_names_.contains(appId)},
          {"icon", app_icons_.value(appId)},
          {"name", label},
      });
    }
  }
  QStringList conflicts;
  for (const auto& row : types_) {
    const auto other = row.toMap();
    if (other.value("name").toString() == name) {
      continue;
    }
    for (const auto& pattern : definition.patterns) {
      const auto others = other.value("patterns").toString().split(' ', Qt::SkipEmptyParts);
      if (std::ranges::any_of(others, [&pattern](const QString& candidate) {
            return candidate.compare(pattern, Qt::CaseInsensitive) == 0 ||
                   (pattern.startsWith("*.") && matches(candidate, "file" + pattern.mid(1))) ||
                   (candidate.startsWith("*.") && matches(pattern, "file" + candidate.mid(1)));
          })) {
        conflicts << other.value("name").toString();
        break;
      }
    }
  }
  return {
      {"description", definition.description},
      {"icon", definition.icon},
      {"patterns", definition.patterns.join(" ")},
      {"magic", magic_.value(name).join("\n")},
      {"custom", pending_.contains(name)},
      {"apps", apps},
      {"appOverride", pending_apps_.contains(name)},
      {"app", defaultApp(name)},
      {"defaultId", current},
      {"conflicts", conflicts.join(", ")},
  };
}

QString FileTypesModel::edit(const QString& name, const QString& description, const QString& icon,
                             const QString& patterns, bool creating) {
  static const QRegularExpression mime("^[a-z0-9][a-z0-9!#$&^_.+-]*/[a-z0-9][a-z0-9!#$&^_.+-]*$");
  if (!mime.match(name).hasMatch() || (creating && (inherited_.contains(name) || pending_.contains(name)))) {
    return tr("Enter a unique MIME name such as application/x-example.");
  }
  if (description.trimmed().isEmpty() || icon.contains('/') || patterns.contains('/')) {
    return tr("Enter a description and use icon names and filename patterns without paths.");
  }
  auto globs = patterns.split(QRegularExpression("\\s+"), Qt::SkipEmptyParts);
  globs.removeDuplicates();
  for (const auto& glob : globs) {
    if (glob == "*" || !QRegularExpression::fromWildcard(glob).isValid()) {
      return tr("Invalid filename pattern %1").arg(glob);
    }
  }
  if (creating && globs.isEmpty()) {
    return tr("Enter a filename pattern such as *.example.");
  }
  const Definition definition{.description = description.trimmed(), .icon = icon.trimmed(), .patterns = globs};
  if (!pending_.contains(name) && definition == inherited_.value(name)) {
    return {};
  }
  pending_[name] = definition;
  refresh();
  return {};
}

void FileTypesModel::resetType(const QString& name) {
  pending_.remove(name);
  refresh();
}

void FileTypesModel::resetApps(const QString& name) {
  pending_apps_.remove(name);
  refresh();
}

void FileTypesModel::associate(const QString& name, const QString& appId, bool enabled) {
  if (appId.isEmpty() || !appId.endsWith(".desktop") || appId.contains(';')) {
    return;
  }
  auto& choices = pending_apps_[name];
  choices.added.removeAll(appId);
  choices.removed.removeAll(appId);
  if (enabled) {
    choices.added.prepend(appId);
  } else {
    choices.defaults.removeAll(appId);
    choices.removed.prepend(appId);
  }
  refresh();
}

void FileTypesModel::setDefault(const QString& name, const QString& appId) {
  if (!app_names_.contains(appId)) {
    return;
  }
  auto& choices = pending_apps_[name];
  choices.defaults.removeAll(appId);
  choices.defaults.prepend(appId);
  associate(name, appId, true);
}

QString FileTypesModel::preparePreview(const QString& folder) const {
  const QDir packages(QFileInfo(package_).absolutePath());
  const auto target = folder + "/packages/";
  if (!QDir().mkpath(target)) {
    return tr("Unable to prepare a preview.");
  }
  for (const auto& path : packages.entryList({"*.xml"}, QDir::Files)) {
    if (packages.filePath(path) != package_ && !QFile::copy(packages.filePath(path), target + path)) {
      return tr("Unable to copy a MIME package for preview.");
    }
  }
  if (!writeFile(target + QFileInfo(package_).fileName(), serialize(pending_))) {
    return tr("Unable to prepare a preview.");
  }
  QProcess rebuild;
  rebuild.start("update-mime-database", {folder});
  if (!rebuild.waitForFinished(5000) || rebuild.exitStatus() != QProcess::NormalExit || rebuild.exitCode() != 0) {
    return tr("Unable to build the preview database.");
  }
  return {};
}

QString FileTypesModel::preview(const QUrl& path) const {
  const QFileInfo file(path.toLocalFile());
  if (!file.isFile() || !file.isReadable()) {
    return tr("Choose a readable file.");
  }
  // Use the desktop matcher, including glob weights, aliases and magic rules.
  // A private database lets us test edits without publishing them.
  QTemporaryDir temporary;
  QProcess probe;
  if (pending_ != saved_) {
    if (!temporary.isValid()) {
      return tr("Unable to prepare a preview.");
    }
    const auto folder = temporary.filePath("mime");
    const auto failure = preparePreview(folder);
    if (!failure.isEmpty()) {
      return failure;
    }
    auto environment = QProcessEnvironment::systemEnvironment();
    environment.insert("XDG_DATA_HOME", temporary.path());
    probe.setProcessEnvironment(environment);
  }
  probe.start("gio", {"info", "-a", "standard::content-type", file.absoluteFilePath()});
  if (!probe.waitForFinished(5000) || probe.exitStatus() != QProcess::NormalExit || probe.exitCode() != 0) {
    return tr("Unable to detect the file type.");
  }
  const auto output = QString::fromUtf8(probe.readAllStandardOutput());
  const auto name = output.section("standard::content-type: ", 1).section('\n', 0, 0).trimmed();
  if (name.isEmpty()) {
    return tr("Unable to detect the file type.");
  }
  const auto definition = pending_.value(name, inherited_.value(name));
  QString rule;
  for (const auto& pattern : definition.patterns) {
    if (pattern.size() > rule.size() && matches(pattern, file.fileName())) {
      rule = pattern;
    }
  }
  if (rule.isEmpty()) {
    rule = tr("File content");
  }
  return tr("%1 · %2 · %3").arg(name, rule, defaultApp(name));
}

QString FileTypesModel::saveDefinitions() {
  if (readFileRevision(package_) != package_revision_) {
    return tr("The MIME package changed on disk. Discard Changes to reload.");
  }
  QFile original(package_);
  if (package_revision_.exists && !original.open(QIODevice::ReadOnly)) {
    return tr("Unable to read the original MIME package.");
  }
  const auto previous = original.readAll();
  original.close();
  if (!writeFile(package_, serialize(pending_))) {
    return tr("Unable to write the MIME package.");
  }
  const auto written = readFileRevision(package_);
  const auto folder = QDir::cleanPath(QFileInfo(package_).dir().absoluteFilePath(".."));
  QProcess rebuild;
  rebuild.start("update-mime-database", {folder});
  if (!rebuild.waitForFinished(15000) || rebuild.exitStatus() != QProcess::NormalExit || rebuild.exitCode() != 0) {
    if (rebuild.state() != QProcess::NotRunning) {
      rebuild.kill();
      rebuild.waitForFinished();
    }
    const auto reason = QString::fromLocal8Bit(rebuild.readAllStandardError()).trimmed();
    if (readFileRevision(package_) != written ||
        !(package_revision_.exists ? writeFile(package_, previous) : QFile::remove(package_))) {
      return tr("MIME rebuild failed and the original package could not be restored.");
    }
    if (rebuild.error() != QProcess::FailedToStart) {
      QProcess recovery;
      recovery.start("update-mime-database", {folder});
      if (!recovery.waitForFinished(15000) || recovery.exitStatus() != QProcess::NormalExit ||
          recovery.exitCode() != 0) {
        return tr("The original package was restored, but the MIME database could not be rebuilt.");
      }
    }
    return tr("MIME rebuild failed. %1").arg(reason.isEmpty() ? rebuild.errorString() : reason);
  }
  saved_ = pending_;
  package_revision_ = written;
  return {};
}

QString FileTypesModel::saveApps() {
  if (readFileRevision(associations_) != associations_revision_) {
    return tr("mimeapps.list changed on disk. Discard Changes to reload.");
  }
  g_autoptr(GKeyFile) file = g_key_file_new();
  if (!readKeyFile(file, associations_)) {
    return tr("Unable to read mimeapps.list.");
  }
  auto names = saved_apps_.keys() + pending_apps_.keys();
  names.removeDuplicates();
  for (const auto& name : names) {
    const auto choices = pending_apps_.value(name);
    if (choices == saved_apps_.value(name)) {
      continue;
    }
    writeEntries(file, defaults, name, choices.defaults);
    writeEntries(file, added, name, choices.added);
    writeEntries(file, removed, name, choices.removed);
  }
  gsize size = 0;
  g_autofree char* data = g_key_file_to_data(file, &size, nullptr);
  if (!writeFile(associations_, QByteArray(data, static_cast<qsizetype>(size)))) {
    return tr("Unable to write mimeapps.list.");
  }
  saved_apps_ = pending_apps_;
  associations_revision_ = readFileRevision(associations_);
  return {};
}

QString FileTypesModel::save() {
  if (!error_.isEmpty()) {
    return error_;
  }
  QStringList results;
  if (pending_ != saved_) {
    const auto failure = saveDefinitions();
    results << (failure.isEmpty() ? tr("File types saved") : failure);
  }
  if (pending_apps_ != saved_apps_) {
    const auto failure = saveApps();
    results << (failure.isEmpty() ? tr("App choices saved") : failure);
  }
  if (!isDirty()) {
    load();
  } else {
    refresh();
  }
  return results.join("; ");
}
