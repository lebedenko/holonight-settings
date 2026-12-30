#include "AudioSession.h"

#include <QFile>
#include <QFileInfo>
#include <QScopeGuard>

#include <alsa/asoundlib.h>
#include <pipewire/pipewire.h>

namespace {
QString readId(const QString& file) {
  QFile input(file);
  return input.open(QIODevice::ReadOnly) ? QString::fromLatin1(input.readLine()).trimmed() : QString{};
}

bool matchesUsb(const QVariantMap& card, int index) {
  const auto path = QString("/sys/class/sound/card%1/device/../").arg(index);
  const auto vendor = readId(path + "idVendor");
  const auto product = readId(path + "idProduct");
  const auto location = card["location"].toString();
  const auto address = location.section("-usb-", 1);
  const auto device = QFileInfo(path).canonicalFilePath();
  return !vendor.isEmpty() && !product.isEmpty() && card["vendorId"].toString().toLower().endsWith(vendor) &&
         card["productId"].toString().toLower().endsWith(product) && !address.isEmpty() &&
         device.endsWith("-" + address.section(':', 1, 1));
}

struct DeviceReader {
  QByteArray serial;
  QByteArray name;
  QByteArray alsa;
  pw_registry* registry{};
  pw_device* device{};
  spa_hook registry_hook{};
  spa_hook device_hook{};
  QString soft_mixer;
  bool complete{};

  static void info(void* data, const pw_device_info* info) {
    auto* reader = static_cast<DeviceReader*>(data);
    if (info->props == nullptr) {
      return;
    }
    if (reader->alsa != spa_dict_lookup(info->props, "api.alsa.card")) {
      return;
    }
    reader->soft_mixer = QString::fromUtf8(spa_dict_lookup(info->props, "api.alsa.soft-mixer"));
    reader->complete = true;
  }

  static void global(void* data, uint32_t objectId, uint32_t /*permissions*/, const char* type, uint32_t /*version*/,
                     const spa_dict* props) {
    auto* reader = static_cast<DeviceReader*>(data);
    if ((props == nullptr) || (reader->device != nullptr) || (strcmp(type, PW_TYPE_INTERFACE_Device) != 0) ||
        reader->serial != spa_dict_lookup(props, PW_KEY_OBJECT_SERIAL) ||
        reader->name != spa_dict_lookup(props, PW_KEY_DEVICE_NAME)) {
      return;
    }
    reader->device = static_cast<pw_device*>(pw_registry_bind(reader->registry, objectId, type, PW_VERSION_DEVICE, 0));
    if (reader->device == nullptr) {
      return;
    }
    static const pw_device_events events{.version = PW_VERSION_DEVICE_EVENTS, .info = info};
    pw_device_add_listener(reader->device, &reader->device_hook, &events, reader);
  }
};

QString mixerProperty(const QVariantMap& card, bool& matched) {
  DeviceReader reader{
      .serial = card["serial"].toByteArray(),
      .name = card["name"].toByteArray(),
      .alsa = card["alsa"].toByteArray(),
  };
  if (reader.serial.isEmpty() || reader.name.isEmpty()) {
    return {};
  }
  static const bool initialized = [] {
    pw_init(nullptr, nullptr);
    return true;
  }();
  Q_UNUSED(initialized)
  auto* loop = pw_main_loop_new(nullptr);
  if (loop == nullptr) {
    return {};
  }
  const auto loopCleanup = qScopeGuard([&] { pw_main_loop_destroy(loop); });
  auto* context = pw_context_new(pw_main_loop_get_loop(loop), nullptr, 0);
  if (context == nullptr) {
    return {};
  }
  const auto contextCleanup = qScopeGuard([&] { pw_context_destroy(context); });
  auto* core = pw_context_connect(context, nullptr, 0);
  if (core == nullptr) {
    return {};
  }
  const auto coreCleanup = qScopeGuard([&] { pw_core_disconnect(core); });
  reader.registry = pw_core_get_registry(core, PW_VERSION_REGISTRY, 0);
  if (reader.registry == nullptr) {
    return {};
  }
  const auto registryCleanup = qScopeGuard([&] {
    // PipeWire exposes these proxies through distinct opaque interface types.
    if (reader.device != nullptr) {
      pw_proxy_destroy(static_cast<pw_proxy*>(static_cast<void*>(reader.device)));
    }
    pw_proxy_destroy(static_cast<pw_proxy*>(static_cast<void*>(reader.registry)));
  });
  static const pw_registry_events events{.version = PW_VERSION_REGISTRY_EVENTS, .global = DeviceReader::global};
  pw_registry_add_listener(reader.registry, &reader.registry_hook, &events, &reader);
  auto* eventLoop = pw_main_loop_get_loop(loop);
  pw_loop_enter(eventLoop);
  QElapsedTimer timeout;
  timeout.start();
  while (!reader.complete && timeout.elapsed() < 800 && pw_loop_iterate(eventLoop, 50) >= 0) {
  }
  pw_loop_leave(eventLoop);
  matched = reader.complete;
  return reader.soft_mixer;
}

QVariantList readControls(snd_ctl_t* ctl) {
  snd_ctl_elem_list_t* list = nullptr;
  snd_ctl_elem_list_alloca(&list);
  if (snd_ctl_elem_list(ctl, list) < 0 || snd_ctl_elem_list_alloc_space(list, snd_ctl_elem_list_get_count(list)) < 0) {
    return {};
  }
  const auto cleanup = qScopeGuard([&] { snd_ctl_elem_list_free_space(list); });
  if (snd_ctl_elem_list(ctl, list) < 0) {
    return {};
  }
  snd_ctl_elem_info_t* info = nullptr;
  snd_ctl_elem_info_alloca(&info);
  snd_ctl_elem_value_t* value = nullptr;
  snd_ctl_elem_value_alloca(&value);
  snd_ctl_elem_id_t* elementId = nullptr;
  snd_ctl_elem_id_alloca(&elementId);
  QVariantList controls;
  for (unsigned i = 0; i < snd_ctl_elem_list_get_used(list); ++i) {
    snd_ctl_elem_list_get_id(list, i, elementId);
    if (snd_ctl_elem_id_get_interface(elementId) != SND_CTL_ELEM_IFACE_MIXER) {
      continue;
    }
    snd_ctl_elem_info_set_id(info, elementId);
    if (snd_ctl_elem_info(ctl, info) < 0) {
      continue;
    }
    const auto type = snd_ctl_elem_info_get_type(info);
    if (type != SND_CTL_ELEM_TYPE_BOOLEAN && type != SND_CTL_ELEM_TYPE_INTEGER) {
      continue;
    }
    snd_ctl_elem_value_set_id(value, elementId);
    QVariantList channels;
    if ((snd_ctl_elem_info_is_readable(info) != 0) && snd_ctl_elem_read(ctl, value) >= 0) {
      for (unsigned channel = 0; channel < snd_ctl_elem_info_get_count(info); ++channel) {
        if (type == SND_CTL_ELEM_TYPE_BOOLEAN) {
          channels.append(snd_ctl_elem_value_get_boolean(value, channel) != 0);
        } else {
          channels.append(static_cast<qlonglong>(snd_ctl_elem_value_get_integer(value, channel)));
        }
      }
    }
    controls.append(QVariantMap{
        {"name", QString::fromUtf8(snd_ctl_elem_id_get_name(elementId))},
        {"index", snd_ctl_elem_id_get_index(elementId)},
        {"switch", type == SND_CTL_ELEM_TYPE_BOOLEAN},
        {"channels", channels},
    });
  }
  return controls;
}
}  // namespace

QVariantMap inspectAudioCard(const QVariantMap& card) {
  bool matched = false;
  QVariantMap result{{"softMixer", mixerProperty(card, matched)}};
  if (!matched) {
    return result;
  }
  bool validIndex = false;
  const int index = card["alsa"].toString().toInt(&validIndex);
  if (!validIndex || index < 0) {
    return result;
  }
  const bool usb = card["bus"] == "usb";
  if (usb && !matchesUsb(card, index)) {
    return result;
  }
  const auto path = QString("/sys/class/sound/card%1/device").arg(index);
  const auto identity = QFileInfo(path).canonicalFilePath();
  if (identity.isEmpty()) {
    return result;
  }
  snd_ctl_t* ctl = nullptr;
  if (snd_ctl_open(&ctl, QString("hw:%1").arg(index).toUtf8().constData(), SND_CTL_READONLY | SND_CTL_NONBLOCK) < 0) {
    return result;
  }
  const auto cleanup = qScopeGuard([&] { snd_ctl_close(ctl); });
  const auto controls = readControls(ctl);
  if (identity != QFileInfo(path).canonicalFilePath() || (usb && !matchesUsb(card, index))) {
    return result;
  }
  result["controls"] = controls;
  result["identity"] = identity;
  result["logitech"] = usb && card["vendorId"].toString().endsWith("046d", Qt::CaseInsensitive) &&
                       card["productId"].toString().endsWith("0af7", Qt::CaseInsensitive);
  return result;
}
