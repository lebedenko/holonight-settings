// SPDX-License-Identifier: GPL-3.0-or-later
#include "DisplayArrangementModel.h"

#include <QSet>

DisplayArrangementModel::DisplayArrangementModel(QObject* parent)
    : DisplayArrangementModel(OutputArrangement::create(nullptr), parent) {
  if (api_) api_->setParent(this);
}

DisplayArrangementModel::DisplayArrangementModel(OutputArrangement* api, QObject* parent) : QObject(parent), api_(api) {
  if (!api_) return;
  connect(api_, &OutputArrangement::changed, this, &DisplayArrangementModel::refresh);
  connect(api_, &OutputArrangement::result, this, &DisplayArrangementModel::result);
  connect(&timer_, &QTimer::timeout, this, [this] {
    if (seconds_ > 0) --seconds_;
    emit changed();
  });
  refresh();
}

void DisplayArrangementModel::refresh() {
  const auto snapshot = api_->snapshot();
  generation_ = snapshot.generation;
  busy_ = snapshot.busy;
  if (!available()) {
    previewing_ = pending_ = false;
    timer_.stop();
  }
  if (!previewing_) {
    if (dirty() && notice_.isEmpty()) notice_ = tr("Displays changed. Your previous edits were discarded.");
    committed_ = draft_ = snapshot.outputs;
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
    if (status == Result::SaveFailed)
      notice_ = tr("Could not save the arrangement. Changes reverted.");
    else if (status == Result::Cancelled)
      notice_ = tr("Preview expired or displays changed. Changes reverted.");
    else
      notice_.clear();
  }
  emit changed();
}

QVariantList DisplayArrangementModel::monitors() const {
  QVariantList items;
  for (const auto& output : draft_) {
    items.append(
        QVariantMap{{"name", output.connector}, {"description", output.description}, {"rect", output.geometry}});
  }
  return items;
}

QRect DisplayArrangementModel::bounds() const {
  QRect box;
  for (const auto& output : draft_) box |= output.geometry;
  return box;
}

QString DisplayArrangementModel::validation() const {
  QList<QList<int>> neighbors(draft_.size());
  for (int i = 0; i < draft_.size(); ++i) {
    const auto a = draft_.at(i).geometry;
    for (int j = 0; j < i; ++j) {
      const auto b = draft_.at(j).geometry;
      if (a.intersects(b)) return tr("Displays must not overlap.");
      if (a.adjusted(-1, 0, 1, 0).intersects(b) || a.adjusted(0, -1, 0, 1).intersects(b)) {
        neighbors[i].append(j);
        neighbors[j].append(i);
      }
    }
  }
  QSet<int> reached;
  QList<int> queue;
  if (!draft_.empty()) queue.append(0);
  while (!queue.empty()) {
    const int i = queue.takeLast();
    if (reached.contains(i)) continue;
    reached.insert(i);
    queue.append(neighbors.at(i));
  }
  return reached.size() == draft_.size() ? QString{} : tr("Join all displays along shared edges.");
}

QString DisplayArrangementModel::message() const {
  if (!notice_.isEmpty()) return notice_;
  if (busy_ && !previewing_) return tr("Another display preview is active.");
  return validation();
}

void DisplayArrangementModel::move(int index, QPoint position, int tolerance) {
  if (!editable() || index < 0 || index >= draft_.size()) return;
  notice_.clear();
  const auto size = draft_.at(index).geometry.size();
  auto snap = [&](int value, int length, bool horizontal) {
    int best = value;
    int distance = tolerance + 1;
    for (int i = 0; i < draft_.size(); ++i) {
      if (i == index) continue;
      const auto rect = draft_.at(i).geometry;
      const int start = horizontal ? rect.x() : rect.y();
      const int span = horizontal ? rect.width() : rect.height();
      for (int candidate : {start - length, start, start + (span - length) / 2, start + span - length, start + span}) {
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

void DisplayArrangementModel::step(int index, int dx, int dy) {
  if (index < 0 || index >= draft_.size()) return;
  move(index, draft_.at(index).geometry.topLeft() + QPoint(dx, dy) * 64, 32);
}

void DisplayArrangementModel::reset() {
  if (!editable()) return;
  notice_.clear();
  int x = 0;
  for (auto& output : draft_) {
    output.geometry.moveTo(x, 0);
    x += output.geometry.width();
  }
  emit changed();
}

void DisplayArrangementModel::cancel() {
  if (!editable()) return;
  notice_.clear();
  draft_ = committed_;
  emit changed();
}

void DisplayArrangementModel::apply() {
  if (!canApply()) return;
  QList<QPoint> positions;
  for (const auto& output : draft_) positions.append(output.geometry.topLeft());
  pending_ = true;
  notice_.clear();
  emit changed();
  api_->preview(generation_, positions);
}

void DisplayArrangementModel::finish(bool keep) {
  if (!previewing_ || pending_) return;
  pending_ = true;
  emit changed();
  if (keep)
    api_->confirm(generation_);
  else
    api_->revert(generation_);
}
