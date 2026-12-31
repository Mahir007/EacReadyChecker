// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QtGlobal>

#include <functional>
#include <optional>

class QWidget;

namespace Motion
{
// Durations at normal speed, in ms.
constexpr int Short = 100; // hover
constexpr int Long = 200;  // fades, and rows opening and closing

// A multiple of the normal duration, 0 when animations are off.
qreal factor();

// 0 means don't animate.
int duration(int ms);

// Call once, after QApplication. Until the portal answers, it's the style's setting (KDE's, under
// Breeze).
void followDesktop();

// nullopt goes back to the desktop's factor.
void overrideFactor(std::optional<qreal> factor);

void crossFade(QWidget *widget, const std::function<void()> &change);
} // namespace Motion
