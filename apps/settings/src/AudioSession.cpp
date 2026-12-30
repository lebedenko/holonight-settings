#include "AudioSession.h"

#include <QFutureWatcher>
#include <QJsonDocument>
#include <QSaveFile>
#include <QtConcurrentRun>

#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <span>

AudioSession::AudioSession(QObject* parent) : QObject(parent) {
  connect(&timer_, &QTimer::timeout, this, &AudioSession::tick);
}

AudioSession::~AudioSession() { cancel(); }

void AudioSession::cancel() {
  timer_.stop();
  if (stream_ != nullptr) {
    pa_stream_disconnect(stream_);
    pa_stream_unref(stream_);
    stream_ = nullptr;
  }
  if (context_ != nullptr) {
    pa_context_disconnect(context_);
    pa_context_unref(context_);
    context_ = nullptr;
  }
  if (loop_ != nullptr) {
    pa_mainloop_free(loop_);
    loop_ = nullptr;
  }
  result_.clear();
  emit changed();
}

void AudioSession::start(const QVariantMap& device, int side) {
  cancel();
  device_ = device;
  side_ = side;
  samples_ = 0;
  squares_ = peak_ = 0;
  missing_ = sent_ = false;
  result_.clear();
  if (device["muted"].toBool()) {
    finish("muted");
    return;
  }
  loop_ = pa_mainloop_new();
  if (loop_ != nullptr) {
    context_ = pa_context_new(pa_mainloop_get_api(loop_), "HoloNight Audio test");
  }
  if (context_ == nullptr || pa_context_connect(context_, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0) {
    finish("failed");
    return;
  }
  elapsed_.start();
  timer_.start(15);
  emit changed();
}

void AudioSession::tick() {
  for (int i = 0; i < 16; ++i) {
    const int events = pa_mainloop_iterate(loop_, 0, nullptr);
    if (events < 0) {
      finish("failed");
      return;
    }
    if (events == 0) {
      break;
    }
  }
  const auto state = pa_context_get_state(context_);
  if (!PA_CONTEXT_IS_GOOD(state)) {
    finish("failed");
    return;
  }
  if (stream_ == nullptr) {
    if (elapsed_.elapsed() > 3000) {
      finish("failed");
    } else if (state == PA_CONTEXT_READY) {
      connectStream();
    }
    return;
  }
  const auto streamState = pa_stream_get_state(stream_);
  if (!PA_STREAM_IS_GOOD(streamState)) {
    finish("failed");
    return;
  }
  if (streamState != PA_STREAM_READY) {
    if (elapsed_.elapsed() > 3000) {
      finish("failed");
    }
    return;
  }
  if (pa_stream_get_device_index(stream_) != device_["deviceId"].toUInt()) {
    finish("failed");
    return;
  }
  if (device_["input"].toBool()) {
    if (!sent_) {
      elapsed_.restart();
      sent_ = true;
    }
    readSamples();
  } else {
    playTone();
  }
}

void AudioSession::connectStream() {
  const bool input = device_["input"].toBool();
  const auto rate = device_["sampleRate"].toUInt();
  const pa_sample_spec spec{
      .format = PA_SAMPLE_FLOAT32NE,
      .rate = rate,
      .channels = static_cast<uint8_t>(input || side_ == 0 ? 1 : 2),
  };
  if (pa_sample_spec_valid(&spec) == 0) {
    finish("failed");
    return;
  }
  auto* props = pa_proplist_new();
  pa_proplist_sets(props, "holonight.audio.internal", "1");
  stream_ = pa_stream_new_with_proplist(context_, "holonight-audio-test", &spec, nullptr, props);
  pa_proplist_free(props);
  if (stream_ == nullptr) {
    finish("failed");
    return;
  }
  const auto name = device_["name"].toString().toUtf8();
  // PulseAudio accepts combinations of these flags as a bitmask.
  // NOLINTNEXTLINE(clang-analyzer-optin.core.EnumCastOutOfRange)
  const auto flags = static_cast<pa_stream_flags_t>(PA_STREAM_DONT_MOVE | PA_STREAM_ADJUST_LATENCY);
  const pa_buffer_attr attr{
      .maxlength = UINT32_MAX,
      .tlength = UINT32_MAX,
      .prebuf = UINT32_MAX,
      .minreq = UINT32_MAX,
      .fragsize = rate / 20 * 4,
  };
  const int connected = input ? pa_stream_connect_record(stream_, name.constData(), &attr, flags)
                              : pa_stream_connect_playback(stream_, name.constData(), nullptr, flags, nullptr, nullptr);
  if (connected < 0) {
    finish("failed");
  }
}

void AudioSession::readSamples() {
  const int total = device_["sampleRate"].toInt() * 3;
  double level = 0;
  while (samples_ < total) {
    const void* data = nullptr;
    size_t bytes = 0;
    if (pa_stream_peek(stream_, &data, &bytes) < 0) {
      finish("failed");
      return;
    }
    if (bytes == 0) {
      break;
    }
    if (data == nullptr) {
      missing_ = true;
    } else {
      const int count = std::min(total - samples_, static_cast<int>(bytes / sizeof(float)));
      for (const double value : std::span(static_cast<const float*>(data), static_cast<size_t>(count))) {
        level = std::max(level, std::abs(value));
        peak_ = std::max(peak_, level);
        squares_ += value * value;
      }
      samples_ += count;
    }
    if (pa_stream_drop(stream_) < 0) {
      finish("failed");
      return;
    }
  }
  if (samples_ == total || elapsed_.elapsed() >= 3200) {
    if (missing_ || samples_ < total) {
      finish("missing");
    } else {
      finish(peak_ == 0 ? "silence" : "measured");
    }
  } else {
    result_["level"] = level;
    emit changed();
  }
}

void AudioSession::playTone() {
  const int rate = device_["sampleRate"].toInt();
  const int frames = rate / 2;
  const int channels = side_ != 0 ? 2 : 1;
  if (!sent_) {
    elapsed_.restart();
    sent_ = true;
  }
  if (elapsed_.elapsed() > 2000) {
    finish("failed");
    return;
  }
  if (samples_ < frames) {
    const size_t writable = pa_stream_writable_size(stream_);
    if (writable == std::numeric_limits<size_t>::max()) {
      finish("failed");
      return;
    }
    const int count = std::min(frames - samples_, static_cast<int>(writable / (channels * sizeof(float))));
    if (count == 0) {
      return;
    }
    QList<float> tone(count * channels, 0);
    for (int i = 0; i < count; ++i) {
      const int frame = samples_ + i;
      const double envelope = std::min({1., frame * 100. / rate, (frames - frame) * 100. / rate});
      const auto sample = 0.05 * envelope * std::sin(2 * std::numbers::pi * 440 * frame / rate);
      tone[(i * channels) + (side_ == 2 ? 1 : 0)] = static_cast<float>(sample);
    }
    if (pa_stream_write(stream_, tone.constData(), tone.size() * sizeof(float), nullptr, 0, PA_SEEK_RELATIVE) < 0) {
      finish("failed");
      return;
    }
    samples_ += count;
  }
  if (samples_ == frames && elapsed_.elapsed() > 700) {
    finish("played");
  }
}

void AudioSession::finish(const QString& status) {
  cancel();
  result_ = {{"status", status}, {"input", device_["input"]}, {"side", side_}, {"cardId", device_["cardId"]}};
  if (status == "measured" || status == "silence") {
    result_["level"] = peak_;
    result_["peak"] = peak_ != 0 ? QString::number(20 * std::log10(peak_), 'f', 1) : "−∞";
    result_["rms"] = squares_ != 0 ? QString::number(10 * std::log10(squares_ / samples_), 'f', 1) : "−∞";
    result_["clipping"] = peak_ >= 1;
  }
  if (status != "played") {
    tests_.append(result_);
  }
  emit changed();
}

void AudioSession::confirm(bool heard) {
  if (result_["status"] != "played") {
    return;
  }
  result_["status"] = heard ? "heard" : "inaudible";
  tests_.append(result_);
  emit changed();
}

void AudioSession::inspect(const QVariantMap& card) {
  evidence_.clear();
  emit evidenceChanged();
  const auto generation = ++generation_;
  if (card.isEmpty()) {
    return;
  }
  auto* watcher = new QFutureWatcher<QVariantMap>(this);
  connect(watcher, &QFutureWatcherBase::finished, this, [this, watcher, generation] {
    if (generation == generation_) {
      evidence_ = watcher->result();
      emit evidenceChanged();
    }
    watcher->deleteLater();
  });
  watcher->setFuture(QtConcurrent::run([card] {
    auto result = inspectAudioCard(card);
    result["cardId"] = card["id"];
    return result;
  }));
}

namespace {
QVariantMap reportCard(const QVariantMap& card, const QString& alias, const QVariantMap& evidence) {
  const auto identifier = [](const QVariant& input) {
    const auto text = input.toString();
    return text.contains('/') || text.contains('\\') || text.contains('@') ? QString{} : text;
  };
  QVariantList profiles;
  QVariantList ports;
  for (const auto& entry : card["profiles"].toList()) {
    const auto profile = entry.toMap();
    profiles.append(QVariantMap{
        {"name", identifier(profile["name"])},
        {"available", profile["available"]},
        {"inputs", profile["inputs"]},
        {"outputs", profile["outputs"]},
    });
  }
  for (const auto& entry : card["ports"].toList()) {
    const auto port = entry.toMap();
    ports.append(QVariantMap{
        {"name", identifier(port["name"])},
        {"availability", port["availability"]},
    });
  }
  QVariantMap safe{
      {"card", alias},        {"model", identifier(card["model"])},
      {"bus", card["bus"]},   {"active", identifier(card["active"])},
      {"profiles", profiles}, {"ports", ports},
  };
  if (card["bus"] == "usb") {
    safe["vendorId"] = card["vendorId"];
    safe["productId"] = card["productId"];
  }
  if (card["id"] == evidence["cardId"]) {
    safe["softMixer"] = evidence["softMixer"];
    QVariantList switches;
    for (const auto& control : evidence["controls"].toList()) {
      if (control.toMap()["switch"].toBool()) {
        switches.append(control);
      }
    }
    safe["switches"] = switches;
  }
  return safe;
}
}  // namespace

QString AudioSession::preview(const QVariantList& cards, const QVariantList& devices,
                              const QVariantList& routes) const {
  QVariantList hardware;
  QVariantList endpoints;
  QVariantList links;
  QVariantList measurements;
  QHash<uint32_t, QString> aliases;
  for (const auto& item : cards) {
    const auto card = item.toMap();
    const auto alias = QString("card-%1").arg(hardware.size() + 1);
    aliases.insert(card["id"].toUInt(), alias);
    hardware.append(reportCard(card, alias, evidence_));
  }
  QHash<QString, QString> endpointAliases;
  for (const auto& item : devices) {
    const auto device = item.toMap();
    const auto alias = QString("endpoint-%1").arg(endpoints.size() + 1);
    endpointAliases.insert(device["deviceId"].toString() + (device["input"].toBool() ? "i" : "o"), alias);
    endpoints.append(QVariantMap{
        {"endpoint", alias},
        {"card", aliases.value(device["cardId"].toUInt())},
        {"input", device["input"].toBool()},
        {"volume", device["volume"]},
        {"muted", device["muted"]},
        {"default", device["isDefault"]},
        {"availability", device["availability"]},
    });
  }
  QHash<QString, QString> apps;
  for (const auto& item : routes) {
    const auto route = item.toMap();
    const auto key = route["applicationKey"].toString();
    if (!apps.contains(key)) {
      apps.insert(key, QString("app-%1").arg(apps.size() + 1));
    }
    const auto endpoint = route["endpoint"].toMap();
    const auto deviceKey = route["currentDevice"].toString() + (route["recording"].toBool() ? "i" : "o");
    links.append(QVariantMap{
        {"app", apps.value(key)},
        {"input", route["recording"]},
        {"endpoint", endpointAliases.value(deviceKey)},
        {"card", aliases.value(endpoint["cardId"].toUInt())},
        {"different", route["different"]},
    });
  }
  for (const auto& test : tests_) {
    auto safe = test.toMap();
    safe["card"] = aliases.value(safe.take("cardId").toUInt());
    measurements.append(safe);
  }
  return QString::fromUtf8(
      QJsonDocument::fromVariant(
          QVariantMap{{"cards", hardware}, {"endpoints", endpoints}, {"routes", links}, {"tests", measurements}})
          .toJson());
}

bool AudioSession::save(const QUrl& file, const QString& preview) {
  QSaveFile output(file.toLocalFile());
  const auto bytes = preview.toUtf8();
  return output.open(QIODevice::WriteOnly) && output.write(bytes) == bytes.size() && output.commit();
}

QVariantMap AudioSession::conflict(const QVariantMap& card, const QVariantMap& endpoint, const QVariantMap& evidence) {
  if (!evidence["logitech"].toBool() || card["id"] != endpoint["cardId"] || card["id"] != evidence["cardId"] ||
      endpoint["muted"].toBool() || !endpoint["selectable"].toBool()) {
    return {};
  }
  const bool input = endpoint["input"].toBool();
  const auto* const port = input ? "analog-input-mic" : "analog-output";
  if (endpoint["portName"] != port) {
    return {};
  }
  bool active = false;
  for (const auto& item : card["profiles"].toList()) {
    const auto profile = item.toMap();
    if (profile["name"] == card["active"]) {
      active = profile[input ? "inputs" : "outputs"].toUInt() > 0;
    }
  }
  if (!active) {
    return {};
  }
  const auto* const name = input ? "Mic Capture Switch" : "PCM Playback Switch";
  QVariantMap found;
  for (const auto& item : evidence["controls"].toList()) {
    const auto control = item.toMap();
    if (control["name"] != name) {
      continue;
    }
    if (!found.isEmpty() || !control["switch"].toBool() || control["index"].toUInt() != 0) {
      return {};
    }
    found = control;
  }
  const auto channels = found["channels"].toList();
  if (channels.isEmpty() || std::ranges::all_of(channels, [](const auto& value) { return value.toBool(); })) {
    return {};
  }
  return found;
}

bool recoverAudio(const QVariantMap& card, const QVariantMap& endpoint, const QVariantMap& control,
                  const QString& profile);

void AudioSession::recover(const QVariantMap& card, const QVariantMap& endpoint, const QString& profile) {
  if (recovery_ == "pending") {
    return;
  }
  const auto control = conflict(card, endpoint, evidence_);
  if (profile.isEmpty() && control.isEmpty()) {
    return;
  }
  recovery_ = "pending";
  emit recoveryChanged();
  QtConcurrent::run(recoverAudio, card, endpoint, control, profile).then(this, [this, card](bool success) {
    recovery_ = success ? "success" : "failed";
    emit recoveryChanged();
    if (card["id"] == evidence_["cardId"]) {
      inspect(card);
    }
  });
}
