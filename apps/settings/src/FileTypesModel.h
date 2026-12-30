#pragma once

#include "FileRevision.h"

#include <QMap>
#include <QObject>
#include <QUrl>
#include <QVariantList>
#include <QtQml/qqml.h>

class QDomDocument;

class FileTypesModel : public QObject {
  Q_OBJECT
  QML_ELEMENT
  QML_UNCREATABLE("Owned by SettingsSaveCoordinator")
  Q_PROPERTY(QVariantList types READ types NOTIFY changed)
  Q_PROPERTY(QVariantList applications READ applications NOTIFY changed)
  Q_PROPERTY(QString error READ error NOTIFY changed)

 public:
  struct Definition {
    QString description;
    QString icon;
    QStringList patterns;
    bool operator==(const Definition&) const = default;
  };
  struct Associations {
    QStringList defaults;
    QStringList added;
    QStringList removed;
    bool operator==(const Associations&) const = default;
  };

  explicit FileTypesModel(QObject* parent = nullptr);
  [[nodiscard]] bool isDirty() const;
  [[nodiscard]] QString error() const { return error_; }
  [[nodiscard]] QVariantList types() const { return types_; }
  [[nodiscard]] QVariantList applications() const { return applications_; }
  Q_INVOKABLE void open();
  Q_INVOKABLE QString edit(const QString& name, const QString& description, const QString& icon,
                           const QString& patterns, bool creating);
  Q_INVOKABLE void resetType(const QString& name);
  Q_INVOKABLE void resetApps(const QString& name);
  Q_INVOKABLE void associate(const QString& name, const QString& appId, bool enabled);
  Q_INVOKABLE void setDefault(const QString& name, const QString& appId);
  Q_INVOKABLE [[nodiscard]] QVariantMap details(const QString& name) const;
  Q_INVOKABLE [[nodiscard]] QString preview(const QUrl& path) const;
  void load();
  QString save();

 Q_SIGNALS:
  void changed();

 private:
  void refresh();
  void loadDefinitions();
  void loadInheritedRules();
  void readPackageRules(const QDomDocument& xml);
  void loadAssociations();
  void loadApplications();
  [[nodiscard]] QString preparePreview(const QString& folder) const;
  [[nodiscard]] QString defaultApp(const QString& name) const;
  QString saveDefinitions();
  QString saveApps();
  QString package_;
  QString associations_;
  FileRevision package_revision_;
  FileRevision associations_revision_;
  QString error_;
  QMap<QString, QStringList> magic_;
  QMap<QString, Definition> inherited_;
  QMap<QString, Definition> saved_;
  QMap<QString, Definition> pending_;
  QMap<QString, Associations> saved_apps_;
  QMap<QString, Associations> pending_apps_;
  QMap<QString, QString> defaults_;
  QMap<QString, QStringList> supported_;
  QMap<QString, QString> app_names_;
  QMap<QString, QString> app_icons_;
  QVariantList types_;
  QVariantList applications_;
};
