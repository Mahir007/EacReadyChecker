// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/ColorScheme.h"
#include "app/Icons.h"
#include "app/MainWindow.h"
#include "app/Motion.h"
#include "app/Style.h"
#include "app/WindowDecoration.h"
#include "cli/CliMain.h"
#include "core/AppInfo.h"

#include <QApplication>
#include <QCommandLineParser>
#include <QDir>
#include <QFileInfo>
#include <QLoggingCategory>
#include <QStandardPaths>

#include <cstdio>
#include <memory>

using namespace Qt::StringLiterals;

namespace
{
// Whether there's a socket for Qt's Wayland plugin, found as libwayland finds it: a socket passed
// in WAYLAND_SOCKET, or the one WAYLAND_DISPLAY names, wayland-0 by default, in XDG_RUNTIME_DIR.
bool hasWaylandDisplay()
{
    if (!qEnvironmentVariableIsEmpty("WAYLAND_SOCKET")) {
        return true;
    }
    QString display = qEnvironmentVariable("WAYLAND_DISPLAY");
    if (display.isEmpty()) {
        display = u"wayland-0"_s;
    }
    if (QDir::isRelativePath(display)) {
        const QString runtimeDir = qEnvironmentVariable("XDG_RUNTIME_DIR");
        if (runtimeDir.isEmpty()) {
            return false;
        }
        display = runtimeDir + u'/' + display;
    }
    return QFileInfo::exists(display);
}
} // namespace

int main(int argc, char **argv)
{
    // In the AppImage, argv[0] is the path inside its mount, which --help would show. Its runtime
    // sets ARGV0 to the name it was started with. Kept for as long as the app uses argv.
    QByteArray argv0 = qgetenv("ARGV0");
    if (qEnvironmentVariableIsSet("APPIMAGE") && !argv0.isEmpty()) {
        argv[0] = argv0.data();
    }
    const bool cli = isCliInvocation(argc, argv);

    std::unique_ptr<QCoreApplication> app;
    if (cli) {
        app = std::make_unique<QCoreApplication>(argc, argv);
    } else {
        // Wayland only. Respect an explicit override for debugging.
        if (qEnvironmentVariableIsEmpty("QT_QPA_PLATFORM")) {
            // Without a Wayland session, as on X11, Qt would abort and suggest reinstalling the app.
            if (!hasWaylandDisplay()) {
                std::fputs("The window needs a Wayland session.\n", stderr);
                return 1;
            }
            qputenv("QT_QPA_PLATFORM", "wayland");
        }
        // Qt adds fake bold on top of a variable font's real Bold (QTBUG-112136), which smears
        // Adwaita Sans. A font with no bold at all stays regular instead.
        qputenv("QT_NO_SYNTHESIZED_BOLD", "1");
        // Qt's Wayland plugin warns "Trying to disable ... but 0x0 is focused" when focus moves, on
        // GNOME and COSMIC alike, and nothing goes wrong. QT_LOGGING_RULES still turns it back on.
        QLoggingCategory::setFilterRules(u"qt.qpa.wayland.textinput.warning=false"_s);
        // Wayland app_id: lets the compositor match the window to the .desktop file and icon.
        // Only when that file is installed. Qt registers the name with the host portal, which
        // refuses an ID it has no desktop file for, as when the app runs from its build folder.
        // Set before QApplication, which registers right away if it's set. Otherwise Qt
        // registers later, after the first portal call, and the portal refuses.
        if (!QStandardPaths::locate(QStandardPaths::ApplicationsLocation, AppInfo::id() + u".desktop"_s).isEmpty()) {
            QGuiApplication::setDesktopFileName(AppInfo::id());
        }
        // Read before QApplication: in the KDE Flatpak runtime, Qt sets it on GNOME while it starts.
        const bool decorationSet = !qEnvironmentVariableIsEmpty("QT_WAYLAND_DECORATION");
        app = std::make_unique<QApplication>(argc, argv);
        QGuiApplication::setApplicationDisplayName(AppInfo::displayName());
        // Icons the theme lacks come from Breeze (MainWindow sets that up, see Icons.h), then
        // from icons bundled in the app.
        QApplication::setWindowIcon(appIcon());
        adjustFusionStyle();
        followDesktopColorScheme();
        followPlasmaFont();
        Motion::followDesktop();
        useBundledDecoration(decorationSet);
    }
    QCoreApplication::setApplicationName(AppInfo::binaryName());
    QCoreApplication::setApplicationVersion(AppInfo::version());

    QCommandLineParser parser;
    const QCommandLineOption jsonOption(u"json"_s, u"Print the results as JSON and exit."_s);
    const QCommandLineOption textOption(u"text"_s, u"Print the results as plain text and exit."_s);
    const QCommandLineOption elevateOption(u"elevate"_s, u"Also run the checks that need admin access (asks for a password once)."_s);
    const QCommandLineOption sysrootOption(u"sysroot"_s, u"Read host files below <dir> instead of / (for fixtures and testing)."_s, u"dir"_s);
    parser.setApplicationDescription(AppInfo::description());
    parser.addHelpOption();
    parser.addVersionOption();
    parser.addOptions({jsonOption, textOption, elevateOption, sysrootOption});
    parser.process(*app);

    const HostAccess host = HostAccess::forCurrentEnvironment(parser.value(sysrootOption));
    const bool elevate = parser.isSet(elevateOption);

    if (cli) {
        return runCli(host, parser.isSet(jsonOption) ? CliFormat::Json : CliFormat::Text, elevate);
    }

    MainWindow window(host);
    window.show();
    window.runChecks(elevate);
    return app->exec();
}
