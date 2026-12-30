#pragma once

#include <QAbstractItemModel>
#include <QObject>
#include <QQmlEngine>

#include <AudioController.h>

class AudioControllerQml : public QObject {
  Q_OBJECT
  QML_NAMED_ELEMENT(AudioController)
  QML_UNCREATABLE("AudioController instances are owned by Settings")
  Q_PROPERTY(QVariantList devices READ devices NOTIFY devicesChanged)
  Q_PROPERTY(QVariantList routes READ routes NOTIFY routesChanged)
  Q_PROPERTY(QVariantList cards READ cards NOTIFY cardsChanged)
  Q_PROPERTY(QVariantMap pending READ pending NOTIFY pendingChanged)
  Q_PROPERTY(int failures READ failures NOTIFY pendingChanged)
  Q_PROPERTY(int volume READ volume NOTIFY volumeChanged)
  Q_PROPERTY(bool muted READ muted NOTIFY mutedChanged)
  Q_PROPERTY(bool available READ available NOTIFY availableChanged)
  Q_PROPERTY(QAbstractItemModel* outputs READ outputs CONSTANT)
  Q_PROPERTY(QAbstractItemModel* inputs READ inputs CONSTANT)

 public:
  explicit AudioControllerQml(QObject* parent = nullptr);

  [[nodiscard]] int volume() const { return controller_.volume(); }
  [[nodiscard]] bool muted() const { return controller_.muted(); }
  [[nodiscard]] bool available() const { return controller_.available(); }
  [[nodiscard]] QAbstractItemModel* outputs() const { return controller_.outputs(); }
  [[nodiscard]] QAbstractItemModel* inputs() const { return controller_.inputs(); }

  [[nodiscard]] QVariantList devices() const;
  [[nodiscard]] QVariantList routes() const { return controller_.routes(); }
  [[nodiscard]] QVariantList cards() const { return controller_.cards(); }
  Q_INVOKABLE void changeDevice(bool input, uint32_t deviceId, int volume, bool mute);
  Q_INVOKABLE void changeStream(bool input, uint32_t streamId, int volume, bool mute);
  Q_INVOKABLE void move(bool input, uint32_t streamId, uint32_t target);
  Q_INVOKABLE void useDefaults(const QVariantList& streams);
  [[nodiscard]] QVariantMap pending() const { return pending_; }
  [[nodiscard]] int failures() const { return failures_; }
  void start() { controller_.start(); }
#ifdef HOLONIGHT_TESTS
  HoloNight::System::AudioController& fixture() { return controller_; }
#endif

  Q_INVOKABLE void setVolume(int percent) { controller_.setVolume(percent); }
  Q_INVOKABLE void setDefaultOutputMuted(bool muted) { controller_.setDefaultOutputMuted(muted); }
  Q_INVOKABLE void setDefaultOutput(uint32_t idx) { controller_.setDefaultOutput(idx); }
  Q_INVOKABLE void setDefaultInput(uint32_t idx) { controller_.setDefaultInput(idx); }

 Q_SIGNALS:
  void devicesChanged();
  void routesChanged();
  void cardsChanged();
  void pendingChanged();
  void volumeChanged();
  void mutedChanged();
  void availableChanged();

 private:
  void checkPendingMoves();
  void requestMove(const QVariantMap& stream, const QVariantMap& target);
  void finishMove(const QString& key, bool failed);
  QVariantMap pending_;
  QHash<QString, quint64> requests_;
  quint64 sequence_{};
  int failures_{};
  HoloNight::System::AudioController controller_;
};
