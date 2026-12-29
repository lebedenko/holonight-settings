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
  [[nodiscard]] bool available() const { return latest_.generation != 0; }
  [[nodiscard]] bool saving() const { return saving_; }
  [[nodiscard]] bool dirty() const { return draft_ != baseline_; }
  [[nodiscard]] bool conflict() const { return available() && dirty() && baseline_.generation != latest_.generation; }
  [[nodiscard]] QVariantMap conflictRow() const;
  [[nodiscard]] QStringList names() const;
  [[nodiscard]] int initial() const { return static_cast<int>(draft_.initial); }
  [[nodiscard]] int shortcut() const;
  [[nodiscard]] int scope() const;
  void setInitial(int index);
  void setShortcut(int index);
  void setScope(int index);
  Q_INVOKABLE [[nodiscard]] QVariantList search(const QString& text) const;
  Q_INVOKABLE void add(int layoutId);
  Q_INVOKABLE void remove(int index);
  Q_INVOKABLE void move(int from, int destination);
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
