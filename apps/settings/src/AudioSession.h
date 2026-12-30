#pragma once

#include <QElapsedTimer>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantMap>

#include <pulse/pulseaudio.h>

class AudioSession : public QObject {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(bool running READ running NOTIFY changed)
  Q_PROPERTY(QVariantMap result READ result NOTIFY changed)
  Q_PROPERTY(QVariantMap evidence READ evidence NOTIFY evidenceChanged)
  Q_PROPERTY(QVariantList tests READ tests NOTIFY changed)

 public:
  explicit AudioSession(QObject* parent = nullptr);
  ~AudioSession() override;
  bool running() const { return loop_ != nullptr; }
  QVariantMap result() const { return result_; }
  QVariantMap evidence() const { return evidence_; }
  QVariantList tests() const { return tests_; }
  Q_INVOKABLE void start(const QVariantMap& device, int side);
  Q_INVOKABLE void cancel();
  Q_INVOKABLE void confirm(bool heard);
  Q_INVOKABLE void inspect(const QVariantMap& card);
  Q_INVOKABLE QVariantMap conflict(const QVariantMap& card, const QVariantMap& endpoint,
                                   const QVariantMap& evidence) const;
  Q_INVOKABLE void recover(const QVariantMap& card, const QVariantMap& endpoint, const QString& profile);
  Q_PROPERTY(QString recovery READ recovery NOTIFY recoveryChanged)
  QString recovery() const { return recovery_; }
  Q_INVOKABLE QString preview(const QVariantList& cards, const QVariantList& devices, const QVariantList& routes) const;
  Q_INVOKABLE bool save(const QUrl& file, const QString& preview) const;

 signals:
  void changed();
  void evidenceChanged();
  void recoveryChanged();

 private:
  void tick();
  void finish(const QString& status);
  void readSamples();
  void playTone();
  QTimer timer_;
  QElapsedTimer elapsed_;
  pa_mainloop* loop_{};
  pa_context* context_{};
  pa_stream* stream_{};
  QVariantMap device_;
  QVariantMap result_;
  QVariantMap evidence_;
  QString recovery_;
  QVariantList tests_;
  quint64 generation_{};
  int side_{};
  int samples_{};
  double peak_{};
  double squares_{};
  bool missing_{};
  bool sent_{};
};

QVariantMap inspectAudioCard(const QVariantMap& card);
