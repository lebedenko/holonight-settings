// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
#include "WallpaperController.h"

#include <QDateTime>
#include <QFileInfo>
#include <QGuiApplication>
#include <QImageReader>
#include <QScreen>

#include <holonight_shell_config/config_path.h>
#include <holonight_shell_config/config_schema.h>

namespace Config = HoloNight::Config;
namespace {
const Config::KeyPath kImages{"background", "images"};
const Config::KeyPath kMonitorImages{"background", "monitor_images"};
QString diagnostics(const std::vector<Config::Diagnostic>& notes) {
  QStringList lines;
  for (const auto& note : notes) {
    lines << QString::fromStdString(note.message);
  }
  return lines.join('\n');
}
QUrl imageSource(const QString& path) {
  if (path.isEmpty()) {
    return {};
  }
  return {QStringLiteral("image://wallpaper/") + QString::fromLatin1(QUrl::toPercentEncoding(path)) +
          QStringLiteral("?%1").arg(QFileInfo(path).lastModified().toMSecsSinceEpoch())};
}
}  // namespace
WallpaperController::WallpaperController(QObject* parent, const QString& path)
    : QObject(parent), watcher_(path.isEmpty() ? HoloNight::ShellConfig::resolveProductConfigPath() : path) {
  connect(&watcher_, &Holonight::DocumentWatcher::documentChanged, this, &WallpaperController::reload);
  connect(qGuiApp, &QGuiApplication::screenAdded, this, [this] { updateDisplays(); });
  connect(qGuiApp, &QGuiApplication::screenRemoved, this, [this] { updateDisplays(); });
  connect(qGuiApp, &QGuiApplication::primaryScreenChanged, this, [this] { updateDisplays(); });
  updateDisplays();
  reload();
}
Config::Value WallpaperController::encodeImages(const QStringList& images) {
  QStringList quoted;
  for (const auto& image : images) {
    quoted << HoloNight::ShellConfig::tomlQuote(image);
  }
  return Config::AggregateValue{('[' + quoted.join(QStringLiteral(", ")) + ']').toStdString()};
}
void WallpaperController::updateDisplays() {
  QStringList connectors;
  for (auto* screen : QGuiApplication::screens()) {
    connectors << screen->name();
  }
  auto* primary = QGuiApplication::primaryScreen();
  setDisplays(connectors, (primary != nullptr) ? primary->name() : QString{});
}
void WallpaperController::setDisplays(const QStringList& connectors, const QString& primary) {
  const bool selected = target_ >= 0;
  const auto previous = displays_.value(target_);
  displays_ = connectors;
  if (!displays_initialized_ || selected) {
    target_ = static_cast<int>(displays_.indexOf(displays_initialized_ ? previous : primary));
  }
  displays_initialized_ = true;
  emit stateChanged();
}
WallpaperController::Background WallpaperController::pending() const {
  if (all_displays_) {
    return shared_path_.isEmpty() ? baseline_ : Background{.images = {shared_path_}};
  }
  auto result = baseline_;
  if (result.monitor_images.isEmpty()) {
    result.monitor_images = captured_;
  }
  for (const auto& [connector, path] : edits_.asKeyValueRange()) {
    if (connector.isEmpty()) {
      // A single unnamed Qt screen has only a positional identity.
      if (result.images.isEmpty()) {
        result.images.append(path);
      } else {
        result.images[0] = path;
      }
    } else {
      result.monitor_images.insert(connector, path);
    }
  }
  return result;
}
QStringList WallpaperController::selections() const {
  if (all_displays_) {
    return {shared_path_};
  }
  return edits_.values();
}
QString WallpaperController::selectedPath() const {
  return target_ < 0 ? QString{} : pending().resolveImage(displays_.at(target_), target_);
}
QString WallpaperController::currentPath() const {
  return target_ < 0 ? QString{} : applied_.resolveImage(displays_.at(target_), target_);
}
QUrl WallpaperController::selectedImage() const { return imageSource(selectedPath()); }
QUrl WallpaperController::currentImage() const { return imageSource(currentPath()); }
bool WallpaperController::conflict() const { return baseline_ != applied_ && pending() != applied_; }
bool WallpaperController::canApply() const {
  if (!valid_ || target_ < 0 || pending() == applied_ || conflict()) {
    return false;
  }
  const auto paths = selections();
  if (paths.isEmpty()) {
    return false;
  }
  return std::ranges::all_of(paths, [this](const QString& image) {
    return !image.isEmpty() && image != invalid_image_ && QImageReader(image).canRead();
  });
}
void WallpaperController::setTarget(int target) {
  target_ = target >= 0 && target < displays_.size() ? target : -1;
  emit stateChanged();
}
void WallpaperController::setAllDisplays(bool value) {
  if (value == all_displays_) {
    return;
  }
  shared_path_ = value ? selectedPath() : QString{};
  all_displays_ = value;
  emit stateChanged();
}
void WallpaperController::select(const QString& path) {
  if (target_ < 0) {
    return;
  }
  invalid_image_.clear();
  if (all_displays_) {
    shared_path_ = path;
  } else {
    const auto& connector = displays_.at(target_);
    if (connector.isEmpty() && (displays_.size() != 1 || !baseline_.monitor_images.isEmpty())) {
      return;
    }
    if (baseline_.monitor_images.isEmpty() && edits_.isEmpty()) {
      for (int i = 0; i < displays_.size(); ++i) {
        const auto& name = displays_.at(i);
        if (!name.isEmpty()) {
          captured_.insert(name, baseline_.resolveImage(name, i));
        }
      }
    }
    edits_.insert(connector, path);
  }
  error_ = QImageReader(path).canRead() ? QString{} : tr("The selected image cannot be read.");
  emit stateChanged();
}
void WallpaperController::reopen(const QString& connector) {
  reload();
  if (!connector.isEmpty()) {
    setTarget(static_cast<int>(displays_.indexOf(connector)));
  }
}
void WallpaperController::clearPending() {
  baseline_ = applied_;
  edits_.clear();
  captured_.clear();
  shared_path_.clear();
  invalid_image_.clear();
}
void WallpaperController::discard() {
  clearPending();
  error_.clear();
  emit stateChanged();
}
void WallpaperController::reload() {
  const auto loaded = watcher_.read();
  watcher_.refresh();
  valid_ = false;
  if (!loaded) {
    error_ = diagnostics(loaded.diagnostics);
    emit stateChanged();
    return;
  }
  const auto decoded = HoloNight::ShellConfig::decodeDocument(*loaded.value);
  if (!decoded) {
    error_ = diagnostics(decoded.diagnostics);
    emit stateChanged();
    return;
  }
  const bool clean = pending() == applied_;
  snapshot_ = *loaded.value;
  applied_ = decoded.value->background;
  if (clean || pending() == applied_) {
    clearPending();
  }
  valid_ = true;
  error_.clear();
  emit stateChanged();
}
void WallpaperController::resolve(bool keepPending) {
  reload();
  if (!valid_) {
    return;
  }
  if (!keepPending) {
    clearPending();
  } else {
    baseline_ = applied_;
  }
  emit stateChanged();
}
bool WallpaperController::apply() {
  reload();
  if (!canApply()) {
    return false;
  }
  for (const auto& image : selections()) {
    QImageReader reader(image);
    const auto format = reader.format().toLower();
    if (reader.size().isValid()) {
      reader.setScaledSize(reader.size().scaled(QSize(256, 256), Qt::KeepAspectRatio));
    }
    if (reader.supportsAnimation() || format == "svg" || format == "svgz" || reader.read().isNull()) {
      invalid_image_ = image;
      error_ = tr("Cannot apply unreadable wallpaper: %1").arg(image);
      emit stateChanged();
      return false;
    }
  }
  const auto next = pending();
  const auto images = snapshot_.value(kImages);
  const auto named = snapshot_.value(kMonitorImages);
  // Include unchanged fields as conflict guards, preserving sparse keys and original path spelling.
  const Config::EditBatch changes{
      {
          .key = kImages,
          .baseline = images,
          .pending = next.images == applied_.images ? images : encodeImages(next.images),
      },
      {
          .key = kMonitorImages,
          .baseline = named,
          .pending = next.monitor_images == applied_.monitor_images
                         ? named
                         : Config::Value{Config::AggregateValue{next.monitorImagesToml().toStdString()}},
      },
  };
  const auto saved = Config::saveDocument(watcher_.path().toStdString(), changes,
                                          HoloNight::ShellConfig::documentSchema(), Config::ArrayComments::Keep);
  if (saved.status != Config::SaveStatus::Success) {
    error_ = diagnostics(saved.diagnostics);
    if (error_.isEmpty()) {
      error_ = tr("Could not save wallpaper configuration.");
    }
    emit stateChanged();
    return false;
  }
  applied_ = next;
  clearPending();
  reload();
  return true;
}
