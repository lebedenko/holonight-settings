// SPDX-License-Identifier: GPL-3.0-or-later
#include "DisplayArrangementModel.h"

#include <gtest/gtest.h>

namespace {
class FakeArrangement : public OutputArrangement {
 public:
  OutputSnapshot state{
      .generation = 1,
      .busy = false,
      .outputs =
          {
              {.connector = "DP-1", .description = "Wide", .geometry = {0, 0, 1600, 900}},
              {.connector = "DP-2", .description = "Portrait", .geometry = {1600, 0, 800, 1200}},
          },
  };
  OutputSnapshot before;
  [[nodiscard]] bool available() const override { return state.generation != 0; }
  [[nodiscard]] OutputSnapshot snapshot() const override { return state; }
  void preview(quint32 generation, const QList<QPoint>& positions) override {
    ASSERT_EQ(generation, state.generation);
    before = state;
    for (int i = 0; i < positions.size(); i++) {
      state.outputs[i].geometry.moveTo(positions[i]);
    }
    ++state.generation;
    state.busy = true;
    emit result(Result::Previewing);
    emit changed();
  }
  void previewConfiguration(quint32 generation, const QList<OutputConfiguration>& outputs) override {
    ASSERT_EQ(generation, state.generation);
    before = state;
    for (int i = 0; i < outputs.size(); ++i) {
      auto& output = state.outputs[i];
      const auto& request = outputs.at(i);
      for (const auto& mode : std::as_const(output.modes)) {
        if (mode.id == request.modeId) {
          output.currentMode = mode;
        }
      }
      output.enabled = request.enabled;
      if (request.scale120 != 0) {
        output.scale = static_cast<float>(request.scale120) / 120.F;
      }
      auto pixels = output.currentMode.pixels;
      if ((output.transform & 1) != 0U) {
        pixels.transpose();
      }
      output.geometry = {request.position, QSize(static_cast<int>(static_cast<float>(pixels.width()) / output.scale),
                                                 static_cast<int>(static_cast<float>(pixels.height()) / output.scale))};
    }
    ++state.generation;
    state.busy = state.ownsPreview = true;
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
TEST(DisplayArrangement, EnablementDraftAndLastDisplay) {
  FakeArrangement api;
  api.state.supportsConfiguration = true;
  for (auto& output : api.state.outputs) {
    output.currentMode.pixels = output.geometry.size();
  }
  DisplayArrangementModel model(&api, nullptr);
  model.setEnabled(0, false);
  EXPECT_FALSE(model.dirty());
  api.state.supportsEnablement = true;
  emit api.changed();
  model.setEnabled(0, false);
  model.setScale(125);
  model.move(0, {-100, 80}, 0);
  model.setEnabled(1, false);
  EXPECT_EQ(model.bounds(), api.state.outputs[1].geometry);
  EXPECT_TRUE(model.canApply());
  model.setEnabled(0, true);
  EXPECT_FALSE(model.dirty());
  model.setEnabled(0, false);
  model.apply();
  EXPECT_FALSE(api.state.outputs[0].enabled);
  model.finish(false);
  EXPECT_FALSE(model.dirty());
  model.setEnabled(0, false);
  model.apply();
  model.finish(true);
  model.reset();
  model.setEnabled(0, true);
  EXPECT_EQ(model.monitors()[0].toMap()["rect"].toRect(), QRect(800, 0, 1600, 900));
  model.cancel();
  EXPECT_EQ(model.bounds(), QRect(1600, 0, 800, 1200));
}

TEST(DisplayArrangement, RemovingBridgeRepairsLayout) {
  FakeArrangement api;
  api.state.supportsConfiguration = api.state.supportsEnablement = true;
  api.state.outputs.append({.connector = "DP-3", .description = "Third", .geometry = {2400, 0, 640, 480}});
  DisplayArrangementModel model(&api, nullptr);
  model.setEnabled(1, false);
  EXPECT_TRUE(model.canApply());
  EXPECT_EQ(model.bounds(), QRect(0, 0, 2240, 900));
  model.setEnabled(1, true);
  EXPECT_EQ(model.monitors()[1].toMap()["rect"].toRect().x(), 2240);
  EXPECT_TRUE(model.canApply());
}

TEST(DisplayArrangement, FractionalStackAndModes) {
  FakeArrangement api;
  auto& laptop = api.state.outputs[0];
  laptop.geometry = {0, 0, 2560, 1600};
  laptop.currentMode = {.id = 1, .pixels = {2560, 1600}, .refreshMilliHz = 240000, .preferred = true};
  laptop.modes = {
      laptop.currentMode,
      {.id = 2, .pixels = {2560, 1600}, .refreshMilliHz = 60000, .preferred = false},
      {.id = 3, .pixels = {1920, 1080}, .refreshMilliHz = 59940, .preferred = true},
      {.id = 4, .pixels = {1920, 1080}, .refreshMilliHz = 60000, .preferred = false},
      {.id = 5, .pixels = {1920, 1080}, .refreshMilliHz = 59940, .preferred = false},
  };
  api.state.outputs[1].geometry = {-640, 1600, 3840, 2160};
  api.state.outputs[1].currentMode = {.id = 0, .pixels = {3840, 2160}, .refreshMilliHz = 59940, .preferred = false};
  api.state.supportsConfiguration = true;
  DisplayArrangementModel model(&api, nullptr);
  auto choices = [&] { return model.configuration()["resolutions"].toList(); };
  ASSERT_EQ(choices().size(), 2);
  EXPECT_EQ(choices()[1].toMap()["id"].toInt(), 3);
  model.setMode(2);
  EXPECT_EQ(choices()[1].toMap()["id"].toInt(), 4);
  model.setMode(3);
  auto rates = model.configuration()["rates"].toList();
  ASSERT_EQ(rates.size(), 2);
  EXPECT_TRUE(rates[1].toMap()["label"].toString().contains("59.94"));
  model.setScale(125);
  model.setMode(1);
  EXPECT_EQ(model.monitors()[0].toMap()["rect"].toRect(), QRect(0, 0, 2048, 1280));
  EXPECT_EQ(model.monitors()[1].toMap()["rect"].toRect(), QRect(-896, 1280, 3840, 2160));
  model.apply();
  EXPECT_EQ(api.state.outputs[0].scale, 1.25F);
  model.finish(false);
  EXPECT_FALSE(model.dirty());
  model.setScale(133);
  EXPECT_EQ(model.configuration()["percentage"].toDouble(), 133.33);
  model.reset();
  model.apply();
  model.finish(true);
  EXPECT_EQ(api.state.outputs[0].scale, 160 / 120.F);
  model.select(1);
  EXPECT_EQ(choices().size(), 1);
  EXPECT_TRUE(model.configuration()["rates"].toList()[0].toMap()["label"].toString().contains("custom"));
  api.state.outputs.swapItemsAt(0, 1);
  emit api.changed();
  EXPECT_EQ(model.selected(), 0);
}

TEST(DisplayArrangement, PreserveExternalScaleAndTransform) {
  FakeArrangement api;
  api.state.supportsConfiguration = true;
  auto& output = api.state.outputs[0];
  output.currentMode = {.id = 1, .pixels = {720, 1280}, .refreshMilliHz = 60000, .preferred = true};
  output.modes = {output.currentMode};
  output.scale = 0.8F;
  output.transform = 1;
  DisplayArrangementModel model(&api, nullptr);
  model.setScale(301);
  model.setMode(99);
  EXPECT_FALSE(model.dirty());
  model.setScale(150);
  EXPECT_EQ(model.monitors().first().toMap()["rect"].toRect().size(), QSize(853, 480));
  model.cancel();
  EXPECT_EQ(model.configuration()["percentage"].toInt(), 80);
}
}  // namespace
