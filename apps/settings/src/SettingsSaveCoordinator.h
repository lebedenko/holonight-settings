#pragma once

#include "CalendarEditModel.h"
#include "FileTypesModel.h"
#include "KeyboardLayoutEditModel.h"
#include "LabwcTitlebarModel.h"
#include "ShortcutEditModel.h"
#include "TrashSettingsModel.h"

#include <QObject>
#include <QString>
#include <QVariantList>
#include <QtQml/qqml.h>

class AppearanceEditModel;
class AppearanceFileService;
class ShellSettingsEditModel;
class ShellConfigFileService;
class AppearanceAdapterClient;
struct AppearanceAdapterResponse;

class SettingsSaveCoordinator : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("SettingsSaveCoordinator is created by SettingsApplication")
  Q_PROPERTY(CalendarEditModel* calendar READ calendar CONSTANT)
  Q_PROPERTY(KeyboardLayoutEditModel* keyboard READ keyboard CONSTANT)
  Q_PROPERTY(ShortcutEditModel* shortcuts READ shortcuts CONSTANT)
  Q_PROPERTY(LabwcTitlebarModel* titlebar READ titlebar CONSTANT)
  Q_PROPERTY(FileTypesModel* fileTypes READ fileTypes CONSTANT)
  Q_PROPERTY(TrashSettingsModel* trash READ trash CONSTANT)
  Q_PROPERTY(bool isDirty READ isDirty NOTIFY isDirtyChanged)
  Q_PROPERTY(bool isBusy READ isBusy NOTIFY isBusyChanged)
  Q_PROPERTY(QString resultText READ resultText NOTIFY resultTextChanged)
  Q_PROPERTY(QVariantList conflicts READ conflicts NOTIFY conflictsChanged)
  Q_PROPERTY(QString conflictDomain READ conflictDomain NOTIFY conflictDomainChanged)

 public:
  SettingsSaveCoordinator(AppearanceEditModel* appearance, AppearanceFileService* appearance_files,
                          ShellSettingsEditModel* shell, ShellConfigFileService* shell_files,
                          AppearanceAdapterClient* adapter = nullptr, QObject* parent = nullptr);
  [[nodiscard]] CalendarEditModel* calendar() const;
  KeyboardLayoutEditModel* keyboard() { return &keyboard_; }
  ShortcutEditModel* shortcuts() { return &shortcuts_; }
  LabwcTitlebarModel* titlebar() { return &titlebar_; }
  FileTypesModel* fileTypes() { return &file_types_; }
  void initializeTrash();
  void connectAdapter();
  [[nodiscard]] TrashSettingsModel* trash() const { return trash_; }
  [[nodiscard]] bool isDirty() const;
  [[nodiscard]] bool isBusy() const { return busy_; }
  [[nodiscard]] QString resultText() const { return result_text_; }
  [[nodiscard]] QString conflictDomain() const { return conflict_domain_; }
  Q_INVOKABLE void save();
  Q_INVOKABLE void discard();
  [[nodiscard]] QVariantList conflicts() const;
  Q_INVOKABLE void resolveConflict(const QString& domain, const QString& property, bool keepPending);
  Q_INVOKABLE void cancelConflict();
  Q_INVOKABLE void reapplyAppearance();
  Q_INVOKABLE void refreshIntegrations();
  Q_INVOKABLE void restoreNativeDefaults();

 Q_SIGNALS:
  void isDirtyChanged();
  void isBusyChanged();
  void resultTextChanged();
  void conflictDomainChanged();
  void conflictsChanged();

 private:
  void setBusy(bool value);
  void setResult(QString value);
  void setConflict(QString value);
  FileTypesModel file_types_;
  KeyboardLayoutEditModel keyboard_;
  ShortcutEditModel shortcuts_;
  LabwcTitlebarModel titlebar_;
  void saveKeyboard();
  void completeSave();
  QStringList outcomes_;
  void savePreferences();
  void saveTrash();
  void finishSave(const QString& appearance_result = {});
  AppearanceEditModel* appearance_;
  AppearanceFileService* appearance_files_;
  ShellSettingsEditModel* shell_;
  ShellConfigFileService* shell_files_;
  AppearanceAdapterClient* adapter_;
  TrashSettingsModel* trash_ = nullptr;
  bool busy_{false};
  int succeeded_{0};
  int failed_{0};
  bool appearance_staged_{false};
  QString result_text_;
  QString conflict_domain_;
};
