// SPDX-License-Identifier: GPL-3.0-or-later
#include "DisplayArrangementModel.h"

#include <QSet>

#include <algorithm>
#include <cmath>
#include <tuple>

DisplayArrangementModel::DisplayArrangementModel(QObject* parent)
    : DisplayArrangementModel(OutputArrangement::create(nullptr), parent) {
  if (api_ != nullptr) {
    api_->setParent(this);
  }
}

DisplayArrangementModel::DisplayArrangementModel(OutputArrangement* api, QObject* parent) : QObject(parent), api_(api) {
  if (api_ == nullptr) {
    return;
  }
  connect(api_, &OutputArrangement::changed, this, &DisplayArrangementModel::refresh);
  connect(api_, &OutputArrangement::result, this, &DisplayArrangementModel::result);
  connect(&timer_, &QTimer::timeout, this, [this] {
    if (seconds_ > 0) {
      --seconds_;
    }
    emit changed();
  });
  refresh();
}

void DisplayArrangementModel::refresh() {
  const auto snapshot = api_->snapshot();
  supportsEnablement_ = snapshot.supportsEnablement;
  configurable_ = snapshot.supportsConfiguration;
  generation_ = snapshot.generation;
  busy_ = snapshot.busy;
  if (!available()) {
    previewing_ = pending_ = false;
    timer_.stop();
  }
  if (!previewing_) {
    if (dirty()) {
      notice_ = tr("Displays changed. Your previous edits were discarded.");
    }
    const auto old = draft_.value(selected_);
    committed_ = draft_ = snapshot.outputs;
    selected_ = 0;
    for (int i = 0; i < draft_.size(); ++i) {
      const auto& output = draft_.at(i);
      if ((!old.identity.isEmpty() && output.identity == old.identity) || output.connector == old.connector) {
        selected_ = i;
        if (!old.identity.isEmpty() && output.identity == old.identity) {
          break;
        }
      }
    }
    emit snapshotReplaced();
  }
  emit changed();
}

void DisplayArrangementModel::result(OutputArrangement::Result status) {
  using Result = OutputArrangement::Result;
  pending_ = false;
  if (status == Result::Rejected) {
    notice_ = tr("The compositor declined this change. Check your displays and try again.");
  } else if (status == Result::Previewing) {
    previewing_ = true;
    seconds_ = 15;
    timer_.start(1000);
  } else {
    timer_.stop();
    previewing_ = false;
    draft_ = committed_;
    if (status == Result::HardwareFailed) {
      notice_ = tr("The display could not apply this configuration. Try a different mode or scale.");
    } else if (status == Result::Degraded) {
      notice_ = tr("Could not restore all displays. Check the recovered modes and arrangement.");
    } else if (status == Result::SaveFailed) {
      notice_ = tr("Could not save the arrangement. Changes reverted.");
    } else if (status == Result::Cancelled) {
      notice_ = tr("Preview expired or displays changed. Changes reverted.");
    } else {
      notice_.clear();
    }
  }
  emit changed();
}

QVariantList DisplayArrangementModel::monitors() const {
  QVariantList items;
  for (const auto& output : draft_) {
    items.append(QVariantMap{
        {"name", output.connector},
        {"description", output.description},
        {"rect", output.geometry},
        {"enabled", output.enabled},
    });
  }
  return items;
}

QRect DisplayArrangementModel::bounds() const {
  QRect box;
  for (const auto& output : draft_) {
    if (output.enabled) {
      box |= output.geometry;
    }
  }
  return box;
}

namespace {
qsizetype reachableCount(QList<int> queue, const QList<QList<int>>& neighbors) {
  QSet<int> reached;
  while (!queue.empty()) {
    const int index = queue.takeLast();
    if (reached.contains(index)) {
      continue;
    }
    reached.insert(index);
    queue.append(neighbors.at(index));
  }
  return reached.size();
}
}  // namespace
QString DisplayArrangementModel::validation() const {
  const auto active = activeCount();
  if ((active == 0) && !draft_.empty()) {
    return tr("Keep at least one display enabled.");
  }
  QList<int> queue;
  QList<QList<int>> neighbors(draft_.size());
  for (int i = 0; i < draft_.size(); ++i) {
    if (!draft_.at(i).enabled) {
      continue;
    }
    if (queue.empty()) {
      queue.append(i);
    }
    const auto first = draft_.at(i).geometry;
    if (first.isEmpty() || qAbs(static_cast<qint64>(first.x())) > 1000000 ||
        qAbs(static_cast<qint64>(first.y())) > 1000000) {
      return tr("Move displays closer to the desktop origin or reset the arrangement.");
    }
    for (int j = 0; j < i; ++j) {
      if (!draft_.at(j).enabled) {
        continue;
      }
      const auto second = draft_.at(j).geometry;
      if (first.intersects(second)) {
        return tr("Displays must not overlap.");
      }
      if (first.adjusted(-1, 0, 1, 0).intersects(second) || first.adjusted(0, -1, 0, 1).intersects(second)) {
        neighbors[i].append(j);
        neighbors[j].append(i);
      }
    }
  }
  return reachableCount(std::move(queue), neighbors) == active ? QString{}
                                                               : tr("Join all displays along shared edges.");
}

QString DisplayArrangementModel::message() const {
  if (!notice_.isEmpty()) {
    return notice_;
  }
  if (busy_ && !previewing_) {
    return tr("Another display preview is active.");
  }
  return validation();
}

void DisplayArrangementModel::move(int index, QPoint position, int tolerance) {
  if (!editable() || index < 0 || index >= draft_.size() || !draft_.at(index).enabled) {
    return;
  }
  notice_.clear();
  const auto size = draft_.at(index).geometry.size();
  auto snap = [&](int value, int length, bool horizontal) {
    int best = value;
    int distance = tolerance + 1;
    for (int i = 0; i < draft_.size(); ++i) {
      if (i == index || !draft_.at(i).enabled) {
        continue;
      }
      const auto rect = draft_.at(i).geometry;
      const int start = horizontal ? rect.x() : rect.y();
      const int span = horizontal ? rect.width() : rect.height();
      for (int candidate :
           {start - length, start, start + ((span - length) / 2), start + span - length, start + span}) {
        if (qAbs(candidate - value) < distance) {
          distance = qAbs(candidate - value);
          best = candidate;
        }
      }
    }
    return best;
  };
  draft_[index].geometry.moveTo(snap(position.x(), size.width(), true), snap(position.y(), size.height(), false));
  emit changed();
}

void DisplayArrangementModel::step(int index, int deltaX, int deltaY) {
  if (index < 0 || index >= draft_.size()) {
    return;
  }
  move(index, draft_.at(index).geometry.topLeft() + QPoint(deltaX, deltaY) * 64, 32);
}

void DisplayArrangementModel::reset() {
  if (!editable()) {
    return;
  }
  notice_.clear();
  int offsetX = 0;
  for (auto& output : draft_) {
    if (!output.enabled) {
      continue;
    }
    output.geometry.moveTo(offsetX, 0);
    offsetX += output.geometry.width();
  }
  emit changed();
}

void DisplayArrangementModel::cancel() {
  if (!editable()) {
    return;
  }
  notice_.clear();
  draft_ = committed_;
  emit changed();
}

void DisplayArrangementModel::apply() {
  if (!canApply()) {
    return;
  }

  pending_ = true;
  notice_.clear();
  emit changed();
  if (configurable_) {
    QList<OutputConfiguration> outputs;
    for (int i = 0; i < draft_.size(); ++i) {
      const auto& output = draft_.at(i);
      const auto& original = committed_.at(i);
      outputs.append({
          .position = output.geometry.topLeft(),
          .modeId = output.currentMode.id,
          .scale120 = output.scale == original.scale ? 0 : qRound(output.scale * 120),
          .enabled = output.enabled,
      });
    }
    api_->previewConfiguration(generation_, outputs);
  } else {
    QList<QPoint> positions;
    for (const auto& output : draft_) {
      positions.append(output.geometry.topLeft());
    }
    api_->preview(generation_, positions);
  }
}

void DisplayArrangementModel::finish(bool keep) {
  if (!previewing_ || pending_) {
    return;
  }
  pending_ = true;
  emit changed();
  if (keep) {
    api_->confirm(generation_);
  } else {
    api_->revert(generation_);
  }
}

void DisplayArrangementModel::select(int index) {
  if (!editable() || index < 0 || index >= draft_.size() || index == selected_) {
    return;
  }
  selected_ = index;
  emit changed();
}

void DisplayArrangementModel::appendRate(const DisplayMode& mode, const DisplayMode& current, QVariantList& rates,
                                         int& rate) {
  const int lastRate = mode.refreshMilliHz;
  const bool active = lastRate == current.refreshMilliHz;
  if (active) {
    rate = static_cast<int>(rates.size());
  }
  auto label = (lastRate != 0) ? tr("%1 Hz").arg(QString::number(lastRate / 1000., 'f', 3)) : tr("Automatic");
  if (active && (current.id == 0U)) {
    label += tr(" (custom)");
  }
  rates.append(QVariantMap{{"label", label}, {"id", active ? current.id : mode.id}});
}

QVariantMap DisplayArrangementModel::configuration() const {
  if (!configurable_ || draft_.isEmpty()) {
    return {};
  }
  const auto& output = draft_.at(selected_);
  const auto& current = output.currentMode;
  auto modes = output.modes;
  if (current.id == 0U) {
    modes.append(current);
  }
  std::ranges::stable_sort(modes, [](const DisplayMode& first, const DisplayMode& second) {
    auto key = [](const DisplayMode& mode) {
      return std::tuple{static_cast<qint64>(mode.pixels.width()) * mode.pixels.height(), mode.pixels.width(),
                        mode.refreshMilliHz};
    };
    return key(first) > key(second);
  });

  QVariantList resolutions;
  QVariantList rates;
  int resolution = 0;
  int rate = 0;
  for (qsizetype i = 0; i < modes.size();) {
    const auto size = modes.at(i).pixels;
    const DisplayMode* best = &modes.at(i);
    bool preferred = false;
    int lastRate = -1;
    while (i < modes.size() && modes.at(i).pixels == size) {
      const auto& mode = modes.at(i++);
      preferred |= mode.preferred;
      if ((mode.preferred && !best->preferred && best->refreshMilliHz != current.refreshMilliHz) ||
          mode.refreshMilliHz == current.refreshMilliHz) {
        best = &mode;
      }
      if (size != current.pixels || lastRate == mode.refreshMilliHz) {
        continue;
      }
      lastRate = mode.refreshMilliHz;
      appendRate(mode, current, rates, rate);
    }
    auto label = tr("%1 × %2").arg(size.width()).arg(size.height());
    if (preferred) {
      label += tr(" (preferred)");
    }
    if (size == current.pixels) {
      resolution = static_cast<int>(resolutions.size());
    }
    resolutions.append(QVariantMap{{"label", label}, {"id", size == current.pixels ? current.id : best->id}});
  }
  return {
      {"canToggle", !output.enabled || activeCount() > 1},
      {"resolutions", resolutions},
      {"resolution", resolution},
      {"rates", rates},
      {"rate", rate},
      {"percentage", qRound(output.scale * 10000) / 100.},
  };
}

qsizetype DisplayArrangementModel::activeCount() const {
  return std::ranges::count(draft_, true, &DesktopOutput::enabled);
}

void DisplayArrangementModel::setEnabled(int index, bool enabled) {
  if (!editable() || !supportsEnablement_ || index < 0 || index >= draft_.size() ||
      draft_.at(index).enabled == enabled || (!enabled && activeCount() <= 1)) {
    return;
  }

  notice_.clear();
  selected_ = index;
  auto& output = draft_[index];
  output.enabled = enabled;
  if (enabled && !validation().isEmpty()) {
    // Align with a rightmost active screen so there is a shared edge even in a stack.
    const DesktopOutput* right = nullptr;
    for (const auto& other : std::as_const(draft_)) {
      if (!other.enabled || &other == &output) {
        continue;
      }
      if ((right == nullptr) || other.geometry.right() > right->geometry.right()) {
        right = &other;
      }
    }
    if (right != nullptr) {
      output.geometry.moveTo(right->geometry.right() + 1, right->geometry.y());
    }
  }
  if (!validation().isEmpty()) {
    reset();
    return;
  }
  emit changed();
}

void DisplayArrangementModel::setMode(quint32 modeId) {
  if (!editable() || !configurable_ || draft_.isEmpty() || !draft_.at(selected_).enabled) {
    return;
  }
  auto& output = draft_[selected_];
  for (const auto& mode : std::as_const(output.modes)) {
    if (mode.id == modeId) {
      output.currentMode = mode;
      resizeSelected();
      return;
    }
  }
}

void DisplayArrangementModel::setScale(double percentage) {
  if (!editable() || !configurable_ || draft_.isEmpty() || !draft_.at(selected_).enabled ||
      !std::isfinite(percentage)) {
    return;
  }
  if (percentage < 100 || percentage > 300) {
    notice_ = tr("Enter a scale between 100% and 300%.");
    emit changed();
    return;
  }
  draft_[selected_].scale = static_cast<float>(qRound(percentage * 120 / 100)) / 120.F;
  resizeSelected();
}

namespace {
// Preserve alignment on the axis parallel to the shared edge. For an
// arbitrary offset keep at least one logical pixel of edge in common.
int alignedOffset(int offset, int oldSpan, int span, int other) {
  if (offset == 0) {
    return 0;
  }
  if (offset == oldSpan - other) {
    return span - other;
  }
  if (qAbs((2 * offset) - (oldSpan - other)) <= 1) {
    return (span - other) / 2;
  }
  return qBound(1 - other, offset, span - 1);
}
}  // namespace

void DisplayArrangementModel::resizeSelected() {
  notice_.clear();
  const auto before = draft_;
  auto& output = draft_[selected_];
  auto pixels = output.currentMode.pixels;
  if ((output.transform & 1) != 0U) {
    pixels.transpose();
  }
  // wlroots divides transformed pixels by a float and truncates each axis.
  output.geometry.setSize({static_cast<int>(static_cast<float>(pixels.width()) / output.scale),
                           static_cast<int>(static_cast<float>(pixels.height()) / output.scale)});

  // Breadth-first traversal gives the shortest chain priority in cycles.
  QList<int> queue{selected_};
  QSet<int> placed{selected_};
  while (!queue.isEmpty()) {
    const int index = queue.takeFirst();
    const auto first = before.at(index).geometry;
    const auto now = draft_.at(index).geometry;
    for (int i = 0; i < draft_.size(); ++i) {
      if (placed.contains(i) || !before.at(i).enabled) {
        continue;
      }
      const auto second = before.at(i).geometry;
      if (first.intersects(second)) {
        continue;
      }
      auto& next = draft_[i].geometry;
      if (first.adjusted(-1, 0, 1, 0).intersects(second)) {
        next.moveTo(second.x() > first.x() ? now.right() + 1 : now.x() - second.width(),
                    now.y() + alignedOffset(second.y() - first.y(), first.height(), now.height(), second.height()));
      } else if (first.adjusted(0, -1, 0, 1).intersects(second)) {
        next.moveTo(now.x() + alignedOffset(second.x() - first.x(), first.width(), now.width(), second.width()),
                    second.y() > first.y() ? now.bottom() + 1 : now.y() - second.height());
      } else {
        continue;
      }
      placed.insert(i);
      queue.append(i);
    }
  }
  emit changed();
}
