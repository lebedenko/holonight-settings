// SPDX-License-Identifier: GPL-3.0-or-later
#include "DisplayArrangementModel.h"

#include <gtest/gtest.h>

namespace {
class FakeArrangement : public OutputArrangement {
 public:
  OutputSnapshot state{1, false, {{"DP-1", "Wide", {0, 0, 1600, 900}}, {"DP-2", "Portrait", {1600, 0, 800, 1200}}}};
  OutputSnapshot before;
  bool available() const override { return state.generation != 0; }
  OutputSnapshot snapshot() const override { return state; }
  void preview(quint32 generation, const QList<QPoint>& positions) override {
    ASSERT_EQ(generation, state.generation);
    before = state;
    for (int i = 0; i < positions.size(); i++) state.outputs[i].geometry.moveTo(positions[i]);
    ++state.generation;
    state.busy = true;
    emit result(Result::Previewing);
    emit changed();
  }
  void confirm(quint32 generation) override {
    ASSERT_EQ(generation, state.generation);
    state.busy = false;
    emit result(Result::Confirmed);
    emit changed();
  }
  void revert(quint32 generation) override {
    ASSERT_EQ(generation, state.generation);
    state = before;
    emit result(Result::Reverted);
    emit changed();
  }
};

TEST(DisplayArrangement, EditSnapValidateAndCancel) {
  FakeArrangement api;
  DisplayArrangementModel model(&api, nullptr);
  model.move(1, {10, -1190}, 12);
  EXPECT_EQ(model.bounds(), QRect(0, -1200, 1600, 2100));
  EXPECT_TRUE(model.canApply());
  model.step(1, 1, 0);
  EXPECT_TRUE(model.canApply());
  model.step(1, 0, 1);
  EXPECT_FALSE(model.canApply());
  model.move(1, {1600, 900}, 0);
  EXPECT_FALSE(model.canApply());
  model.cancel();
  EXPECT_FALSE(model.dirty());
  model.move(1, {-800, -64}, 0);
  model.reset();
  EXPECT_FALSE(model.dirty());
}

TEST(DisplayArrangement, TransactionsAndExternalUpdates) {
  FakeArrangement api;
  DisplayArrangementModel model(&api, nullptr);
  for (bool keep : {false, true}) {
    model.step(1, 0, 1);
    model.apply();
    EXPECT_TRUE(model.previewing());
    EXPECT_EQ(model.seconds(), 15);
    EXPECT_FALSE(model.editable());
    model.finish(keep);
    EXPECT_FALSE(model.dirty());
    EXPECT_EQ(api.state.outputs[1].geometry.y(), keep ? 64 : 0);
  }
  model.step(1, 0, 1);
  api.state.outputs.removeLast();
  emit api.changed();
  EXPECT_FALSE(model.message().isEmpty());
  EXPECT_FALSE(model.dirty());
  EXPECT_EQ(model.monitors().size(), 1);
  api.state = {};
  emit api.changed();
  EXPECT_FALSE(model.available());
  EXPECT_FALSE(model.editable());
}
}  // namespace
