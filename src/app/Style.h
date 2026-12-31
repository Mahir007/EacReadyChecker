// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Fusion always underlines mnemonics, as none of Qt's themes for Linux desktops say otherwise. This
// underlines them only while Alt is held, as GTK and Breeze do. The rest of the app still sees Fusion
// (hasStyle in Desktop.h). Call once, after QApplication and before setting the palette: a new style
// resets it.
void adjustFusionStyle();
