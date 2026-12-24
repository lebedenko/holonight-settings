#pragma once

#include <QVariantList>
#include <QtQml/qqml.h>

#include <holonight_system/compositor/KeyboardLayout.h>

class KeyboardLayoutEditModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("Owned by SettingsSaveCoordinator")
  Q_PROPERTY(bool available READ available NOTIFY changed)
  Q_PROPERTY(bool saving READ saving NOTIFY changed)
  Q_PROPERTY(QStringList names READ names NOTIFY changed)
  Q_PROPERTY(int initial READ initial WRITE setInitial NOTIFY changed)
  Q_PROPERTY(int shortcut READ shortcut WRITE setShortcut NOTIFY changed)
  Q_PROPERTY(int scope READ scope WRITE setScope NOTIFY changed)
 public:
  explicit KeyboardLayoutEditModel(KeyboardLayout* backend);
  bool available() const { return latest_.generation != 0; }
  bool saving() const { return saving_; }
  bool dirty() const { return draft_ != baseline_; }
  bool conflict() const { return available() && dirty() && baseline_.generation != latest_.generation; }
  QVariantMap conflictRow() const;
  QStringList names() const;
  int initial() const { return static_cast<int>(draft_.initial); }
  int shortcut() const;
  int scope() const;
  void setInitial(int index);
  void setShortcut(int index);
  void setScope(int index);
  Q_INVOKABLE QVariantList search(const QString& text) const;
  Q_INVOKABLE void add(int id);
  Q_INVOKABLE void remove(int index);
  Q_INVOKABLE void move(int from, int to);
  void resolve(bool keep);
  void save();

 signals:
  void changed();
  void saved(const QString& message);

 private:
  void refresh();
  void draftChanged();
  void completed(KeyboardLayout::Result result);
  KeyboardLayout* backend_;
  KeyboardConfiguration baseline_, latest_, draft_;
  bool saving_ = false;
};
