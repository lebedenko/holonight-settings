#include "SettingsSaveCoordinator.h"

#include "AppearanceAdapterClient.h"
#include "AppearanceEditModel.h"
#include "AppearanceFileService.h"
#include "ShellConfigFileService.h"
#include "ShellSettingsEditModel.h"

SettingsSaveCoordinator::SettingsSaveCoordinator(AppearanceEditModel* appearance,
                                                 AppearanceFileService* appearance_files, ShellSettingsEditModel* shell,
                                                 ShellConfigFileService* shell_files, AppearanceAdapterClient* adapter,
                                                 QObject* parent)
    : QObject(parent),
      keyboard_(KeyboardLayout::create(this)),
      titlebar_((adapter != nullptr) ? adapter->executable() : QString{}),
      appearance_(appearance),
      appearance_files_(appearance_files),
      shell_(shell),
      shell_files_(shell_files),
      adapter_(adapter) {
  connect(&file_types_, &FileTypesModel::changed, this, &SettingsSaveCoordinator::isDirtyChanged);
  connect(calendar(), &CalendarEditModel::changed, this, &SettingsSaveCoordinator::isDirtyChanged);
  connect(calendar(), &CalendarEditModel::changed, this, &SettingsSaveCoordinator::conflictsChanged);
  connect(&keyboard_, &KeyboardLayoutEditModel::changed, this, &SettingsSaveCoordinator::isDirtyChanged);
  connect(&shortcuts_, &ShortcutEditModel::changed, this, &SettingsSaveCoordinator::isDirtyChanged);
  connect(&shortcuts_, &ShortcutEditModel::changed, this, &SettingsSaveCoordinator::conflictsChanged);
  connect(&keyboard_, &KeyboardLayoutEditModel::changed, this, &SettingsSaveCoordinator::conflictsChanged);
  connect(&shortcuts_, &ShortcutEditModel::saved, this, [this](const QString& result) {
    outcomes_ << result;
    if (shortcuts_.conflict() && conflict_domain_.isEmpty()) {
      setConflict("Shortcuts");
    }
    setResult(outcomes_.join(QStringLiteral("; ")));
    setBusy(false);
  });
  connect(&keyboard_, &KeyboardLayoutEditModel::saved, this, [this](const QString& result) {
    outcomes_ << result;
    if (keyboard_.conflict() && conflict_domain_.isEmpty()) {
      setConflict("Keyboard");
    }
    completeSave();
  });
  connect(&titlebar_, &LabwcTitlebarModel::changed, this, &SettingsSaveCoordinator::isDirtyChanged);
  connect(&titlebar_, &LabwcTitlebarModel::changed, this, &SettingsSaveCoordinator::conflictsChanged);
  connect(&titlebar_, &LabwcTitlebarModel::saved, this, [this](const QString& result) {
    outcomes_ << result;
    if (titlebar_.conflict()) {
      setConflict("Window titlebar");
    }
    saveKeyboard();
  });
  connect(appearance_, &AppearanceEditModel::isDirtyChanged, this, &SettingsSaveCoordinator::isDirtyChanged);
  connect(shell_, &ShellSettingsEditModel::isDirtyChanged, this, &SettingsSaveCoordinator::isDirtyChanged);
  connect(appearance_->document(), &DocumentEditSession::stateChanged, this,
          &SettingsSaveCoordinator::conflictsChanged);
  connect(shell_->document(), &DocumentEditSession::stateChanged, this, &SettingsSaveCoordinator::conflictsChanged);
  connectAdapter();
}
void SettingsSaveCoordinator::connectAdapter() {
  if (adapter_ != nullptr) {
    connect(adapter_, &AppearanceAdapterClient::completed, this, [this](const AppearanceAdapterResponse&) {
      if (!busy_) {
        return;
      }
      if (!appearance_staged_) {
        setResult(adapter_->resultText());
        setBusy(false);
        return;
      }
      if (!appearance_files_->commit()) {
        appearance_staged_ = false;
        ++failed_;
        finishSave(QStringLiteral("Appearance: ") + appearance_files_->error());
        return;
      }
      appearance_staged_ = false;
      const auto remaining = conflicts();
      setConflict(remaining.isEmpty() ? QString{}
                                      : remaining.first().toMap().value(QStringLiteral("domain")).toString());
      ++succeeded_;
      outcomes_ << adapter_->resultText();
      finishSave();
    });
    connect(adapter_, &AppearanceAdapterClient::failed, this, [this](const QString& diagnostic) {
      if (!busy_) {
        return;
      }
      if (!appearance_staged_) {
        setResult(diagnostic);
        setBusy(false);
        return;
      }
      const bool restored = appearance_files_->rollback();
      appearance_staged_ = false;
      ++failed_;
      finishSave(restored ? QStringLiteral("Appearance: ") + diagnostic
                          : QStringLiteral("Appearance: ") + diagnostic + QStringLiteral("; rollback refused: ") +
                                appearance_files_->error());
    });
  }
}
void SettingsSaveCoordinator::initializeTrash() {
  trash_ = new TrashSettingsModel(this);
  connect(trash_, &TrashSettingsModel::changed, this, &SettingsSaveCoordinator::isDirtyChanged);
}

CalendarEditModel* SettingsSaveCoordinator::calendar() const { return shell_files_->calendar(); }
bool SettingsSaveCoordinator::isDirty() const {
  return file_types_.isDirty() || calendar()->dirty() || shortcuts_.dirty() || keyboard_.dirty() || titlebar_.dirty() ||
         appearance_->isDirty() || shell_->isDirty() || (trash_ != nullptr && trash_->isDirty());
}
void SettingsSaveCoordinator::setBusy(bool value) {
  if (busy_ == value) {
    return;
  }
  busy_ = value;
  emit isBusyChanged();
}
void SettingsSaveCoordinator::setResult(QString value) {
  if (result_text_ == value) {
    return;
  }
  result_text_ = std::move(value);
  emit resultTextChanged();
}
void SettingsSaveCoordinator::setConflict(QString value) {
  if (conflict_domain_ == value) {
    return;
  }
  conflict_domain_ = std::move(value);
  emit conflictDomainChanged();
}

void SettingsSaveCoordinator::save() {
  if (busy_ || !isDirty()) {
    return;
  }
  setBusy(true);
  setConflict({});
  outcomes_.clear();
  succeeded_ = 0;
  failed_ = 0;
  appearance_staged_ = false;
  if (appearance_->isDirty()) {
    const auto result = adapter_ != nullptr ? appearance_files_->stage() : appearance_files_->save();
    if (result == AppearanceFileService::SaveResult::Success) {
      if (adapter_ != nullptr) {
        appearance_staged_ = true;
      } else {
        ++succeeded_;
        outcomes_ << QStringLiteral("Appearance saved");
      }
    } else {
      ++failed_;
      if (result == AppearanceFileService::SaveResult::Conflict) {
        setConflict(QStringLiteral("Appearance"));
      }
      outcomes_ << QStringLiteral("Appearance: ") + appearance_files_->error();
    }
  }
  savePreferences();
  if (file_types_.isDirty()) {
    outcomes_ << file_types_.save();
  }
  saveTrash();
  if (appearance_staged_) {
    adapter_->apply(appearance_files_->path());
    return;
  }
  finishSave();
}

void SettingsSaveCoordinator::savePreferences() {
  if (shell_->isDirty() || calendar()->dirty()) {
    const auto result = shell_files_->save();
    if (result == ShellConfigFileService::SaveResult::Success) {
      ++succeeded_;
      outcomes_ << QStringLiteral("Preferences saved");
    } else {
      ++failed_;
      if (result == ShellConfigFileService::SaveResult::Conflict && conflict_domain_.isEmpty()) {
        setConflict(QStringLiteral("Preferences"));
      }
      outcomes_ << QStringLiteral("Preferences: ") + shell_files_->error();
    }
  }
}

void SettingsSaveCoordinator::saveTrash() {
  if (trash_ != nullptr && trash_->isDirty()) {
    if (trash_->save()) {
      ++succeeded_;
      outcomes_ << tr("Trash settings saved");
    } else {
      ++failed_;
      outcomes_ << tr("Trash settings could not be saved. %1").arg(trash_->error());
    }
  }
}

void SettingsSaveCoordinator::finishSave(const QString& appearance_result) {
  if (!appearance_result.isEmpty()) {
    outcomes_ << appearance_result;
  } else if (appearance_staged_ || (succeeded_ > 0 && outcomes_.isEmpty())) {
    outcomes_ << QStringLiteral("Appearance saved");
  }
  if (titlebar_.dirty()) {
    titlebar_.save();
    return;
  }
  saveKeyboard();
}
void SettingsSaveCoordinator::saveKeyboard() {
  if (keyboard_.dirty()) {
    keyboard_.save();
  } else {
    completeSave();
  }
}
void SettingsSaveCoordinator::completeSave() {
  if (shortcuts_.dirty()) {
    shortcuts_.save();
    return;
  }
  setResult(outcomes_.join(QStringLiteral("; ")));
  setBusy(false);
}
void SettingsSaveCoordinator::discard() {
  if (busy_) {
    return;
  }
  setBusy(true);
  keyboard_.resolve(false);
  shortcuts_.resolve(false);
  QStringList errors;
  if (file_types_.isDirty()) {
    file_types_.load();
  }
  if (!appearance_files_->load()) {
    errors << QStringLiteral("Appearance: ") + appearance_files_->error();
  }
  if (!shell_files_->load()) {
    errors << QStringLiteral("Preferences: ") + shell_files_->error();
  }
  if (trash_ != nullptr) {
    trash_->load();
    if (!trash_->error().isEmpty()) {
      errors << tr("Trash settings could not be loaded. %1").arg(trash_->error());
    }
  }
  setConflict({});
  const bool reload_titlebar = !titlebar_.path().isEmpty();
  auto finish = [this, errors, reload_titlebar] mutable {
    if (reload_titlebar && !titlebar_.error().isEmpty()) {
      errors << tr("Window titlebar: %1").arg(titlebar_.error());
    }
    setResult(errors.isEmpty() ? QStringLiteral("Changes discarded") : errors.join(QStringLiteral("; ")));
    setBusy(false);
  };
  if (reload_titlebar) {
    titlebar_.discard();
    if (titlebar_.loading()) {
      connect(&titlebar_, &LabwcTitlebarModel::changed, this, finish, Qt::SingleShotConnection);
      return;
    }
  }
  finish();
}
QVariantList SettingsSaveCoordinator::conflicts() const {
  QVariantList result;
  for (const auto& domain : {QStringLiteral("Appearance"), QStringLiteral("Preferences")}) {
    const auto* document = domain == QStringLiteral("Appearance") ? appearance_->document() : shell_->document();
    for (const auto& item : document->conflicts()) {
      auto row = item.toMap();
      row["domain"] = domain;
      result.push_back(row);
    }
  }
  result.append(calendar()->conflicts());
  if (shortcuts_.conflict()) {
    result.append(shortcuts_.conflictRow());
  }
  if (keyboard_.conflict()) {
    result.append(keyboard_.conflictRow());
  }
  if (titlebar_.conflict()) {
    result.append(titlebar_.conflictRow());
  }
  return result;
}
void SettingsSaveCoordinator::resolveConflict(const QString& domain, const QString& property, bool keepPending) {
  if (busy_) {
    return;
  }
  if (domain == "Calendar") {
    calendar()->resolve(property, keepPending);
    if (conflicts().isEmpty()) {
      setConflict({});
    }
    return;
  }
  if (domain == "Shortcuts") {
    shortcuts_.resolve(keepPending);
    if (conflicts().isEmpty()) {
      setConflict({});
    }
    return;
  }
  if (domain == "Keyboard") {
    keyboard_.resolve(keepPending);
    if (conflicts().isEmpty()) {
      setConflict({});
    }
    return;
  }
  if (domain == "Window titlebar") {
    titlebar_.resolve(keepPending);
    if (conflicts().isEmpty()) {
      setConflict({});
    }
    return;
  }
  auto* document = domain == QStringLiteral("Appearance") ? appearance_->document() : shell_->document();
  document->resolve(property, keepPending);
  if (conflicts().isEmpty()) {
    setConflict({});
  }
}
void SettingsSaveCoordinator::cancelConflict() {
  setConflict({});
  setResult(QStringLiteral("Save cancelled; edits retained"));
}

void SettingsSaveCoordinator::reapplyAppearance() {
  if (busy_ || adapter_ == nullptr || appearance_->isDirty()) {
    return;
  }
  setBusy(true);
  adapter_->apply(appearance_files_->path());
}
void SettingsSaveCoordinator::refreshIntegrations() {
  if (busy_ || adapter_ == nullptr) {
    return;
  }
  adapter_->status(appearance_files_->path());
}
void SettingsSaveCoordinator::restoreNativeDefaults() {
  if (busy_ || adapter_ == nullptr || appearance_->isDirty()) {
    return;
  }
  setBusy(true);
  adapter_->revert();
}
