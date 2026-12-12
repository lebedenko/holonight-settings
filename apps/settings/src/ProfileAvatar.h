// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors

#pragma once

#include "ProfileModel.h"

#include <QPointer>
#include <QQuickPaintedItem>

class ProfileAvatar : public QQuickPaintedItem {
  Q_OBJECT
  QML_ELEMENT
  Q_PROPERTY(ProfileModel* profile READ profile WRITE setProfile NOTIFY profileChanged)

 public:
  using QQuickPaintedItem::QQuickPaintedItem;

  [[nodiscard]] ProfileModel* profile() const { return profile_; }
  void setProfile(ProfileModel* profile);
  void paint(QPainter* painter) override;
  void updatePolish() override;

 Q_SIGNALS:
  void profileChanged();

 private:
  QPointer<ProfileModel> profile_;
  QImage image_;
};
