#include "AudioControllerQml.h"

#include <QTimer>

AudioControllerQml::AudioControllerQml(QObject* parent) : QObject(parent) {
  using HoloNight::System::AudioController;
  connect(&controller_, &AudioController::cardsChanged, this, &AudioControllerQml::cardsChanged);
  connect(&controller_, &AudioController::routesChanged, this, &AudioControllerQml::routesChanged);
  connect(&controller_, &AudioController::moveFailed, this, [this](auto type, auto id, auto target) {
    const auto key = QString::number(id) + (type == HoloNight::System::AudioStreamType::SourceOutput ? "i" : "o");
    if (pending_.contains(key) && pending_[key].toUInt() == target) finishMove(key, true);
  });
  connect(this, &AudioControllerQml::routesChanged, this, [this] {
    for (const auto& key : pending_.keys()) {
      bool found = false;
      for (const auto& item : routes()) {
        const auto route = item.toMap();
        if (route["streamId"].toString() + (route["recording"].toBool() ? "i" : "o") != key) continue;
        found = true;
        if (route["currentDevice"] == pending_[key]) finishMove(key, false);
        break;
      }
      if (!found) finishMove(key, true);
    }
  });
  for (auto* model : {controller_.outputs(), controller_.inputs()}) {
    connect(model, &QAbstractItemModel::dataChanged, this, &AudioControllerQml::devicesChanged);
    connect(model, &QAbstractItemModel::rowsInserted, this, &AudioControllerQml::devicesChanged);
    connect(model, &QAbstractItemModel::rowsRemoved, this, &AudioControllerQml::devicesChanged);
    connect(model, &QAbstractItemModel::modelReset, this, &AudioControllerQml::devicesChanged);
  }
  connect(&controller_, &HoloNight::System::AudioController::volumeChanged, this, &AudioControllerQml::volumeChanged);
  connect(&controller_, &HoloNight::System::AudioController::mutedChanged, this, &AudioControllerQml::mutedChanged);
  connect(&controller_, &HoloNight::System::AudioController::availableChanged, this,
          &AudioControllerQml::availableChanged);
}

QVariantList AudioControllerQml::devices() const {
  auto rows = controller_.outputs()->rows();
  for (const auto& value : controller_.inputs()->rows()) {
    auto row = value.toMap();
    row["input"] = true;
    rows.append(row);
  }
  return rows;
}

void AudioControllerQml::changeDevice(bool input, uint32_t id, int volume, bool mute) {
  if (volume < 0) {
    if (input)
      controller_.setInputDeviceMuted(id, mute);
    else
      controller_.setDeviceMuted(id, mute);
  } else if (input)
    controller_.setInputDeviceVolume(id, volume);
  else
    controller_.setDeviceVolume(id, volume);
}

void AudioControllerQml::changeStream(bool input, uint32_t id, int volume, bool mute) {
  if (volume < 0) {
    if (input)
      controller_.setRecordingMuted(id, mute);
    else
      controller_.setStreamMuted(id, mute);
  } else if (input)
    controller_.setRecordingVolume(id, volume);
  else
    controller_.setStreamVolume(id, volume);
}

void AudioControllerQml::move(bool input, uint32_t id, uint32_t target) {
  if (pending_.isEmpty()) failures_ = 0;
  for (const auto& item : routes()) {
    const auto route = item.toMap();
    if (route["recording"].toBool() != input || route["streamId"].toUInt() != id) continue;
    for (const auto& device : devices()) {
      const auto endpoint = device.toMap();
      if (endpoint["input"].toBool() == input && endpoint["deviceId"].toUInt() == target)
        return requestMove(route, endpoint);
    }
  }
  ++failures_;
  emit pendingChanged();
}

void AudioControllerQml::useDefaults(const QVariantList& streams) {
  if (pending_.isEmpty()) failures_ = 0;
  for (const auto& item : streams) {
    const auto route = item.toMap();
    const bool input = route["recording"].toBool();
    const auto target = (input ? controller_.inputs() : controller_.outputs())->defaultDevice();
    if (!routes().contains(item)) {
      ++failures_;
      continue;
    }
    requestMove(route, target);
  }
  emit pendingChanged();
}

void AudioControllerQml::requestMove(const QVariantMap& stream, const QVariantMap& target) {
  if (!target["selectable"].toBool() || !stream["movable"].toBool()) {
    ++failures_;
    emit pendingChanged();
    return;
  }
  if (stream["currentDevice"] == target["deviceId"]) return;
  const bool input = stream["recording"].toBool();
  const auto key = stream["streamId"].toString() + (input ? "i" : "o");
  if (pending_.contains(key)) return;
  const auto token = ++sequence_;
  requests_[key] = token;
  pending_[key] = target["deviceId"];
  emit pendingChanged();
  QTimer::singleShot(3500, this, [this, key, token] {
    if (requests_.value(key) == token) finishMove(key, true);
  });
  const auto id = stream["streamId"].toUInt();
  if (input)
    controller_.moveStreamToInput(id, target["deviceId"].toUInt());
  else
    controller_.moveStreamToOutput(id, target["deviceId"].toUInt());
}

void AudioControllerQml::finishMove(const QString& key, bool failed) {
  requests_.remove(key);
  pending_.remove(key);
  if (failed) ++failures_;
  emit pendingChanged();
}
