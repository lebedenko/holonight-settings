// SPDX-License-Identifier: GPL-3.0-or-later
// SPDX-FileCopyrightText: 2026 HoloNight contributors

#include "ProfileAvatar.h"

#include <QPainter>
#include <QPainterPath>

void ProfileAvatar::setProfile(ProfileModel* profile) {
  if (profile_ == profile) {
    return;
  }
  if (profile_) {
    disconnect(profile_, nullptr, this, nullptr);
  }
  profile_ = profile;
  if (profile_) {
    connect(profile_, &ProfileModel::avatarChanged, this, [this] { polish(); });
    connect(profile_, &QObject::destroyed, this, [this] { polish(); });
  }
  polish();
  emit profileChanged();
}

void ProfileAvatar::updatePolish() {
  // Synchronize the implicitly shared image before the render thread paints it.
  image_ = profile_ ? profile_->avatarImage() : QImage{};
  update();
}

void ProfileAvatar::paint(QPainter* painter) {
  if (image_.isNull()) {
    return;
  }

  const auto bounds = boundingRect();
  const auto diameter = qMin(bounds.width(), bounds.height());
  const QRectF circle(bounds.center() - QPointF(diameter / 2, diameter / 2), QSizeF(diameter, diameter));
  const auto side = qMin(image_.width(), image_.height());
  const QRectF crop((image_.width() - side) / 2.0, (image_.height() - side) / 2.0, side, side);

  painter->setRenderHints(QPainter::Antialiasing | QPainter::SmoothPixmapTransform);
  QPainterPath clip;
  clip.addEllipse(circle);
  painter->setClipPath(clip);
  painter->drawImage(circle, image_, crop);
}
