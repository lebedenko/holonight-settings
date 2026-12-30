#include "FileTypesModel.h"

#include <QDir>
#include <QProcess>
#include <QTemporaryDir>

#include <gtest/gtest.h>

namespace {
class FileTypes : public testing::Test {
 protected:
  // GIO caches the application search path for the process lifetime.
  inline static QTemporaryDir directory;
  [[nodiscard]] FileTypesModel& model() { return model_; }
  [[nodiscard]] const QString& name() const { return name_; }
  [[nodiscard]] const QString& config() const { return config_; }
  [[nodiscard]] const QString& package() const { return package_; }

  void setEnvironment(const QByteArray& key, const QByteArray& value) {
    previous.insert(key, qgetenv(key.constData()));
    qputenv(key.constData(), value);
  }

  void SetUp() override {
    ASSERT_TRUE(directory.isValid());
    setEnvironment("XDG_CONFIG_HOME", directory.path().toUtf8());
    setEnvironment("XDG_DATA_HOME", directory.path().toUtf8());
    ASSERT_TRUE(QDir().mkpath(directory.filePath("applications")));
    write(directory.filePath("applications/hn-test.desktop"),
          "[Desktop Entry]\nType=Application\nName=Test Viewer\nExec=/bin/true\nMimeType=application/pdf;\n");
    if (QFile::exists(package())) {
      ASSERT_TRUE(QFile::remove(package()));
    }
    write(config(), "# retained\n[Default Applications]\ntext/plain=other.desktop;\n");
    model().open();
    ASSERT_TRUE(model().error().isEmpty());
  }

  void TearDown() override {
    for (auto it = previous.cbegin(); it != previous.cend(); ++it) {
      if (it.value().isNull()) {
        qunsetenv(it.key().constData());
      } else {
        qputenv(it.key().constData(), it.value());
      }
    }
  }

  static void write(const QString& path, const QByteArray& data) {
    QFile file(path);
    ASSERT_TRUE(file.open(QIODevice::WriteOnly));
    ASSERT_EQ(file.write(data), data.size());
  }

  static QByteArray read(const QString& path) {
    QFile file(path);
    return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray{};
  }

  static QByteArray query(const QStringList& args) {
    QProcess process;
    process.start("gio", args);
    EXPECT_TRUE(process.waitForFinished());
    return process.readAllStandardOutput();
  }

 private:
  FileTypesModel model_;
  const QString name_ = "application/x-holonight-test";
  const QString config_ = directory.filePath("mimeapps.list");
  const QString package_ = directory.filePath("mime/packages/holonight-settings.xml");
  QMap<QByteArray, QByteArray> previous;
};

TEST_F(FileTypes, DefinitionPreviewSaveAndIndependentResets) {
  const auto path = directory.filePath("sample.hntest");
  write(path, "sample");
  EXPECT_FALSE(model().edit("../bad", "Test", "", "*.bad", true).isEmpty());
  ASSERT_TRUE(model().edit(name(), "Test", "text-x-generic", "*.hntest", true).isEmpty());
  model().setDefault(name(), "hn-test.desktop");
  EXPECT_TRUE(model().preview(QUrl::fromLocalFile(path)).contains(name()));
  EXPECT_TRUE(model().preview(QUrl::fromLocalFile(path)).contains("Test Viewer"));
  EXPECT_TRUE(model().isDirty());
  EXPECT_FALSE(QFile::exists(package()));
  model().save();
  ASSERT_FALSE(model().isDirty());
  EXPECT_TRUE(query({"info", "-a", "standard::content-type", path}).contains(name().toUtf8()));
  EXPECT_TRUE(query({"mime", name()}).contains("hn-test.desktop"));
  EXPECT_TRUE(read(config()).contains("# retained"));
  EXPECT_TRUE(read(config()).contains("text/plain=other.desktop;"));
  model().resetApps(name());
  model().save();
  EXPECT_FALSE(read(config()).contains("hn-test.desktop"));
  EXPECT_TRUE(read(package()).contains("*.hntest"));
  model().resetType(name());
  model().save();
  EXPECT_FALSE(query({"info", "-a", "standard::content-type", path}).contains(name().toUtf8()));
}

TEST_F(FileTypes, DiscardAndExternalChanges) {
  EXPECT_FALSE(model().details("application/pdf").value("magic").toString().isEmpty());
  model().setDefault("application/pdf", "hn-test.desktop");
  model().load();
  EXPECT_FALSE(model().isDirty());
  model().setDefault("application/pdf", "hn-test.desktop");
  write(config(), "# external\n");
  model().save();
  EXPECT_TRUE(model().isDirty());
  EXPECT_EQ(read(config()), "# external\n");
  model().load();
  model().setDefault("application/pdf", "hn-test.desktop");
  model().save();
  EXPECT_TRUE(query({"mime", "application/pdf"}).contains("hn-test.desktop"));
}

TEST_F(FileTypes, FailedRebuildKeepsPendingChangesAndSavesApps) {
  setEnvironment("PATH", directory.path().toUtf8());
  ASSERT_TRUE(model().edit(name(), "Test", "", "*.hntest", true).isEmpty());
  model().setDefault(name(), "hn-test.desktop");
  model().save();
  EXPECT_TRUE(model().isDirty());
  EXPECT_FALSE(QFile::exists(package()));
  EXPECT_TRUE(read(config()).contains("hn-test.desktop"));
}
}  // namespace
