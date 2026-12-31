// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QPalette>
#include <Qt>

// Qt's GTK theme plugin gets GNOME's dark style wrong in two ways. It keeps GTK's light palette,
// because GTK 3 only knows dark from its theme name. And since Qt 6.10 it can report light at startup
// while the desktop is dark, because it uses one of its two portal replies before the other arrives.
// So this asks the settings portal directly, like Qt's title bar plugin does, and only uses what Qt
// reports if the portal doesn't answer. Call once, after QApplication.
void followDesktopColorScheme();

// Where Qt's own KDE theme is used, as in the AppImage, Qt reads Plasma's font when the app starts,
// but doesn't pass a change on to the open windows. Call once, after QApplication.
void followPlasmaFont();

void applyColorScheme(Qt::ColorScheme scheme);

// Qt's GTK plugin gives lists the window's colour and dims some text while the window isn't focused.
// Set the colours on the window, not the app: an app palette replaces the plugin's palettes for
// labels and buttons.
QPalette windowColours(const QPalette &appPalette);

QColor mixColours(const QColor &from, const QColor &to, qreal amount);
