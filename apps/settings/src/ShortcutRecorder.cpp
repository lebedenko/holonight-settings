// SPDX-License-Identifier: GPL-3.0-or-later
#include "ShortcutRecorder.h"

#include <QGuiApplication>
#include <QWindow>

#include <array>
#include <holonight/config/shortcuts.h>
#include <xkbcommon/xkbcommon.h>
#ifdef HAVE_SHORTCUT_INHIBIT
#include "inhibit.h"

#include <QtGui/qguiapplication_platform.h>
#include <qpa/qplatformwindow_p.h>
#endif

ShortcutRecorder::~ShortcutRecorder() { stop(); }
void ShortcutRecorder::start() {
  stop();
  qGuiApp->installEventFilter(this);
#ifdef HAVE_SHORTCUT_INHIBIT
  auto* app = qGuiApp->nativeInterface<QNativeInterface::QWaylandApplication>();
  auto* window = QGuiApplication::focusWindow();
  if ((app == nullptr) || (window == nullptr) || (app->seat() == nullptr)) {
    return;
  }
  auto* native = window->nativeInterface<QNativeInterface::Private::QWaylandWindow>();
  if ((native == nullptr) || (native->surface() == nullptr)) {
    return;
  }
  using Manager = zwp_keyboard_shortcuts_inhibit_manager_v1;
  Manager* manager = nullptr;
  static constexpr wl_registry_listener listener{
      .global =
          [](void* data, wl_registry* registry, uint32_t globalId, const char* name, uint32_t) {
            if (!strcmp(name, zwp_keyboard_shortcuts_inhibit_manager_v1_interface.name)) {
              *static_cast<Manager**>(data) = static_cast<Manager*>(
                  wl_registry_bind(registry, globalId, &zwp_keyboard_shortcuts_inhibit_manager_v1_interface, 1));
            }
          },
      .global_remove = [](void*, wl_registry*, uint32_t) {},
  };
  auto* registry = wl_display_get_registry(app->display());
  wl_registry_add_listener(registry, &listener, &manager);
  wl_display_roundtrip(app->display());
  wl_registry_destroy(registry);
  if (manager != nullptr) {
    inhibitor_ = zwp_keyboard_shortcuts_inhibit_manager_v1_inhibit_shortcuts(manager, native->surface(), app->seat());
    zwp_keyboard_shortcuts_inhibit_manager_v1_destroy(manager);
  }
#endif
}
void ShortcutRecorder::stop() {
  if (qGuiApp) {
    qGuiApp->removeEventFilter(this);
  }
#ifdef HAVE_SHORTCUT_INHIBIT
  if (inhibitor_ != nullptr) {
    zwp_keyboard_shortcuts_inhibitor_v1_destroy(inhibitor_);
  }
  inhibitor_ = nullptr;
#endif
}
QString ShortcutRecorder::combination(const QKeyEvent& event) {
  QStringList parts;
  auto mods = event.modifiers();
  if (mods.testFlag(Qt::MetaModifier)) {
    parts << "Super";
  }
  if (mods.testFlag(Qt::ControlModifier)) {
    parts << "Ctrl";
  }
  if (mods.testFlag(Qt::AltModifier)) {
    parts << "Alt";
  }
  if (mods.testFlag(Qt::ShiftModifier)) {
    parts << "Shift";
  }
  if (event.type() == QEvent::KeyRelease) {
    return parts.join('+');
  }
  switch (event.key()) {
    case Qt::Key_Meta:
      parts << "Super";
      break;
    case Qt::Key_Control:
      parts << "Ctrl";
      break;
    case Qt::Key_Alt:
      parts << "Alt";
      break;
    case Qt::Key_Shift:
      parts << "Shift";
      break;
    default: {
      // Resolve the physical position at level zero, independent of the active group and Shift.
      static const auto keymap = [] {
        auto* ctx = xkb_context_new(XKB_CONTEXT_NO_ENVIRONMENT_NAMES);
        if (!ctx) {
          return std::shared_ptr<xkb_keymap>{};
        }
        const xkb_rule_names names{.rules = "evdev", .model = "pc105", .layout = "us", .variant = "", .options = ""};
        auto* map = xkb_keymap_new_from_names(ctx, &names, XKB_KEYMAP_COMPILE_NO_FLAGS);
        xkb_context_unref(ctx);
        return map ? std::shared_ptr<xkb_keymap>(map, xkb_keymap_unref) : std::shared_ptr<xkb_keymap>{};
      }();
      const xkb_keysym_t* syms = nullptr;
      auto sym = event.nativeVirtualKey();
      if (keymap && (event.nativeScanCode() != 0U) &&
          xkb_keymap_key_get_syms_by_level(keymap.get(), event.nativeScanCode(), 0, 0, &syms) == 1) {
        sym = *syms;
      }
      std::array<char, 128> key{};
      if ((sym != 0U) && xkb_keysym_get_name(sym, key.data(), key.size()) > 0) {
        parts << QString::fromLatin1(key.data());
      } else {
        parts << QKeySequence(event.key()).toString(QKeySequence::PortableText);
      }
      break;
    }
  }
  parts.removeDuplicates();
  return parts.join('+');
}
bool ShortcutRecorder::eventFilter(QObject* /*watched*/, QEvent* event) {
  if (event->type() == QEvent::WindowDeactivate) {
    stop();
    emit cancelled();
    return false;
  }
  if (event->type() == QEvent::ShortcutOverride) {
    event->accept();
    return true;
  }
  if (event->type() != QEvent::KeyPress && event->type() != QEvent::KeyRelease) {
    return false;
  }
  const auto& key = dynamic_cast<const QKeyEvent&>(*event);
  if (key.isAutoRepeat()) {
    return true;
  }
  if (key.key() == Qt::Key_Escape) {
    stop();
    emit cancelled();
    return true;
  }
  const auto text = combination(key);
  emit preview(text);
  auto combo = HoloNight::Config::normalizeShortcut(text.toStdString());
  if (combo && event->type() == QEvent::KeyPress) {
    stop();
    emit captured(QString::fromStdString(*combo.value));
  }
  return true;
}
