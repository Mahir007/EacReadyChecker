// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// Where the app's style is Fusion, as on GNOME and in the AppImage, replaces it with Fusion that
// underlines mnemonics only while Alt is held, as GTK and Breeze do. Fusion always underlines them,
// as none of Qt's themes for Linux desktops say otherwise. Off KDE, tooltips also get libadwaita's
// border. The rest of the app still sees Fusion (hasStyle in Desktop.h). Call once, after
// QApplication and before setting the palette: a new style resets it.
void adjustFusionStyle();
