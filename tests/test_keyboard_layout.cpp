#include "KeyboardLayoutEditModel.h"

#include <gtest/gtest.h>

namespace {
class Backend final : public KeyboardLayout {
 public:
  KeyboardConfiguration current{
      .generation = 1,
      .layouts = {"us"},
      .variants = {""},
      .initial = 0,
      .shortcut = "grp:alt_shift_toggle",
      .scope = "global",
  };
  KeyboardConfiguration submitted;
  [[nodiscard]] KeyboardConfiguration snapshot() const override { return current; }
  void apply(const KeyboardConfiguration& config) override { submitted = config; }
};

int find(const KeyboardLayoutEditModel& model, const QString& query, const QString& layout,
         const QString& variant = {}) {
  for (const auto& row : model.search(query)) {
    const auto item = row.toMap();
    if (item["layout"] == layout && item["variant"] == variant) {
      return item["id"].toInt();
    }
  }
  return -1;
}
}  // namespace

TEST(KeyboardLayouts, RegistryVariantsOrderDefaultAndBounds) {
  Backend backend;
  KeyboardLayoutEditModel model(&backend);
  model.remove(0);
  model.setShortcut(0);
  EXPECT_FALSE(model.dirty());
  const auto intl = find(model, "intl", "us", "intl");
  ASSERT_GE(intl, 0);
  model.add(intl);
  model.add(intl);
  EXPECT_EQ(model.names().size(), 2);
  model.add(find(model, "Ukraine", "ua"));
  model.add(find(model, "German", "de"));
  model.add(find(model, "French", "fr"));
  ASSERT_EQ(model.names().size(), 4);
  model.setInitial(1);
  model.move(1, 3);
  EXPECT_EQ(model.initial(), 3);
  model.setScope(1);
  model.save();
  EXPECT_EQ(backend.submitted.layouts, QStringList({"us", "ua", "de", "us"}));
  EXPECT_EQ(backend.submitted.variants.last(), "intl");
  EXPECT_EQ(backend.submitted.scope, "application");
  EXPECT_TRUE(model.saving());
  emit backend.result(KeyboardLayout::Result::Persistence);
  EXPECT_TRUE(model.dirty());
  model.remove(3);
  EXPECT_EQ(model.initial(), 0);
  model.remove(2);
  model.remove(1);
  EXPECT_EQ(model.shortcut(), 1);
  model.resolve(false);
  EXPECT_FALSE(model.dirty());
}

TEST(KeyboardLayouts, ExternalChangesAndStaleSavesKeepDraftUntilResolution) {
  Backend backend;
  KeyboardLayoutEditModel model(&backend);
  model.setScope(2);
  model.save();
  backend.current.generation++;
  backend.current.scope = "application";
  emit backend.changed();
  emit backend.result(KeyboardLayout::Result::Stale);
  EXPECT_TRUE(model.conflict());
  EXPECT_EQ(model.scope(), 2);
  model.resolve(true);
  model.save();
  EXPECT_EQ(backend.submitted.generation, 2U);
  backend.current = backend.submitted;
  backend.current.generation++;
  emit backend.changed();
  emit backend.result(KeyboardLayout::Result::Success);
  EXPECT_FALSE(model.dirty());
  EXPECT_FALSE(model.conflict());
  model.setScope(0);
  backend.current.generation++;
  backend.current.scope = "application";
  emit backend.changed();
  model.resolve(false);
  EXPECT_EQ(model.scope(), 1);
  EXPECT_FALSE(model.dirty());
}

TEST(KeyboardLayouts, UnavailableOutsideDesktop) {
  KeyboardLayoutEditModel model(nullptr);
  EXPECT_FALSE(model.available());
  EXPECT_FALSE(model.dirty());
}

TEST(KeyboardLayouts, UndoingLastEditAdoptsNewSnapshot) {
  Backend backend;
  KeyboardLayoutEditModel model(&backend);
  model.setScope(2);
  backend.current.generation++;
  backend.current.scope = "application";
  emit backend.changed();
  model.setScope(0);
  EXPECT_EQ(model.scope(), 1);
  EXPECT_FALSE(model.dirty());
}
