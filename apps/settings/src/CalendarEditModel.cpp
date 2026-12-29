// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
#include "CalendarEditModel.h"

#include <QDBusConnection>
#include <QDBusPendingCallWatcher>
#include <QDBusPendingReply>
#include <QDBusServiceWatcher>
#include <QFutureWatcher>
#include <QJsonDocument>
#include <QRegularExpression>
#include <QUrl>
#include <QUuid>
#include <QtConcurrent/QtConcurrentRun>

#include <CalDavProvider.h>
#include <IcsProvider.h>
#include <holonight_shell_config/config_schema.h>
#include <sstream>

namespace C = HoloNight::Config;
namespace {
constexpr auto service = "org.holonight.Shell";
constexpr auto pathName = "/org/holonight/Shell/Calendar1";
constexpr auto interfaceName = "org.holonight.Shell.Calendar1";

QString uuid() { return QUuid::createUuid().toString(QUuid::WithoutBraces); }
C::KeyPath pathFor(const QString& key) {
  return {"calendar", key.section(':', 0, 0).toStdString(), key.section(':', 1).toStdString()};
}
bool sameOrigin(const QUrl& first, const QUrl& second) {
  return first.scheme() == second.scheme() && first.host() == second.host() && first.port(443) == second.port(443);
}
QString label(const QString& key, const QVariantMap& row) {
  const auto text = row.value("label").toString();
  return text.isEmpty() ? key.section(':', 1) : text;
}
QDBusMessage request(const QString& method) {
  auto call = QDBusMessage::createMethodCall(service, pathName, interfaceName, method);
  call.setAutoStartService(false);
  return call;
}
C::Value encode(const QVariant& field) {
  if (field.metaType().id() != QMetaType::QStringList) {
    return field.toString().toStdString();
  }
  toml::array array;
  for (const auto& name : field.toStringList()) {
    array.push_back(name.toStdString());
  }
  std::ostringstream out;
  out << toml::toml_formatter{array};
  return C::AggregateValue{out.str()};
}
}  // namespace
CalendarEditModel::CalendarEditModel()
    : CalendarEditModel(
          {.store = LibsecretCredentialStorage::storePassword, .clear = LibsecretCredentialStorage::removePassword}) {}
CalendarEditModel::CalendarEditModel(Keyring keyring) : keyring_(std::move(keyring)) {
  auto bus = QDBusConnection::sessionBus();
  auto* watcher = new QDBusServiceWatcher(service, bus, QDBusServiceWatcher::WatchForOwnerChange, this);
  connect(watcher, &QDBusServiceWatcher::serviceOwnerChanged, this, &CalendarEditModel::refresh);
  bus.connect(service, pathName, interfaceName, "SourcesChanged", this, SLOT(refresh()));
  refresh();
}
void CalendarEditModel::refresh() {
  auto* watcher = new QDBusPendingCallWatcher(QDBusConnection::sessionBus().asyncCall(request("Sources")), this);
  connect(watcher, &QDBusPendingCallWatcher::finished, this, [this, watcher, requestId = ++refresh_id_] {
    watcher->deleteLater();
    if (requestId != refresh_id_) {
      return;
    }
    QDBusPendingReply<QString> reply = *watcher;
    auto previous = statuses_;
    statuses_ = reply.isError() ? QVariantMap{} : QJsonDocument::fromJson(reply.value().toUtf8()).toVariant().toMap();
    emit statusChanged();
    bool metadataChanged = false;
    for (const auto& key : draft_.keys()) {
      auto items = statuses_.value(key).toMap().value("collections");
      if (items != previous.value(key).toMap().value("collections")) {
        if (!items.toList().isEmpty() && draft_.value(key) == original_.value(key)) {
          discovered_.remove(key);
        }
        metadataChanged = true;
      }
    }
    if (metadataChanged) {
      emit changed();
    }
  });
}
void CalendarEditModel::sync(const QString& key) {
  if (!statuses_.contains(key) || draft_.value(key) != original_.value(key)) {
    return;
  }
  auto call = request("SyncNow");
  call << key.section(':', 0, 0) << key.section(':', 1);
  QDBusConnection::sessionBus().asyncCall(call);
}
void CalendarEditModel::read(const C::DocumentSnapshot& snapshot, bool discard) {
  const auto parsed = HoloNight::ShellConfig::decodeDocument(snapshot);
  if (!parsed) {
    return;
  }
  disk_.clear();
  latest_.clear();
  for (const auto& acct : parsed.value->calendar.ics_accounts) {
    auto& row = disk_["ics:" + acct.account_name];
    row = {{"label", acct.label}, {"colors", acct.colors}};
    if (acct.url_keyring_key.isEmpty()) {
      row["url"] = acct.url;
    } else {
      row["hostname"] = acct.hostname;
      row["url_keyring_key"] = acct.url_keyring_key;
    }
  }
  for (const auto& acct : parsed.value->calendar.caldav_accounts) {
    const auto key = "caldav:" + acct.account_name;
    const auto value = snapshot.value({"calendar", "caldav", acct.account_name.toStdString(), "label"});
    disk_[key] = {
        {"label", value ? QString::fromStdString(std::get<std::string>(*value)) : QString{}},
        {"url", acct.url},
        {"username", acct.username},
        {"password_keyring_key", acct.password_keyring_key},
        {"colors", acct.colors},
        {"include", acct.include},
        {"exclude", acct.exclude},
    };
  }
  for (const auto& key : disk_.keys()) {
    latest_[key] = C::namedFields(snapshot, pathFor(key));
  }
  // Discovery results belong to one endpoint and user. Never carry them across external edits or discard.
  for (const auto& key : discovered_.keys()) {
    if (draft_.value(key) != disk_.value(key) && (discard || draft_.value(key) == original_.value(key))) {
      discovered_.remove(key);
    }
  }
  if (discard) {
    cancelProbe();
    original_ = draft_ = disk_;
    baseline_ = latest_;
  } else {
    auto keys = original_.keys() + disk_.keys();
    keys.removeDuplicates();
    for (const auto& key : keys) {
      if (original_.value(key) != draft_.value(key)) {
        continue;
      }
      if (disk_.contains(key)) {
        original_[key] = draft_[key] = disk_.value(key);
      } else {
        original_.remove(key);
        draft_.remove(key);
      }
      baseline_[key] = latest_.value(key);
    }
  }
  emit changed();
}
void CalendarEditModel::resolve(const QString& key, bool keep) {
  if (disk_.contains(key)) {
    original_[key] = disk_.value(key);
  } else {
    original_.remove(key);
  }
  baseline_[key] = latest_.value(key);
  if (!keep) {
    discovered_.remove(key);
    if (original_.contains(key)) {
      draft_[key] = original_.value(key);
    } else {
      draft_.remove(key);
    }
  }
  emit changed();
}
QVariantList CalendarEditModel::conflicts() const {
  QVariantList rows;
  for (const auto& key : baseline_.keys()) {
    if (original_.value(key) == draft_.value(key) || baseline_.value(key) == latest_.value(key)) {
      continue;
    }
    rows.append(QVariantMap{
        {"domain", "Calendar"},
        {"property", key},
        {"label", label(key, original_.value(key))},
        {"baseline", tr("Saved account")},
        {"disk", disk_.contains(key) ? tr("Modified externally") : tr("Removed")},
        {"pending", draft_.contains(key) ? tr("Edited account") : tr("Remove account")},
    });
  }
  return rows;
}
QString CalendarEditModel::indicatorColor(const QString& value, const QString& background) {
  return CalendarColors::contrast(value, background);
}

void CalendarEditModel::setColor(const QString& key, const QString& collectionId, const QString& color) {
  static const QRegularExpression hex("^#[0-9a-fA-F]{6}$");
  if (!draft_.contains(key) || (!color.isEmpty() && !hex.match(color).hasMatch())) {
    return;
  }
  if (!std::ranges::any_of(collections(key), [&](const QVariant& collection) {
        return collection.toMap().value("id") == collectionId;
      })) {
    return;
  }
  auto& row = draft_[key];
  auto colors = row.value("colors").toStringList();
  colors.removeIf([&](const QString& value) { return value.startsWith(collectionId + "="); });
  if (!color.isEmpty()) {
    colors.append(collectionId + "=" + color.toLower());
  }
  row["colors"] = colors;
  emit changed();
}

QVariantList CalendarEditModel::collections(const QString& key) const {
  const auto row = draft_.value(key);
  auto items = discovered_.value(key);
  if (items.isEmpty() && row.value("url") == original_.value(key).value("url") &&
      row.value("username") == original_.value(key).value("username") && !row.contains("replacement")) {
    items = statuses_.value(key).toMap().value("collections").toList();
  }
  if (key.startsWith("ics:") && items.isEmpty()) {
    items.append(QVariantMap{{"id", "default"}});
  }
  QVariantList result;
  for (const auto& item : items) {
    auto data = item.toMap();
    const auto collectionId = data.value("id").toString();
    const auto remote = data.value("remote").toString();
    const auto colors = row.value("colors").toStringList();
    data["automatic"] = CalendarColors::resolve(key, collectionId, remote, {});
    data["color"] = CalendarColors::resolve(key, collectionId, remote, colors);
    data["custom"] =
        std::ranges::any_of(colors, [&](const auto& value) { return value.startsWith(collectionId + "="); });
    result.append(data);
  }
  return result;
}

QVariantList CalendarEditModel::accounts() const {
  QVariantList list;
  for (auto it = draft_.cbegin(); it != draft_.cend(); ++it) {
    const auto& row = it.value();
    list.append(QVariantMap{
        {"key", it.key()},
        {"label", label(it.key(), row)},
        {"dav", it.key().startsWith("caldav:")},
        {"host", row.value("hostname", row.value("url").toUrl().host())},
        {"saved", row == original_.value(it.key())},
        {"collections", collections(it.key())},
        {"include", row.value("include")},
        {"exclude", row.value("exclude")},
    });
  }
  return list;
}
QVariantMap CalendarEditModel::editor(const QString& key) const {
  auto row = draft_.value(key);
  row.remove("password_keyring_key");
  row.remove("password");
  row.remove("replacement");
  row.remove("url_keyring_key");
  if (key.startsWith("ics:")) {
    row.remove("url");
  }
  row["label"] = label(key, row);
  row["dav"] = key.startsWith("caldav:");
  QStringList names;
  if (key.startsWith("caldav:")) {
    for (const auto& item : collections(key)) {
      names << item.toMap().value("name").toString();
    }
  }
  names.removeDuplicates();
  row["names"] = names;
  return row;
}
QString CalendarEditModel::normalizeUrl(const QString& url, bool dav) {
  QUrl target(url.trimmed(), QUrl::StrictMode);
  if (!dav && target.scheme() == "webcal") {
    target.setScheme("https");
  }
  if (!target.isValid() || target.host().isEmpty() || !target.userInfo().isEmpty() || target.scheme() != "https") {
    return {};
  }
  return target.toString(QUrl::FullyEncoded);
}
QString CalendarEditModel::updateDavFields(QVariantMap& row, const QVariantMap& old, const QVariantMap& fields,
                                           const QString& url, bool isNew) {
  const auto username = fields.value("username").toString().trimmed();
  if (username.isEmpty()) {
    return tr("Enter a username.");
  }
  const auto password = fields.value("password").toString();
  if (password.isEmpty() && !sameOrigin(old.value("url").toUrl(), url)) {
    return tr("Enter a password for this server.");
  }
  row["username"] = username;
  row["password_keyring_key"] = old.value("password_keyring_key");
  if (!password.isEmpty() && QUrl(url).scheme() != "https") {
    return tr("Use HTTPS to change a password.");
  }
  if (!password.isEmpty()) {
    row["password"] = password;
  } else if (old.contains("password")) {
    row["password"] = old.value("password");
  }
  const auto names = fields.value("names").toStringList();
  const auto include = fields.value("include").toStringList();
  const auto exclude = fields.value("exclude").toStringList();
  if (!names.isEmpty() && ((isNew && include.isEmpty()) || !std::ranges::any_of(names, [&](const auto& n) {
                             return (include.isEmpty() || include.contains(n)) && !exclude.contains(n);
                           }))) {
    return tr("Select at least one calendar.");
  }
  row["include"] = include;
  row["exclude"] = exclude;
  return {};
}
QString CalendarEditModel::apply(const QString& existing, const QVariantMap& fields) {
  const bool dav = fields.value("dav").toBool();
  const QString type = dav ? "caldav:" : "ics:";
  const auto key = existing.isEmpty() ? type + uuid() : existing;
  if (!existing.isEmpty() && (!key.startsWith(type) || !draft_.contains(key))) {
    return tr("Reopen the account.");
  }
  const auto old = draft_.value(key);
  const auto name = fields.value("label").toString().trimmed();
  auto url = normalizeUrl(fields.value("url").toString(), dav);
  const bool keep = !dav && !existing.isEmpty() && fields.value("url").toString().trimmed().isEmpty();
  if (dav && !existing.isEmpty() && fields.value("url") == old.value("url")) {
    url = old.value("url").toString();
  }
  if (name.isEmpty() || (!keep && url.isEmpty())) {
    return tr("Enter a name and a valid HTTPS address.");
  }
  QVariantMap row = old;
  row["label"] = name == label(key, old) ? old.value("label").toString() : name;
  if (dav) {
    row["url"] = url;
  } else if (!keep) {
    row.remove("url");
    row["replacement"] = url;
    row["hostname"] = QUrl(url).host();
  }
  if (dav) {
    const auto error = updateDavFields(row, old, fields, url, existing.isEmpty());
    if (!error.isEmpty()) {
      return error;
    }
    if (!probe_collections_.isEmpty()) {
      discovered_[key] = probe_collections_;
    } else if (fields.value("names").toStringList().isEmpty()) {
      discovered_.remove(key);
    }
  }
  draft_[key] = std::move(row);
  emit changed();
  return {};
}
void CalendarEditModel::remove(const QString& key) {
  draft_.remove(key);
  emit changed();
}
void CalendarEditModel::cancelProbe() {
  probe_collections_.clear();
  ++probe_id_;
  testing_ = false;
  emit testingChanged();
}
namespace {
std::expected<QVariantList, SyncError> probeCalendar(bool dav, const QString& url, const QString& user,
                                                     QString password, const QString& urlKey, const QString& host,
                                                     const QString& passwordKey) {
  if (!dav) {
    IcsProvider provider(
        {.account_name = "test", .url = url, .label = {}, .hostname = host, .url_keyring_key = urlKey});
    auto result = provider.testConnection();
    if (!result) {
      return std::unexpected(result.error());
    }
    return QVariantList{};
  }
  if (password.isEmpty()) {
    LibsecretCredentialStorage storage;
    password = storage.lookupPassword(passwordKey).value_or(QString{});
    if (password.isEmpty()) {
      return std::unexpected(SyncError{.kind = SyncError::Kind::CredentialError, .message = {}});
    }
  }
  CalDavProvider provider(
      {
          .account_name = "test",
          .url = url,
          .username = user,
          .password_keyring_key = {},
          .include = {},
          .exclude = {},
      },
      nullptr);
  auto result = provider.discover(password);
  if (!result) {
    return std::unexpected(result.error());
  }
  QVariantList items;
  for (const auto& item : *result) {
    items.append(QVariantMap{{"name", item.name}, {"id", item.id}, {"remote", item.remote_color}});
  }
  return items;
}
}  // namespace
void CalendarEditModel::probe(const QString& key, const QVariantMap& fields) {
  cancelProbe();
  const bool dav = fields.value("dav").toBool();
  auto url = normalizeUrl(fields.value("url").toString(), dav);
  const auto user = fields.value("username").toString().trimmed();
  const auto old = draft_.value(key);
  auto password = fields.value("password").toString();
  const bool saved = !dav && key.startsWith("ics:") && fields.value("url").toString().trimmed().isEmpty();
  if (saved) {
    url = normalizeUrl(old.value("replacement", old.value("url")).toString(), false);
  }
  const auto urlKey = saved && url.isEmpty() ? old.value("url_keyring_key").toString() : QString{};
  if ((url.isEmpty() && urlKey.isEmpty()) || (dav && user.isEmpty())) {
    emit tested(tr("Check the HTTPS address and username."), {});
    return;
  }
  if (dav && password.isEmpty()) {
    if (!sameOrigin(old.value("url").toUrl(), url)) {
      emit tested(tr("Enter a password for this server."), {});
      return;
    }
    password = old.value("password").toString();
  }
  using Result = std::expected<QVariantList, SyncError>;
  auto* watcher = new QFutureWatcher<Result>(this);
  connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, requestId = probe_id_] {
    watcher->deleteLater();
    if (requestId != probe_id_) {
      return;
    }
    testing_ = false;
    emit testingChanged();
    const auto result = watcher->result();
    if (result) {
      probe_collections_ = *result;
      QStringList names;
      for (const auto& item : *result) {
        names << item.toMap().value("name").toString();
      }
      names.removeDuplicates();
      emit tested({}, names);
    } else if (result.error().kind == SyncError::Kind::AuthenticationError) {
      emit tested(tr("Authentication failed."), {});
    } else if (result.error().kind == SyncError::Kind::CredentialError) {
      emit tested(tr("Unlock the keyring or enter new credentials."), {});
    } else {
      emit tested(tr("Could not read calendar data. Check the address and connection."), {});
    }
  });
  testing_ = true;
  emit testingChanged();
  watcher->setFuture(QtConcurrent::run([dav, url, user, password, urlKey, host = old.value("hostname").toString(),
                                        passwordKey = old.value("password_keyring_key").toString()] mutable -> Result {
    return probeCalendar(dav, url, user, std::move(password), urlKey, host, passwordKey);
  }));
}

void CalendarEditModel::clearReferences(const QStringList& refs) const {
  for (const auto& ref : refs) {
    if (!keyring_.clear(ref)) {
      qWarning("Unable to remove an unused calendar password");
    }
  }
}
bool CalendarEditModel::stageAccount(const QString& key, QVariantMap& row, C::NamedTableEdits& tables,
                                     C::EditBatch& batch, QStringList& staged, QStringList& obsolete) {
  const auto before = original_.value(key);
  const auto table = pathFor(key);
  tables.push_back({.key = table, .baseline = baseline_.value(key), .remove = row.isEmpty()});
  const bool dav = key.startsWith("caldav:");
  const QString fieldName = dav ? "password_keyring_key" : "url_keyring_key";
  const QString secret = dav ? "password" : "replacement";
  const QString prefix = dav ? "holonight-settings/caldav/" : "holonight-settings/ics/";
  const auto previous = before.value(fieldName).toString();
  if (row.contains(secret)) {
    auto ref = prefix + uuid();
    if (!keyring_.store(ref, row.take(secret).toString())) {
      return false;
    }
    staged << ref;
    row[fieldName] = ref;
    if (!dav && before.contains("url")) {
      auto legacy = table;
      legacy.emplace_back("url");
      batch.push_back({.key = legacy, .baseline = baseline_[key].at(legacy), .pending = std::nullopt});
    }
  }
  if (previous.startsWith(prefix) && !QUuid(previous.mid(prefix.size())).isNull() &&
      previous != row.value(fieldName).toString()) {
    obsolete << previous;
  }
  for (auto field = row.cbegin(); field != row.cend(); ++field) {
    if (before.value(field.key()) == field.value()) {
      continue;
    }
    auto pathKey = table;
    pathKey.push_back(field.key().toStdString());
    const auto& base = baseline_[key];
    batch.push_back({
        .key = pathKey,
        .baseline = base.contains(pathKey) ? std::optional<C::Value>(base.at(pathKey)) : std::nullopt,
        .pending = field.key() == "colors" && field.value().toStringList().isEmpty()
                       ? std::nullopt
                       : std::optional<C::Value>{encode(field.value())},
    });
  }
  return true;
}
void CalendarEditModel::finishAccountSave(const C::SaveResult& result, const Accounts& changes,
                                          const QStringList& staged, QStringList& obsolete) {
  // A durability error after rename still leaves the staged references on disk.
  if (result.status == C::SaveStatus::Success || result.status == C::SaveStatus::DurabilityFailure) {
    if (result.snapshot) {
      const auto names = discovered_;
      read(*result.snapshot, true);
      for (const auto& key : names.keys()) {
        if (changes.contains(key) && !changes.value(key).isEmpty() && disk_.contains(key)) {
          discovered_[key] = names.value(key);
        }
      }
      emit changed();
      if (result.status == C::SaveStatus::Success) {
        for (const auto& row : disk_) {
          obsolete.removeAll(row.value("password_keyring_key").toString());
          obsolete.removeAll(row.value("url_keyring_key").toString());
        }
        obsolete.removeDuplicates();
        clearReferences(obsolete);
      }
    }
  } else {
    clearReferences(staged);
  }
}
C::SaveResult CalendarEditModel::save(const QString& path, const C::EditBatch& edits, const C::DocumentSchema& schema) {
  C::EditBatch batch = edits;
  C::NamedTableEdits tables;
  QStringList staged;
  QStringList obsolete;
  auto changes = draft_;
  for (const auto& key : original_.keys()) {
    if (!changes.contains(key)) {
      changes.insert(key, {});
    }
  }
  for (auto it = changes.begin(); it != changes.end(); ++it) {
    const auto& key = it.key();
    const auto before = original_.value(key);
    auto& row = it.value();
    if (row == before) {
      continue;
    }
    if (!stageAccount(key, row, tables, batch, staged, obsolete)) {
      clearReferences(staged);
      C::SaveResult failure;
      failure.status = C::SaveStatus::StorageFailure;
      return failure;
    }
  }
  auto result = C::saveNamedTables(path.toStdString(), tables, batch, schema);
  finishAccountSave(result, changes, staged, obsolete);
  return result;
}
