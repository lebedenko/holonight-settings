#include "KeyboardLayoutEditModel.h"

#include <QLocale>

#include <xkbcommon/xkbregistry.h>

namespace {
const QStringList shortcuts{
    "grp:win_space_toggle",
    "grp:alt_shift_toggle",
    "grp:ctrl_shift_toggle",
    "grp:shifts_toggle",
};
const QStringList scopes{"global", "application", "window"};

struct Entry {
  QString layout, variant, label, keywords;
  [[nodiscard]] bool matches(const KeyboardConfiguration& config, int position) const {
    return config.layouts[position] == layout && config.variants[position] == variant;
  }
};

QList<Entry> readRegistry() {
  QList<Entry> entries;
  auto* context = rxkb_context_new(RXKB_CONTEXT_NO_FLAGS);
  if (context == nullptr) {
    return entries;
  }
  if (rxkb_context_parse_default_ruleset(context)) {
    for (auto* item = rxkb_layout_first(context); item != nullptr; item = rxkb_layout_next(item)) {
      Entry entry{
          .layout = QString::fromUtf8(rxkb_layout_get_name(item)),
          .variant = QString::fromUtf8(rxkb_layout_get_variant(item)),
          .label = QString::fromUtf8(rxkb_layout_get_description(item)),
          .keywords = {},
      };
      QStringList words{entry.layout, entry.variant, entry.label};
      for (auto* code = rxkb_layout_get_iso639_first(item); code != nullptr; code = rxkb_iso639_code_next(code)) {
        const auto iso = QString::fromUtf8(rxkb_iso639_code_get_code(code));
        words << iso << QLocale::languageToString(QLocale::codeToLanguage(iso));
      }
      for (auto* code = rxkb_layout_get_iso3166_first(item); code != nullptr; code = rxkb_iso3166_code_next(code)) {
        const auto iso = QString::fromUtf8(rxkb_iso3166_code_get_code(code));
        words << iso << QLocale::territoryToString(QLocale::codeToTerritory(iso));
      }
      entry.keywords = words.join(' ');
      entries.append(entry);
    }
  }
  rxkb_context_unref(context);
  return entries;
}

const QList<Entry>& registry() {
  static const auto entries = readRegistry();
  return entries;
}

QString describe(const KeyboardConfiguration& config) {
  QStringList items;
  for (int position = 0; position < config.layouts.size(); ++position) {
    QString name = config.layouts[position];
    if (!config.variants[position].isEmpty()) {
      name += "(" + config.variants[position] + ")";
    }
    if (std::cmp_equal(config.initial, position)) {
      name += " *";
    }
    items << name;
  }
  return items.join(", ") + " · " + config.shortcut + " · " + config.scope;
}
}  // namespace

KeyboardLayoutEditModel::KeyboardLayoutEditModel(KeyboardLayout* backend) : backend_(backend) {
  if (backend_ == nullptr) {
    return;
  }
  connect(backend_, &KeyboardLayout::changed, this, &KeyboardLayoutEditModel::refresh);
  connect(backend_, &KeyboardLayout::result, this, &KeyboardLayoutEditModel::completed);
  refresh();
}

void KeyboardLayoutEditModel::refresh() {
  latest_ = backend_->snapshot();
  if (latest_.layouts.size() != latest_.variants.size() || latest_.layouts.size() > 4 ||
      std::cmp_greater_equal(latest_.initial, latest_.layouts.size()) || !scopes.contains(latest_.scope) ||
      !shortcuts.contains(latest_.shortcut)) {
    latest_ = {};
  }
  draftChanged();
}

void KeyboardLayoutEditModel::draftChanged() {
  // Undoing the last edit also releases any stale baseline.
  if (!dirty() && !saving_) {
    baseline_ = draft_ = latest_;
  }
  emit changed();
}

QStringList KeyboardLayoutEditModel::names() const {
  QStringList labels;
  for (int position = 0; position < draft_.layouts.size(); ++position) {
    auto label = draft_.layouts[position] + " " + draft_.variants[position];
    for (const auto& item : registry()) {
      if (item.matches(draft_, position)) {
        label = item.label;
        break;
      }
    }
    labels << label.trimmed();
  }
  return labels;
}

int KeyboardLayoutEditModel::shortcut() const { return static_cast<int>(shortcuts.indexOf(draft_.shortcut)); }
int KeyboardLayoutEditModel::scope() const { return static_cast<int>(scopes.indexOf(draft_.scope)); }

void KeyboardLayoutEditModel::setScope(int index) {
  if (!available() || saving_ || index < 0 || index >= scopes.size()) {
    return;
  }
  draft_.scope = scopes[index];
  draftChanged();
}
void KeyboardLayoutEditModel::setShortcut(int index) {
  if (saving_ || draft_.layouts.size() < 2 || index < 0 || index >= shortcuts.size()) {
    return;
  }
  draft_.shortcut = shortcuts[index];
  draftChanged();
}
void KeyboardLayoutEditModel::setInitial(int index) {
  if (!available() || saving_ || index < 0 || index >= draft_.layouts.size()) {
    return;
  }
  draft_.initial = index;
  draftChanged();
}

QVariantList KeyboardLayoutEditModel::search(const QString& text) const {
  QVariantList rows;
  const auto query = text.trimmed();
  for (int layoutId = 0; layoutId < registry().size(); ++layoutId) {
    const auto& item = registry()[layoutId];
    if (!item.keywords.contains(query, Qt::CaseInsensitive)) {
      continue;
    }
    bool exists = false;
    for (int position = 0; position < draft_.layouts.size(); ++position) {
      exists |= item.matches(draft_, position);
    }
    if (!exists) {
      rows.append(
          QVariantMap{{"id", layoutId}, {"label", item.label}, {"layout", item.layout}, {"variant", item.variant}});
    }
  }
  return rows;
}
void KeyboardLayoutEditModel::add(int layoutId) {
  if (saving_ || !available() || draft_.layouts.size() >= 4 || layoutId < 0 || layoutId >= registry().size()) {
    return;
  }
  const auto& item = registry()[layoutId];
  for (int position = 0; position < draft_.layouts.size(); ++position) {
    if (item.matches(draft_, position)) {
      return;
    }
  }
  draft_.layouts << item.layout;
  draft_.variants << item.variant;
  draftChanged();
}
void KeyboardLayoutEditModel::remove(int index) {
  if (!available() || saving_ || index < 0 || index >= draft_.layouts.size() || draft_.layouts.size() <= 1) {
    return;
  }
  draft_.layouts.removeAt(index);
  draft_.variants.removeAt(index);
  if (initial() == index) {
    draft_.initial = 0;
  } else if (initial() > index) {
    --draft_.initial;
  }
  draftChanged();
}
void KeyboardLayoutEditModel::move(int from, int destination) {
  if (saving_ || from < 0 || destination < 0 || from >= draft_.layouts.size() || destination >= draft_.layouts.size()) {
    return;
  }
  draft_.layouts.move(from, destination);
  draft_.variants.move(from, destination);
  if (initial() == from) {
    draft_.initial = destination;
  } else if (from < initial() && initial() <= destination) {
    --draft_.initial;
  } else if (destination <= initial() && initial() < from) {
    ++draft_.initial;
  }
  draftChanged();
}

QVariantMap KeyboardLayoutEditModel::conflictRow() const {
  return {
      {"domain", "Keyboard"},
      {"property", "layouts"},
      {"label", tr("Keyboard layouts (* default)")},
      {"baseline", describe(baseline_)},
      {"disk", describe(latest_)},
      {"pending", describe(draft_)},
  };
}

void KeyboardLayoutEditModel::resolve(bool keep) {
  baseline_ = latest_;
  if (!keep) {
    draft_ = latest_;
  }
  draft_.generation = latest_.generation;
  emit changed();
}

void KeyboardLayoutEditModel::save() {
  if (saving_) {
    return;
  }
  if (!available()) {
    emit saved(tr("Keyboard settings are unavailable."));
    return;
  }
  if (conflict()) {
    emit saved(tr("Keyboard settings changed in another window."));
    return;
  }
  saving_ = true;
  emit changed();
  backend_->apply(draft_);
}

void KeyboardLayoutEditModel::completed(KeyboardLayout::Result result) {
  if (!saving_) {
    return;
  }
  saving_ = false;
  refresh();
  QString message;
  using Result = KeyboardLayout::Result;
  switch (result) {
    case Result::Success:
      resolve(false);
      message = tr("Keyboard layouts saved");
      break;
    case Result::Stale:
      message = tr("Keyboard settings changed in another window.");
      break;
    case Result::Persistence:
      message = tr("Could not write keyboard.ini.");
      break;
    case Result::Invalid:
      message = tr("The keyboard layout configuration is invalid.");
      break;
    case Result::Denied:
      message = tr("Keyboard changes are currently blocked.");
      break;
    case Result::Failed:
      message = tr("The keyboard map could not be applied.");
      break;
  }
  emit saved(message);
}
