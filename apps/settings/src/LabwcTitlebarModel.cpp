// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors
#include "LabwcTitlebarModel.h"

namespace {
const QStringList buttons{"icon", "menu", "shade", "iconify", "max", "close", "desk"};
}

LabwcTitlebarModel::LabwcTitlebarModel(QString executable) : client_(std::move(executable)) {
  connect(&client_, &AppearanceAdapterClient::completed, this, &LabwcTitlebarModel::receive);
  connect(&client_, &AppearanceAdapterClient::failed, this, &LabwcTitlebarModel::fail);
}

QString LabwcTitlebarModel::layout() const { return left_.join(',') + ":" + right_.join(','); }
void LabwcTitlebarModel::loadLayout(const QString& value) {
  left_ = value.section(':', 0, 0).split(',', Qt::SkipEmptyParts);
  right_ = value.section(':', 1).split(',', Qt::SkipEmptyParts);
}
QStringList LabwcTitlebarModel::available() const {
  auto result = buttons;
  for (const auto& buttonId : left_ + right_) {
    result.removeAll(buttonId);
  }
  return result;
}
void LabwcTitlebarModel::place(const QString& buttonId, bool onRight, int index) {
  if (!editable() || !buttons.contains(buttonId)) {
    return;
  }
  left_.removeAll(buttonId);
  right_.removeAll(buttonId);
  auto& side = onRight ? right_ : left_;
  side.insert(index < 0 ? side.size() : std::min<qsizetype>(index, side.size()), buttonId);
  emit changed();
}
void LabwcTitlebarModel::remove(const QString& buttonId) {
  if (editable() && (left_.removeOne(buttonId) || right_.removeOne(buttonId))) {
    emit changed();
  }
}
void LabwcTitlebarModel::refresh() {
  if (!loading_ && !dirty()) {
    discard();
  }
}
void LabwcTitlebarModel::discard() {
  if (loading_ || client_.busy()) {
    return;
  }
  loading_ = true;
  error_.clear();
  emit changed();
  client_.readTitlebar();
}
void LabwcTitlebarModel::save() {
  if (loading_ || !dirty()) {
    return;
  }
  if (client_.busy()) {
    emit saved(tr("Window titlebar is busy. Try saving again."));
    return;
  }
  loading_ = true;
  saving_ = true;
  error_.clear();
  emit changed();
  client_.writeTitlebar(path_, baseline_, layout());
}
void LabwcTitlebarModel::fail(const QString& message) {
  error_ = message;
  loading_ = false;
  const bool saving = std::exchange(saving_, false);
  if (!saving && !dirty()) {
    writable_ = false;
    baseline_.clear();
    path_.clear();
    loadLayout(":");
  }
  emit changed();
  if (saving) {
    emit saved(tr("Window titlebar: %1").arg(error_));
  }
}
void LabwcTitlebarModel::receive(const AppearanceAdapterResponse& response) {
  const auto value = response.titlebar.value("layout").toString();
  const auto path = response.titlebar.value("path").toString();
  const auto writable = response.titlebar.value("editable");
  const auto output = response.outputs.value(0);
  const auto conflict = output.status == "conflict";
  auto remaining = buttons;
  bool valid = value.count(':') == 1;
  for (const auto& side : value.split(':')) {
    if (side.isEmpty()) {
      continue;
    }
    for (const auto& buttonId : side.split(',')) {
      valid &= remaining.removeOne(buttonId);
    }
  }
  if (!valid || path.isEmpty() || !writable.isBool() || output.name != "labwc/titlebar" ||
      (output.status != "unchanged" && output.status != "applied" && !conflict) || (conflict && !saving_) ||
      (saving_ && !conflict && (value != layout() || path != path_))) {
    fail(tr("Invalid titlebar response from the appearance adapter."));
    return;
  }
  loading_ = false;
  const bool saving = std::exchange(saving_, false);
  if (conflict) {
    external_ = value;
    external_path_ = path;
    external_writable_ = writable.toBool();
    emit changed();
    emit saved(tr("Window titlebar changed externally"));
    return;
  }
  external_.clear();
  baseline_ = value;
  path_ = path;
  writable_ = writable.toBool();
  loadLayout(value);
  if (saving && response.result == "degraded") {
    error_ = tr("Window titlebar saved. Live reload is unavailable.");
  }
  emit changed();
  if (saving) {
    emit saved(error_.isEmpty() ? tr("Window titlebar saved") : error_);
  }
}
QVariantMap LabwcTitlebarModel::conflictRow() const {
  return {
      {"domain", "Window titlebar"},
      {"property", "layout"},
      {"label", tr("Button layout")},
      {"baseline", path_ + " " + baseline_},
      {"disk", external_path_ + " " + external_},
      {"pending", layout()},
  };
}
void LabwcTitlebarModel::resolve(bool keep) {
  if (!conflict()) {
    return;
  }
  path_ = external_path_;
  baseline_ = external_;
  writable_ = external_writable_;
  external_.clear();
  if (!keep) {
    loadLayout(baseline_);
  }
  emit changed();
}
