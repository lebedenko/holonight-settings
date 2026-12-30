#include "AudioSession.h"

#include <QFileInfo>
#include <QScopeGuard>

#include <algorithm>
#include <alsa/asoundlib.h>
#include <span>

namespace {
struct Request {
  QVariantMap card;
  QVariantMap endpoint;
  QVariantMap control;
  QString profile;
  bool done{};
  bool success{};
  bool verifying{};
  bool lowering{};
  snd_ctl_t* mixer{};

  static void completed(pa_context* context, int success, void* data) {
    auto* request = static_cast<Request*>(data);
    if (success == 0) {
      request->done = true;
      return;
    }
    request->verifying = true;
    request->query(context);
  }

  void query(pa_context* context) {
    auto* operation = pa_context_get_card_info_by_index(context, card["id"].toUInt(), checkCard, this);
    if (operation != nullptr) {
      pa_operation_unref(operation);
    } else {
      done = true;
    }
  }

  static void checkCard(pa_context* context, const pa_card_info* info, int eol, void* data) {
    auto* request = static_cast<Request*>(data);
    if (eol > 0) {
      return;
    }
    const auto& card = request->card;
    if ((info == nullptr) || (info->active_profile2 == nullptr) || info->name != card["name"].toByteArray() ||
        pa_proplist_gets(info->proplist, "object.serial") != card["serial"].toByteArray()) {
      request->done = true;
      return;
    }
    const auto active = QString::fromUtf8(info->active_profile2->name);
    if (!request->profile.isEmpty() && request->verifying) {
      request->success = active == request->profile;
      request->done = true;
      return;
    }
    if (active != card["active"]) {
      request->done = true;
      return;
    }
    pa_operation* operation = nullptr;
    if (!request->profile.isEmpty()) {
      const auto profiles = info->profiles2 != nullptr ? std::span(info->profiles2, info->n_profiles)
                                                       : std::span<pa_card_profile_info2*>{};
      for (const auto* profile : profiles) {
        if ((profile->available != 0) && request->profile == QString::fromUtf8(profile->name)) {
          operation = pa_context_set_card_profile_by_index(context, info->index, profile->name, completed, data);
          break;
        }
      }
    } else if (request->endpoint["input"].toBool()) {
      operation =
          pa_context_get_source_info_by_index(context, request->endpoint["deviceId"].toUInt(), checkInput, data);
    } else {
      operation = pa_context_get_sink_info_by_index(context, request->endpoint["deviceId"].toUInt(), checkOutput, data);
    }
    if (operation != nullptr) {
      pa_operation_unref(operation);
    } else {
      request->done = true;
    }
  }

  template <class Info>
  bool matches(const Info* info) const {
    return info != nullptr && info->card == card["id"].toUInt() && info->name == endpoint["name"].toByteArray() &&
           info->mute == 0 && info->active_port != nullptr && info->active_port->available != PA_PORT_AVAILABLE_NO &&
           info->active_port->name == endpoint["portName"].toByteArray();
  }

  static void checkInput(pa_context* /*context*/, const pa_source_info* info, int eol, void* data) {
    if (eol > 0) {
      return;
    }
    auto* request = static_cast<Request*>(data);
    request->success = request->matches(info) && request->restore();
    request->done = true;
  }

  static void checkOutput(pa_context* context, const pa_sink_info* info, int eol, void* data) {
    if (eol > 0) {
      return;
    }
    auto* request = static_cast<Request*>(data);
    if (!request->matches(info)) {
      request->done = true;
      return;
    }
    constexpr auto limit = PA_VOLUME_NORM * 15 / 100;
    if (pa_cvolume_max(&info->volume) <= limit) {
      request->success = request->restore();
      request->done = true;
    } else if (request->lowering) {
      request->done = true;
    } else {
      request->lowering = true;
      pa_cvolume volume;
      pa_cvolume_set(&volume, info->volume.channels, limit);
      auto* operation = pa_context_set_sink_volume_by_index(context, info->index, &volume, completed, data);
      if (operation != nullptr) {
        pa_operation_unref(operation);
      } else {
        request->done = true;
      }
    }
  }

  bool restore() {
    const auto path = QString("/sys/class/sound/card%1/device").arg(card["alsa"].toString());
    if (QFileInfo(path).canonicalFilePath() != card["identity"].toString()) {
      return false;
    }
    const auto name = control["name"].toByteArray();
    const auto channels = control["channels"].toList();
    snd_ctl_elem_info_t* info = nullptr;
    snd_ctl_elem_info_alloca(&info);
    snd_ctl_elem_info_set_interface(info, SND_CTL_ELEM_IFACE_MIXER);
    snd_ctl_elem_info_set_name(info, name.constData());
    if (snd_ctl_elem_info(mixer, info) < 0 || (snd_ctl_elem_info_is_writable(info) == 0) ||
        snd_ctl_elem_info_get_type(info) != SND_CTL_ELEM_TYPE_BOOLEAN ||
        snd_ctl_elem_info_get_count(info) != channels.size()) {
      return false;
    }
    snd_ctl_elem_value_t* value = nullptr;
    snd_ctl_elem_value_alloca(&value);
    snd_ctl_elem_value_set_numid(value, snd_ctl_elem_info_get_numid(info));
    if (snd_ctl_elem_read(mixer, value) < 0) {
      return false;
    }
    for (int i = 0; i < channels.size(); ++i) {
      if ((snd_ctl_elem_value_get_boolean(value, i) != 0) != channels[i].toBool()) {
        return false;
      }
      snd_ctl_elem_value_set_boolean(value, i, 1);
    }
    if (snd_ctl_elem_write(mixer, value) < 0 || snd_ctl_elem_read(mixer, value) < 0) {
      return false;
    }
    for (int i = 0; i < channels.size(); ++i) {
      if (snd_ctl_elem_value_get_boolean(value, i) == 0) {
        return false;
      }
    }
    return true;
  }

  bool run() {
    if (card["serial"].toString().isEmpty() || card["name"].toString().isEmpty()) {
      return false;
    }
    if (profile.isEmpty()) {
      const auto inspection = inspectAudioCard(card);
      if (!inspection["logitech"].toBool() || !inspection["controls"].toList().contains(control)) {
        return false;
      }
      card["identity"] = inspection["identity"];
      const auto address = "hw:" + card["alsa"].toByteArray();
      if (snd_ctl_open(&mixer, address.constData(), SND_CTL_NONBLOCK) < 0) {
        return false;
      }
    }
    const auto close = qScopeGuard([&] {
      if (mixer != nullptr) {
        snd_ctl_close(mixer);
      }
    });
    auto* loop = pa_mainloop_new();
    if (loop == nullptr) {
      return false;
    }
    const auto freeLoop = qScopeGuard([&] { pa_mainloop_free(loop); });
    auto* context = pa_context_new(pa_mainloop_get_api(loop), "HoloNight Audio recovery");
    if (context == nullptr) {
      return false;
    }
    const auto disconnect = qScopeGuard([&] {
      pa_context_disconnect(context);
      pa_context_unref(context);
    });
    if (pa_context_connect(context, nullptr, PA_CONTEXT_NOAUTOSPAWN, nullptr) < 0) {
      return false;
    }
    QElapsedTimer elapsed;
    elapsed.start();
    bool started = false;
    while (!done && elapsed.elapsed() < 3000) {
      if (pa_mainloop_prepare(loop, 50) < 0 || pa_mainloop_poll(loop) < 0 || pa_mainloop_dispatch(loop) < 0) {
        break;
      }
      const auto state = pa_context_get_state(context);
      if (!PA_CONTEXT_IS_GOOD(state)) {
        break;
      }
      if (!started && state == PA_CONTEXT_READY) {
        started = true;
        query(context);
      }
    }
    return success;
  }
};
}  // namespace

bool recoverAudio(const QVariantMap& card, const QVariantMap& endpoint, const QVariantMap& control,
                  const QString& profile) {
  Request request{.card = card, .endpoint = endpoint, .control = control, .profile = profile};
  return request.run();
}
