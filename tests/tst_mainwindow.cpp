// SPDX-License-Identifier: GPL-3.0-or-later
#include "app/CheckRow.h"
#include "app/ColorScheme.h"
#include "app/Desktop.h"
#include "app/IconWidget.h"
#include "app/Icons.h"
#include "app/MainWindow.h"
#include "app/MessageBar.h"
#include "app/Motion.h"
#include "app/Revealer.h"
#include "app/Style.h"
#include "app/SummaryBanner.h"
#include "core/AppInfo.h"

#include <QAccessible>
#include <QApplication>
#include <QClipboard>
#include <QElapsedTimer>
#include <QFile>
#include <QGraphicsEffect>
#include <QIcon>
#include <QImage>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLayout>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPalette>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QScroller>
#include <QSet>
#include <QStandardPaths>
#include <QStyle>
#include <QTemporaryDir>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <QToolTip>
#include <QVariantAnimation>

#include <algorithm>

using namespace Qt::StringLiterals;

// Drives the window offscreen. Set EACHECK_SCREENSHOT_DIR to also save screenshots.
class TestMainWindow : public QObject
{
    Q_OBJECT

private:
    const QString m_fixture = QStringLiteral(EACHECK_FIXTURES_DIR) + u"/ubuntu-default"_s;

    static QPushButton *button(const QWidget &window, const QString &text)
    {
        const auto buttons = window.findChildren<QPushButton *>();
        for (QPushButton *b : buttons) {
            if (b->text() == text) {
                return b;
            }
        }
        return nullptr;
    }

    // Copy Report, found by its menu, since it may say "Copied".
    static QToolButton *copyButton(const QWidget &window)
    {
        const auto buttons = window.findChildren<QToolButton *>();
        const auto copy = std::find_if(buttons.begin(), buttons.end(), [](const QToolButton *b) {
            return b->menu();
        });
        return copy == buttons.end() ? nullptr : *copy;
    }

    // A run has finished when Copy Report is enabled again.
    static bool finished(const QWidget &window) { return copyButton(window)->isEnabled(); }

    static QString message(const QWidget &window) { return window.findChild<MessageBar *>()->findChild<QLabel *>()->text(); }

    static Revealer *messageReveal(const QWidget &window) { return qobject_cast<Revealer *>(window.findChild<MessageBar *>()->parentWidget()->parentWidget()); }

    // The widget with the focus: "list", "row <index>" or a button's text.
    static QString focusName(const QWidget &window)
    {
        const QWidget *focus = QApplication::focusWidget();
        if (focus == window.findChild<QScrollArea *>()) {
            return u"list"_s;
        }
        const QList<CheckRow *> rows = window.findChildren<CheckRow *>();
        for (qsizetype i = 0; i < rows.size(); ++i) {
            if (rows[i]->header() == focus) {
                return u"row %1"_s.arg(i);
            }
        }
        const auto *button = qobject_cast<const QAbstractButton *>(focus);
        return button ? button->text() : u"other"_s;
    }

    // The tooltip on show, a widget of Qt's own.
    static QWidget *toolTip()
    {
        const QWidgetList windows = QApplication::topLevelWidgets();
        const auto tip = std::find_if(windows.begin(), windows.end(), [](const QWidget *w) {
            return w->inherits("QTipLabel");
        });
        return tip == windows.end() ? nullptr : *tip;
    }

    static void screenshot(QWidget &window, const QString &name)
    {
        const QString dir = qEnvironmentVariable("EACHECK_SCREENSHOT_DIR");
        if (!dir.isEmpty()) {
            window.grab().save(dir + u'/' + name + u".png"_s);
        }
    }

private Q_SLOTS:
    void initTestCase()
    {
        // The offscreen platform has no icon search paths. Use the system's, for screenshots.
        QIcon::setThemeSearchPaths(QIcon::themeSearchPaths()
                                   + QStandardPaths::locateAll(QStandardPaths::GenericDataLocation, u"icons"_s, QStandardPaths::LocateDirectory));
        QIcon::setThemeName(u"breeze"_s);
        // Off, so each change is done when the call returns. animations() turns them on.
        Motion::overrideFactor(0);
    }

    void bundledIconsWithoutTheme()
    {
        // With no theme that has the app's icons, as with Adwaita and no Breeze, the bundled ones are used.
        const QString theme = QIcon::themeName();
        const QString fallback = QIcon::fallbackThemeName();
        QIcon::setThemeName(u"no-such-theme"_s);
        QIcon::setFallbackThemeName(u"no-such-theme"_s);
        for (CheckStatus status : {CheckStatus::Pass, CheckStatus::Fail, CheckStatus::NotRequired, CheckStatus::NeedsAdmin, CheckStatus::Unknown}) {
            QVERIFY2(!statusIcon(status).pixmap(16).isNull(), qPrintable(statusKey(status)));
        }
        for (Verdict verdict : {Verdict::Ready, Verdict::NotReady, Verdict::Incomplete}) {
            QVERIFY2(!verdictIcon(verdict).pixmap(48).isNull(), qPrintable(verdictKey(verdict)));
        }
        QVERIFY(!appIcon().pixmap(48).isNull());
        QIcon::setThemeName(theme);
        QIcon::setFallbackThemeName(fallback);
    }

    void runAndElevate()
    {
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));

        QCOMPARE(window.findChildren<CheckRow *>().size(), 8);
        QPushButton *runFull = window.findChild<MessageBar *>()->button();
        QVERIFY(!runFull->isVisible());

        window.runChecks(false);
        QTRY_VERIFY(finished(window));
        // Checks that need the event log show Needs admin, so the message and its button appear.
        QVERIFY(runFull->isVisible() && runFull->isEnabled());
        QCOMPARE(runFull->text(), u"Run Full Check"_s);
        QCOMPARE(message(window), u"Some checks need admin access."_s);

        // The list is on the View colours (Base), not the window's.
        const QList<CheckRow *> rows = window.findChildren<CheckRow *>();
        QCOMPARE(rows[0]->backgroundRole(), QPalette::Base);
        QVERIFY(rows[0]->parentWidget()->autoFillBackground());

        // A passing row has no detail line. TPM passes on this fixture.
        QVERIFY(!rows[1]->findChild<QLabel *>(u"detail"_s)->isVisible());

        // Expand the IOMMU row's sub-checks with its arrow, and collapse it by clicking its title.
        QToolButton *expander = rows[4]->findChild<QToolButton *>();
        QVERIFY(expander && expander->isVisible());
        expander->click();
        const QLabel *subDetail = rows[4]->findChildren<QLabel *>().constLast();
        QTRY_VERIFY(subDetail->isVisible() && subDetail->height() > 0);
        screenshot(window, u"mainwindow"_s);
        QLabel *iommuTitle = rows[4]->findChildren<QLabel *>().constFirst();
        QCOMPARE(iommuTitle->text(), u"IOMMU"_s);
        QTest::mouseMove(iommuTitle);
        QTRY_VERIFY(iommuTitle->parentWidget()->underMouse());
        screenshot(window, u"mainwindow-hover"_s);
        QTest::mouseClick(iommuTitle, Qt::LeftButton);
        QTRY_VERIFY(!subDetail->isVisible());
        QTest::mouseClick(iommuTitle, Qt::LeftButton);
        QTRY_VERIFY(subDetail->isVisible());
        // A row without sub-checks doesn't expand.
        QLabel *tpmTitle = rows[1]->findChildren<QLabel *>().constFirst();
        const QSize tpmSize = rows[1]->size();
        QTest::mouseClick(tpmTitle, Qt::LeftButton);
        QCOMPARE(rows[1]->size(), tpmSize);

        // A fixture sysroot grants admin reads without pkexec. While it runs, only the rows that
        // need admin go back to checking.
        const auto detail = [&rows](int row) {
            return rows[row]->findChild<QLabel *>(u"detail"_s)->text();
        };
        // An expanded row that's waiting hides its old sub-checks, then shows the new ones.
        QToolButton *kernelExpander = rows[0]->findChild<QToolButton *>();
        kernelExpander->click();
        QTRY_VERIFY(rows[0]->findChildren<QLabel *>().constLast()->isVisible());
        const QString tpmDetail = detail(1);
        runFull->click();
        QCOMPARE(detail(0), u"Checking…"_s); // kernel signing
        QVERIFY(!kernelExpander->isVisible());
        QCOMPARE(rows[0]->findChildren<QLabel *>().size(), 2); // title, detail: no sub-checks
        QCOMPARE(detail(1), tpmDetail);
        // The message stays while the password dialog is open, so it's clear what it's for.
        QVERIFY(runFull->isVisible() && !runFull->isEnabled());
        QTRY_VERIFY(finished(window));
        QVERIFY(kernelExpander->isVisible());
        QTRY_VERIFY(rows[0]->findChildren<QLabel *>().constLast()->isVisible());
        QVERIFY(!runFull->isVisible());
        screenshot(window, u"mainwindow-elevated"_s);

        // F5 with admin access asks for the password again. Same rows wait.
        QTest::keyClick(&window, Qt::Key_F5);
        QCOMPARE(detail(0), u"Checking…"_s);
        QCOMPARE(detail(1), tpmDetail);
        // F5 again during the run doesn't start another.
        QTest::keyClick(&window, Qt::Key_F5);
        QTRY_VERIFY(finished(window));
        QVERIFY(!runFull->isVisible());
    }

    void detailWithItsSubCheck()
    {
        // While a row is open, its detail is shown with the sub-check it's about, not under the
        // row's title. Sub-checks still don't repeat each other's.
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, QStringLiteral(EACHECK_FIXTURES_DIR) + u"/nvidia-dkms-mok"_s));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        // Narrow enough that the key takes two lines.
        window.resize(320, window.height());
        window.runChecks(false);
        QTRY_VERIFY(finished(window));
        const QList<CheckRow *> rows = window.findChildren<CheckRow *>();
        CheckRow *kernel = rows[0];
        QLabel *detail = kernel->findChild<QLabel *>(u"detail"_s);
        const QString key = u"Unrecognised key: CN=desktop Secure Boot Module Signature key"_s;
        QCOMPARE(detail->text(), key);
        // All of it, where "Checking..." before it took one line.
        QVERIFY(detail->isVisible());
        QTRY_VERIFY(detail->height() > detail->fontMetrics().height() * 3 / 2);
        QTRY_COMPARE(detail->geometry(), detail->parentWidget()->rect());
        const int titleY = kernel->findChildren<QLabel *>().constFirst()->y();

        kernel->findChild<QToolButton *>()->click();
        QTRY_VERIFY(!detail->isVisible());
        QList<QLabel *> labels = kernel->findChildren<QLabel *>();
        QCOMPARE(labels.constLast()->text(), key);
        QVERIFY(labels.constLast()->isVisible());
        QCOMPARE(labels.at(labels.size() - 2)->text(), u"Module-signing keys (MOKs) are well-known"_s);
        QCOMPARE(labels.constFirst()->y(), titleY);
        screenshot(window, u"mainwindow-detail-moved"_s);
        kernel->findChild<QToolButton *>()->click();
        QTRY_VERIFY(detail->isVisible());
        QVERIFY(!labels.constLast()->isVisible());

        // Both of Measured boot's sub-checks need admin access. It's said once.
        CheckRow *measured = rows[3];
        measured->findChild<QToolButton *>()->click();
        QTRY_VERIFY(!measured->findChild<QLabel *>(u"detail"_s)->isVisible());
        labels = measured->findChildren<QLabel *>();
        const auto needsAdmin = std::count_if(labels.begin(), labels.end(), [](const QLabel *label) {
            return label->isVisible() && label->text() == u"Needs admin access"_s;
        });
        QCOMPARE(needsAdmin, 1);

        // A detail that none of the sub-checks has stays under the title.
        CheckResult result;
        result.status = CheckStatus::Fail;
        result.detail = u"Two of two failed"_s;
        result.subChecks = {{u"One"_s, CheckStatus::Fail, u"Off"_s}, {u"Two"_s, CheckStatus::Fail, u"Missing"_s}};
        CheckRow row(u"Row"_s);
        row.setResult(result);
        row.findChild<QToolButton *>()->click();
        QVERIFY(row.findChildren<QLabel *>().constLast()->isVisibleTo(&row));
        QVERIFY(row.findChild<QLabel *>(u"detail"_s)->isVisibleTo(&row));
    }

    void copyReportAndAbout()
    {
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.runChecks(false);
        QToolButton *copy = copyButton(window);
        QTRY_VERIFY(copy->isEnabled());
        QCOMPARE(copy->text(), u"Copy Report"_s);
        // As tall as About beside it.
        QCOMPARE(copy->height(), button(window, u"About"_s)->height());

        // A click copies the text. The menu also has JSON.
        const int width = copy->width();
        QGuiApplication::clipboard()->clear();
        copy->click();
        QVERIFY(QGuiApplication::clipboard()->text().startsWith(u"EACheck "_s));
        QCOMPARE(copy->text(), u"Copied"_s);
        QCOMPARE(copy->width(), width);
        const auto actions = copy->menu()->actions();
        QCOMPARE(actions.size(), 2);
        actions[1]->trigger(); // as JSON
        QCOMPARE(QJsonDocument::fromJson(QGuiApplication::clipboard()->text().toUtf8()).object().value(u"checks"_s).toArray().size(), 8);
        actions[0]->trigger(); // as text
        QVERIFY(QGuiApplication::clipboard()->text().startsWith(u"EACheck "_s));
        QTRY_COMPARE(copy->text(), u"Copy Report"_s);

        // Down opens the menu from the keyboard.
        copy->setFocus(Qt::TabFocusReason);
        QTimer::singleShot(0, copy->menu(), [copy] {
            QVERIFY(copy->menu()->isVisible());
            copy->menu()->close();
        });
        QTest::keyClick(copy, Qt::Key_Down);
        QVERIFY(!copy->menu()->isVisible());

        button(window, u"About"_s)->click();
        auto *about = window.findChild<QMessageBox *>();
        QVERIFY(about);
        QTRY_VERIFY(about->isVisible());
        QVERIFY(about->text().contains(AppInfo::version()));
        QVERIFY(about->text().contains(AppInfo::requirementsUrl()));
        QVERIFY(about->text().contains(u"EAC performs its own verification"_s));
        screenshot(*about, u"about"_s);
        about->close();
    }

    void tabOrder()
    {
        // Down the window, then along the footer from left to right, then round again.
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));

        QStringList expected{u"Run Full Check"_s, u"list"_s};
        for (qsizetype i = 0; i < window.findChildren<CheckRow *>().size(); ++i) {
            expected.append(u"row %1"_s.arg(i));
        }
        expected.append({u"About"_s, u"Copy Report"_s, u"Run Full Check"_s});
        window.findChild<MessageBar *>()->button()->setFocus(Qt::TabFocusReason);
        QStringList visited{focusName(window)};
        while (visited.size() < expected.size()) {
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
            visited.append(focusName(window));
        }
        QCOMPARE(visited, expected);
    }

    void focusDuringRun()
    {
        // A run disables Copy Report and Run Full Check. If one of them has the focus, the list
        // gets it, not the next widget. A row keeps it, also while it waits.
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));
        const QList<CheckRow *> rows = window.findChildren<CheckRow *>();
        QPushButton *runFull = window.findChild<MessageBar *>()->button();

        copyButton(window)->setFocus(Qt::TabFocusReason);
        QTest::keyClick(&window, Qt::Key_F5);
        QCOMPARE(focusName(window), u"list"_s);
        QTRY_VERIFY(finished(window));

        runFull->setFocus(Qt::TabFocusReason);
        QTest::keyClick(runFull, Qt::Key_Space);
        QCOMPARE(focusName(window), u"list"_s);
        QTRY_VERIFY(finished(window));

        rows[0]->header()->setFocus(Qt::TabFocusReason); // kernel signing, which waits
        QTest::keyClick(&window, Qt::Key_F5);
        QCOMPARE(rows[0]->findChild<QLabel *>(u"detail"_s)->text(), u"Checking…"_s);
        QCOMPARE(focusName(window), u"row 0"_s);
        QTRY_VERIFY(finished(window));
    }

    void rowsWithTheKeyboard()
    {
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));
        const QList<CheckRow *> rows = window.findChildren<CheckRow *>();
        QWidget *iommu = rows[4]->header();
        QWidget *tpm = rows[1]->header();
        const QLabel *subDetail = rows[4]->findChildren<QLabel *>().constLast();

        // The arrows are drawn, but only the rows take the focus.
        for (const CheckRow *r : rows) {
            QCOMPARE(r->findChild<QToolButton *>()->focusPolicy(), Qt::NoFocus);
        }

        // Space and Enter toggle a row with sub-checks. A row without them doesn't take the key.
        iommu->setFocus(Qt::TabFocusReason);
        QTest::keyClick(iommu, Qt::Key_Space);
        QTRY_VERIFY(subDetail->isVisible());
        QTest::keyClick(iommu, Qt::Key_Return);
        QTRY_VERIFY(!subDetail->isVisible());
        const QSize tpmSize = rows[1]->size();
        rows[0]->header()->setFocus(Qt::TabFocusReason);
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
        QCOMPARE(focusName(window), u"row 1"_s);
        QTest::keyClick(tpm, Qt::Key_Space);
        QCOMPARE(rows[1]->size(), tpmSize);

        // The focus is drawn along the row's top edge.
        const auto topEdge = [tpm] {
            const QImage image = tpm->grab().toImage();
            return image.pixel(image.width() / 2, 1);
        };
        const QRgb focused = topEdge();
        QTest::keyClick(tpm, Qt::Key_Tab);
        QCOMPARE(focusName(window), u"row 2"_s);
        QVERIFY(topEdge() != focused);

        // For screen readers, a row is a list item named for what it shows, and one with sub-checks
        // says whether it's expanded and can be toggled.
        QAccessibleInterface *row = QAccessible::queryAccessibleInterface(iommu);
        QVERIFY(row);
        QCOMPARE(row->role(), QAccessible::ListItem);
        QCOMPARE(row->text(QAccessible::Name), u"IOMMU: Fail. iommu.passthrough=0 isn't on the kernel command line"_s);
        QVERIFY(row->state().focusable);
        QVERIFY(row->state().expandable && row->state().collapsed && !row->state().expanded);
        QAccessibleActionInterface *actions = row->actionInterface();
        QVERIFY(actions && actions->actionNames().contains(QAccessibleActionInterface::toggleAction()));
        actions->doAction(QAccessibleActionInterface::toggleAction());
        QTRY_VERIFY(subDetail->isVisible());
        QVERIFY(row->state().expanded && !row->state().collapsed);

        QAccessibleInterface *kexec = QAccessible::queryAccessibleInterface(rows[6]->header());
        QCOMPARE(kexec->text(QAccessible::Name), u"Kexec disabled: Fail. Kexec is allowed"_s);
        QVERIFY(!kexec->state().expandable);
        QVERIFY(!kexec->actionInterface()->actionNames().contains(QAccessibleActionInterface::toggleAction()));
    }

    void mnemonicsWhileAltIsHeld()
    {
        // Under Fusion, as on GNOME, About's Close is underlined only while Alt is held.
        const QString style = QApplication::style()->name();
        QApplication::setStyle(u"Fusion"_s);
        adjustFusionStyle();
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        // The rest of the app still sees Fusion.
        QVERIFY(hasStyle(&window, u"fusion"));

        button(window, u"About"_s)->click();
        auto *about = window.findChild<QMessageBox *>();
        QVERIFY(about);
        QTRY_VERIFY(about->isVisible());
        QAbstractButton *close = about->button(QMessageBox::Close);
        close->setText(u"&Close"_s); // GNOME's name for it. Offscreen has no mnemonic.
        const auto underlined = [close] {
            return close->style()->styleHint(QStyle::SH_UnderlineShortcut, nullptr, close) != 0;
        };
        QVERIFY(!underlined());
        const QImage plain = close->grab().toImage();

        QTest::keyPress(close, Qt::Key_Alt);
        QVERIFY(underlined());
        QVERIFY(close->grab().toImage() != plain);
        QTest::keyRelease(close, Qt::Key_Alt);
        QVERIFY(!underlined());
        QCOMPARE(close->grab().toImage(), plain);

        // Released in another app, as after Alt+Tab.
        QTest::keyPress(close, Qt::Key_Alt);
        QEvent inactive(QEvent::ApplicationStateChange);
        QCoreApplication::sendEvent(qApp, &inactive);
        QVERIFY(!underlined());

        about->close();
        QApplication::setStyle(style);
    }

    void failedAdminRead()
    {
        // pkexec's errors can run to several lines. The message shows the first.
        QTemporaryDir bin;
        QFile pkexec(bin.filePath(u"pkexec"_s));
        QVERIFY(pkexec.open(QIODevice::WriteOnly));
        pkexec.write("#!/bin/sh\nprintf 'First line\\n\\nThis incident has been reported.\\n' >&2\nexit 1\n");
        pkexec.close();
        QVERIFY(pkexec.setPermissions(pkexec.permissions() | QFileDevice::ExeOwner));

        MainWindow window(HostAccess(HostAccess::Transport::Shell, {u"/usr/bin/env"_s, u"PATH=%1:/usr/bin:/bin"_s.arg(bin.path())}));
        window.show();
        window.runChecks(true);
        QTRY_VERIFY(finished(window));
        QCOMPARE(message(window), u"Admin read failed: First line"_s);
    }

    void gnomeToolTips()
    {
        // Fusion's tooltips on GNOME, in the colours of the app's lists in light and dark, with a
        // border of the text colour.
        qputenv("XDG_CURRENT_DESKTOP", "GNOME");
        const QString style = QApplication::style()->name();
        const QPalette platform = QApplication::palette();
        QApplication::setStyle(u"Fusion"_s);
        adjustFusionStyle();
        applyColorScheme(Qt::ColorScheme::Dark);
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));

        QToolTip::showText(window.mapToGlobal(QPoint(20, 20)), u"Tooltip"_s, &window);
        QWidget *tip = nullptr;
        QTRY_VERIFY((tip = toolTip()) && tip->isVisible());
        const auto check = [tip] {
            const QImage image = tip->grab().toImage();
            const int middle = image.height() / 2;
            QCOMPARE(image.pixelColor(1, middle), QApplication::palette().color(QPalette::Base));
            QCOMPARE(image.pixelColor(0, middle), QApplication::palette().color(QPalette::Text));
        };
        check();
        QCOMPARE(QToolTip::palette().color(QPalette::ToolTipBase), QColor(0x1e, 0x1e, 0x1e));
        screenshot(*tip, u"tooltip-gnome-dark"_s);
        applyColorScheme(Qt::ColorScheme::Light);
        check();
        screenshot(*tip, u"tooltip-gnome-light"_s);
        QToolTip::hideText();

        QApplication::setPalette(platform);
        QApplication::setStyle(style);
        qunsetenv("XDG_CURRENT_DESKTOP");
    }

    void menuBar()
    {
        // The menu bar is only shown as a global menu. Offscreen has none, so it stays hidden, and
        // its shortcuts work anyway (F5 in runAndElevate).
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        auto *bar = window.findChild<QMenuBar *>();
        QVERIFY(bar);
        QVERIFY(!bar->isNativeMenuBar());
        QVERIFY(!bar->isVisible());

        const auto texts = [](const QList<QAction *> &actions) {
            QStringList list;
            for (const QAction *action : actions) {
                list.append(action->text());
            }
            return list;
        };
        const QList<QAction *> menus = bar->actions();
        QCOMPARE(texts(menus), (QStringList{u"&File"_s, u"&Edit"_s, u"&Help"_s}));
        const QList<QAction *> file = menus[0]->menu()->actions();
        const QList<QAction *> edit = menus[1]->menu()->actions();
        const QList<QAction *> help = menus[2]->menu()->actions();
        QCOMPARE(texts(file), (QStringList{u"Run &Again"_s, u"Run &Full Check…"_s, QString(), u"&Quit"_s}));
        QCOMPARE(texts(edit), (QStringList{u"Copy Report as &Text"_s, u"Copy Report as &JSON"_s}));
        QCOMPARE(texts(help), QStringList{u"&About EACheck"_s});
        QAction *runAgain = file[0];
        QAction *runFull = file[1];
        QAction *quit = file[3];
        QCOMPARE(runAgain->shortcut(), QKeySequence(Qt::Key_F5));
        QCOMPARE(quit->shortcut(), QKeySequence(QKeySequence::Quit));
        QVERIFY(!runAgain->icon().isNull() && !edit[0]->icon().isNull());

        // During a run there's nothing to copy, and no second run.
        window.runChecks(false);
        for (const QAction *action : {runAgain, runFull, edit[0], edit[1]}) {
            QVERIFY2(!action->isEnabled(), qPrintable(action->text()));
        }
        QTRY_VERIFY(finished(window));
        QVERIFY(runAgain->isEnabled());
        // Run Full Check is there while the message is.
        QVERIFY(runFull->isEnabled());

        edit[0]->trigger();
        QVERIFY(QGuiApplication::clipboard()->text().startsWith(u"EACheck "_s));
        edit[1]->trigger();
        QCOMPARE(QJsonDocument::fromJson(QGuiApplication::clipboard()->text().toUtf8()).object().value(u"checks"_s).toArray().size(), 8);

        runFull->trigger();
        QVERIFY(!runFull->isEnabled());
        QTRY_VERIFY(finished(window));
        QVERIFY(!runFull->isEnabled());
        QVERIFY(!window.findChild<MessageBar *>()->button()->isVisible());

        help[0]->trigger();
        auto *about = window.findChild<QMessageBox *>();
        QVERIFY(about);
        QTRY_VERIFY(about->isVisible());
        about->close();

        // Offscreen has no key for QKeySequence::Quit, so trigger it.
        quit->trigger();
        QTRY_VERIFY(!window.isVisible());
    }

    void breezeWithoutPlasma()
    {
        // The AppImage on Plasma: Breeze icons under Fusion, with nothing to recolour them. Before
        // darkColourScheme, which replaces Adwaita, after which Breeze always follows the palette.
        const QString style = QApplication::style()->name();
        const QPalette palette = QApplication::palette();
        QApplication::setStyle(u"Fusion"_s);
        QIcon::setThemeName(u"breeze"_s);
        QApplication::setPalette(breezeDarkPalette());
        syncIconThemes();
        QCOMPARE(QIcon::themeName(), u"breeze-dark"_s);
        QApplication::setPalette(QApplication::style()->standardPalette());
        syncIconThemes();
        QCOMPARE(QIcon::themeName(), u"breeze"_s);

        QApplication::setPalette(palette);
        QApplication::setStyle(style);
        QIcon::setThemeName(u"breeze"_s);
    }

    void darkColourScheme()
    {
        // GNOME: Adwaita is replaced by Breeze. With a dark palette that has to be breeze-dark, or
        // the glyphs are dark on dark. Switch at runtime too, as when the desktop's colour scheme
        // changes while the app runs.
        const QString theme = QIcon::themeName();
        const QPalette palette = QApplication::palette();
        QApplication::setStyle(u"Fusion"_s);
        QIcon::setThemeName(u"Adwaita"_s);
        QIcon::setFallbackThemeName(u"breeze"_s);
        QApplication::setPalette(breezeDarkPalette());

        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.runChecks(false);
        QToolButton *copy = copyButton(window);
        QTRY_VERIFY(finished(window));
        screenshot(window, u"mainwindow-dark"_s);
        QCOMPARE(QIcon::fallbackThemeName(), u"breeze-dark"_s);
        QCOMPARE(QIcon::themeName(), u"breeze-dark"_s);
        QVERIFY(glyphLightness(copy->icon()) > 128);

        QApplication::setPalette(QApplication::style()->standardPalette());
        QTRY_COMPARE(QIcon::fallbackThemeName(), u"breeze"_s);
        QCOMPARE(QIcon::themeName(), u"breeze"_s);
        QVERIFY(glyphLightness(copy->icon()) < 128);
        QApplication::setPalette(breezeDarkPalette());
        QTRY_COMPARE(QIcon::fallbackThemeName(), u"breeze-dark"_s);
        QVERIFY(glyphLightness(copy->icon()) > 128);

        QApplication::setPalette(palette);
        QIcon::setThemeName(theme);
    }

    void yaruIsReplaced()
    {
        // Ubuntu's Yaru, in any accent colour, is replaced by Breeze like Adwaita.
        const QString theme = QIcon::themeName();
        const QString breeze = isDarkPalette(QApplication::palette()) ? u"breeze-dark"_s : u"breeze"_s;
        for (const QString &yaru : {u"Yaru"_s, u"Yaru-blue-dark"_s}) {
            QIcon::setThemeName(yaru);
            syncIconThemes();
            QCOMPARE(QIcon::themeName(), breeze);
        }
        QIcon::setThemeName(theme);
    }

    void gnomeThemesWithoutBreeze_data()
    {
        QTest::addColumn<QString>("theme");
        QTest::newRow("Adwaita") << u"Adwaita"_s;
        QTest::newRow("Yaru") << u"Yaru-blue"_s;
    }

    void gnomeThemesWithoutBreeze()
    {
        // A native build on GNOME or Ubuntu: the verdict and status icons are the bundled ones, and
        // the rows' arrows the style's, not the theme's.
        QFETCH(QString, theme);
        const QString previous = QIcon::themeName();
        const QStringList paths = QIcon::themeSearchPaths();
        QIcon::setThemeSearchPaths({});
        QIcon::setThemeName(theme);
        syncIconThemes();
        QCOMPARE(QIcon::themeName(), theme);
        QVERIFY(verdictIcon(Verdict::NotReady).name().isEmpty());
        QVERIFY(!verdictIcon(Verdict::NotReady).pixmap(48).isNull());
        QVERIFY(statusIcon(CheckStatus::Fail).name().isEmpty());
        CheckRow row(u"IOMMU"_s);
        QCOMPARE(row.findChild<QToolButton *>()->arrowType(), Qt::RightArrow);
        QIcon::setThemeSearchPaths(paths);
        QIcon::setThemeName(previous);
    }

    void breezeLinesAndArrows()
    {
        // With every style, the separators and the rows' arrows look as Breeze draws them: a 1 px
        // line, and chevrons rather than Fusion's triangles.
        const QString style = QApplication::style()->name();
        QApplication::setStyle(u"Fusion"_s);
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));

        const QList<QWidget *> lines = window.findChildren<QWidget *>(u"separator"_s);
        QCOMPARE(lines.size(), 2);
        const QImage image = window.grab().toImage();
        const QColor windowColour = window.palette().color(QPalette::Window);
        const QColor text = window.palette().color(QPalette::WindowText);
        for (const QWidget *line : lines) {
            QCOMPARE(line->height(), 1);
            const QColor drawn = image.pixelColor(line->geometry().center());
            QVERIFY(qAbs(drawn.red() - (windowColour.red() * 4 + text.red()) / 5) <= 1);
        }

        QToolButton *arrow = window.findChildren<CheckRow *>().at(4)->findChild<QToolButton *>();
        QCOMPARE(arrow->arrowType(), Qt::NoArrow);
        QCOMPARE(arrow->icon().name(), u"arrow-right"_s);
        arrow->click();
        QCOMPARE(arrow->icon().name(), u"arrow-down"_s);
        screenshot(window, u"mainwindow-breeze-lines"_s);
        QApplication::setStyle(style);
    }

    void desktopAsksForDark()
    {
        // GNOME's dark style: the platform theme reports dark and keeps a light palette.
        const QColor lightWindow = QApplication::palette().color(QPalette::Window);
        QVERIFY(!isDarkPalette(QApplication::palette()));

        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));

        // The About box is open while the desktop switches. Its links follow.
        button(window, u"About"_s)->click();
        auto *about = window.findChild<QMessageBox *>();
        QVERIFY(about);
        QTRY_VERIFY(about->isVisible());
        auto *aboutText = about->findChild<QLabel *>(u"qt_msgbox_label"_s);
        QVERIFY(aboutText);

        applyColorScheme(Qt::ColorScheme::Dark);
        QVERIFY(isDarkPalette(QApplication::palette()));
        QTRY_VERIFY(isDarkPalette(window.palette()));
        QTRY_COMPARE(QIcon::fallbackThemeName(), u"breeze-dark"_s);
        screenshot(window, u"mainwindow-gnome-dark"_s);
        QTRY_VERIFY(hasColour(aboutText->grab().toImage(), QApplication::palette().color(QPalette::Link)));

        applyColorScheme(Qt::ColorScheme::Light);
        QCOMPARE(QApplication::palette().color(QPalette::Window), lightWindow);
        QTRY_COMPARE(QIcon::fallbackThemeName(), u"breeze"_s);
        QTRY_VERIFY(hasColour(aboutText->grab().toImage(), QApplication::palette().color(QPalette::Link)));

        // The links follow the box's own colours, such as the accent the window gets in light.
        QPalette accentLinks = about->palette();
        accentLinks.setColor(QPalette::Link, QColor(0xc8, 0x00, 0x88));
        about->setPalette(accentLinks);
        QTRY_VERIFY(hasColour(aboutText->grab().toImage(), QColor(0xc8, 0x00, 0x88)));
        about->close();
    }

    void gtkPaletteGetsListColours()
    {
        // Qt's GTK plugin gives Base the window's colour, and dims text in an unfocused window except
        // in labels, which get a palette of their own. The test sets such palettes on the app.
        qputenv("XDG_CURRENT_DESKTOP", "GNOME");
        const QPalette platform = QApplication::palette();
        QPalette gtk = platform;
        gtk.setColor(QPalette::Base, gtk.color(QPalette::Window));
        gtk.setColor(QPalette::Inactive, QPalette::WindowText, Qt::gray);
        QApplication::setPalette(gtk);
        const QColor text = gtk.color(QPalette::Active, QPalette::WindowText);
        QPalette gtkLabel = gtk;
        gtkLabel.setColor(QPalette::Inactive, QPalette::WindowText, text);
        QApplication::setPalette(gtkLabel, "QLabel");

        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));

        // GNOME's light style: libadwaita's sidebar grey around a white list, and no dimmed text.
        QCOMPARE(window.palette().color(QPalette::Window), QColor(0xeb, 0xeb, 0xed));
        QCOMPARE(window.palette().color(QPalette::Base), QColor(0xff, 0xff, 0xff));
        QCOMPARE(window.findChild<QToolButton *>()->palette().color(QPalette::Inactive, QPalette::WindowText), text);
        screenshot(window, u"mainwindow-gnome-light"_s);
        // Set on the window, not the app, which would replace the plugin's palette for labels.
        QCOMPARE(QApplication::palette().color(QPalette::Window), gtk.color(QPalette::Window));
        QCOMPARE(QApplication::palette("QLabel").color(QPalette::Inactive, QPalette::WindowText), text);

        button(window, u"About"_s)->click();
        auto *about = window.findChild<QMessageBox *>();
        QVERIFY(about);
        QTRY_VERIFY(about->isVisible());
        QCOMPARE(about->palette().color(QPalette::Window), QColor(0xeb, 0xeb, 0xed));
        about->close();

        // The dark style uses the app's dark palette, and the window's own colours go.
        applyColorScheme(Qt::ColorScheme::Dark);
        QTRY_VERIFY(isDarkPalette(window.palette()));
        QCOMPARE(window.palette().resolveMask(), 0);
        applyColorScheme(Qt::ColorScheme::Light);
        QTRY_COMPARE(window.palette().color(QPalette::Window), platform.color(QPalette::Window));

        // A dark GTK theme gives lists the window's colour too, so the dark palette replaces it.
        QPalette gtkDark = breezeDarkPalette();
        gtkDark.setColor(QPalette::Base, gtkDark.color(QPalette::Window));
        QApplication::setPalette(gtkDark);
        applyColorScheme(Qt::ColorScheme::Dark);
        QVERIFY(QApplication::palette().color(QPalette::Base).lightness() < QApplication::palette().color(QPalette::Window).lightness());
        applyColorScheme(Qt::ColorScheme::Light);
        QCOMPARE(QApplication::palette().color(QPalette::Window), platform.color(QPalette::Window));
        qunsetenv("XDG_CURRENT_DESKTOP");
    }

    void kdeThemeGetsInactiveHighlight()
    {
        // Qt's own KDE theme, as in the AppImage on Plasma: Fusion, and the same highlight for an
        // unfocused window. The window gets 29% of it over Breeze Light's window colour.
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        const QString style = QApplication::style()->name();
        const QPalette platform = QApplication::palette();
        QApplication::setStyle(u"Fusion"_s);
        QPalette kde = platform;
        kde.setColor(QPalette::Window, QColor(239, 240, 241));
        kde.setColor(QPalette::Highlight, QColor(61, 174, 233));
        QApplication::setPalette(kde);

        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QCOMPARE(window.palette().color(QPalette::Inactive, QPalette::Highlight), QColor(187, 221, 239));
        QCOMPARE(window.palette().color(QPalette::Active, QPalette::Highlight), QColor(61, 174, 233));
        QCOMPARE(window.palette().color(QPalette::Inactive, QPalette::HighlightedText), kde.color(QPalette::Inactive, QPalette::WindowText));
        // Set on the window, so the app's palette keeps the theme's.
        QCOMPARE(QApplication::palette().color(QPalette::Inactive, QPalette::Highlight), QColor(61, 174, 233));

        QApplication::setPalette(platform);
        QApplication::setStyle(style);
        qunsetenv("XDG_CURRENT_DESKTOP");
    }

    void infoIconFollowsAccent()
    {
        // Breeze icons under Fusion, as in the AppImage: nothing recolours Breeze's information icon,
        // so the message bar draws it in the accent. Other icon themes keep their own.
        const QString style = QApplication::style()->name();
        const QPalette platform = QApplication::palette();
        QApplication::setStyle(u"Fusion"_s);

        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));
        auto *icon = window.findChild<MessageBar *>()->findChild<IconWidget *>();
        // Inside the square, beside the "i".
        const QPoint inside(icon->width() / 4, icon->height() / 2);
        const auto drawn = [&] {
            return icon->grab().toImage().pixelColor(inside);
        };

        // An accent picked while the app runs.
        const QColor green(49, 156, 35);
        QPalette accent = platform;
        accent.setColor(QPalette::Highlight, green);
        QApplication::setPalette(accent);
        QTRY_COMPARE(drawn(), green);

        const QColor red(218, 68, 83);
        QIcon::setThemeName(u"hicolor"_s);
        accent.setColor(QPalette::Highlight, red);
        QApplication::setPalette(accent);
        QTRY_VERIFY(drawn() != green);
        QVERIFY(drawn() != red);

        QIcon::setThemeName(u"breeze"_s);
        QApplication::setPalette(platform);
        QApplication::setStyle(style);
    }

    void rowsLayOutAtOnce()
    {
        // A row that expands or collapses is laid out with the list before anything is drawn.
        // Otherwise a collapsed row keeps its height for a frame, its text stretched into it.
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));
        // Short, so that expanding makes the list scroll.
        window.resize(window.width(), 300);
        QTRY_VERIFY(window.height() == 300);

        const QList<CheckRow *> rows = window.findChildren<CheckRow *>();
        QLabel *iommuTitle = rows[4]->findChildren<QLabel *>().constFirst();
        const auto geometry = [&] {
            QList<QRect> rects{rows[0]->parentWidget()->geometry(), iommuTitle->geometry()};
            for (const CheckRow *row : rows) {
                rects.append(row->geometry());
            }
            return rects;
        };
        for (int i = 0; i < 2; ++i) {
            QTest::mouseClick(iommuTitle, Qt::LeftButton);
            const QList<QRect> atClick = geometry();
            QTest::qWait(50);
            QCOMPARE(geometry(), atClick);
        }
    }

    void animations()
    {
        // Three times slower than normal, so each animation is still running when it's checked.
        constexpr qreal slow = 3;
        Motion::overrideFactor(slow);
        // The IOMMU row passes here, so it has no detail of its own to slide while its sub-checks do.
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, QStringLiteral(EACHECK_FIXTURES_DIR) + u"/fedora-ready"_s));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        QPushButton *runFull = window.findChild<MessageBar *>()->button();
        Revealer *bar = messageReveal(window);
        QVERIFY(bar);
        auto *reveal = bar->findChild<QVariantAnimation *>();
        QVERIFY(reveal);
        bool slid = false;
        connect(reveal, &QAbstractAnimation::stateChanged, this, [&](QAbstractAnimation::State state) {
            slid = slid || state == QAbstractAnimation::Running;
        });
        window.runChecks(false);
        QTRY_VERIFY(finished(window));
        // The message slides in. Whether it's still moving isn't checked: the first paint after the
        // checks can take longer than the slide on a busy CI runner, and the animation then ends at
        // its next step.
        QVERIFY(slid);
        QCOMPARE(reveal->duration(), int(Motion::Long * slow));
        QTRY_COMPARE(bar->progress(), 1.0);

        // The IOMMU row's sub-checks slide open and closed. The row's height changes in steps, and
        // its title stays where it is, not stretched into the new height. The arrow turns.
        CheckRow *row = window.findChildren<CheckRow *>().at(4);
        QLabel *title = row->findChildren<QLabel *>().constFirst();
        QToolButton *arrow = row->findChild<QToolButton *>();
        const QRect titleGeometry = title->geometry();
        const int collapsed = row->height();
        const auto slide = [&](const QString &endArrow) {
            QList<int> heights{row->height()};
            bool turning = false;
            QElapsedTimer timer;
            timer.start();
            while (arrow->icon().name() != endArrow && timer.elapsed() < Motion::Long * slow * 3) {
                QTest::qWait(10);
                heights.append(row->height());
                turning = turning || arrow->icon().name().isEmpty(); // drawn turned, not a theme icon
                // Its width can change, when the list grows a scroll bar.
                if (title->y() != titleGeometry.y() || title->height() != titleGeometry.height()) {
                    return QList<int>();
                }
            }
            heights.append(row->height());
            return turning ? heights : QList<int>();
        };
        arrow->click();
        const QList<int> opening = slide(u"arrow-down"_s);
        QVERIFY(!opening.isEmpty());
        QVERIFY(std::is_sorted(opening.begin(), opening.end()));
        QVERIFY(QSet<int>(opening.begin(), opening.end()).size() > 3);
        QVERIFY(opening.constLast() > collapsed);
        QTest::mouseClick(title, Qt::LeftButton);
        const QList<int> closing = slide(u"arrow-right"_s);
        QVERIFY(!closing.isEmpty());
        QVERIFY(std::is_sorted(closing.rbegin(), closing.rend()));
        QCOMPARE(closing.constLast(), collapsed);
        QVERIFY(!row->findChildren<QLabel *>().constLast()->isVisible());

        // "Copied" fades in over the button as it was, and back.
        QToolButton *copy = copyButton(window);
        copy->click();
        QCOMPARE(copy->text(), u"Copied"_s);
        QVERIFY(copy->findChild<QWidget *>(u"eacheck-cross-fade"_s));
        QTRY_VERIFY(!copy->findChild<QWidget *>(u"eacheck-cross-fade"_s));

        // After the full check nothing needs admin, so the message slides out. Its button can't be
        // clicked while it does.
        runFull->click();
        QTRY_VERIFY(finished(window));
        QVERIFY(bar->isVisible() && bar->progress() > 0);
        QVERIFY(!runFull->isEnabled());
        QTRY_VERIFY(!bar->isVisible());
        Motion::overrideFactor(0);
    }

    void scrollBar()
    {
        // Fusion's own scroll bar is out of place on GNOME. Other styles keep theirs.
        const QString style = QApplication::style()->name();
        const QPalette palette = QApplication::palette();
        QApplication::setStyle(u"Fusion"_s);

        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));
        screenshot(window, u"mainwindow-fusion"_s);
        // The rows fit at the default size, so make the window short enough to need the bar.
        window.resize(window.width(), 300);
        QScrollBar *bar = window.findChild<QScrollArea *>()->verticalScrollBar();
        QTRY_VERIFY(bar->isVisible());
        QCOMPARE(bar->sizeHint().width(), 12);
        const QString lightSheet = bar->styleSheet();

        // The handle's colour follows the palette, as when the desktop switches to dark.
        QApplication::setPalette(breezeDarkPalette());
        QTRY_VERIFY(bar->styleSheet() != lightSheet);
        QVERIFY(bar->styleSheet().contains(QColor(0xfc, 0xfc, 0xfc).name().mid(1)));
        QApplication::setPalette(palette);

        QApplication::setStyle(u"Windows"_s);
        QTRY_VERIFY(bar->styleSheet().isEmpty());
        QVERIFY(bar->sizeHint().width() != 12);

        QApplication::setStyle(style);
    }

    void touch()
    {
        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));
        window.resize(window.width(), 300);
        QWidget *viewport = window.findChild<QScrollArea *>()->viewport();
        QScrollBar *bar = window.findChild<QScrollArea *>()->verticalScrollBar();
        QTRY_VERIFY(bar->isVisible());
        static QPointingDevice *screen = QTest::createTouchDevice();
        CheckRow *row = window.findChildren<CheckRow *>().constFirst();
        QLabel *title = row->findChildren<QLabel *>().constFirst();
        QLabel *detail = row->findChild<QLabel *>(u"detail"_s);
        QVERIFY(detail->isVisible());
        QWidget *header = title->parentWidget();
        QToolButton *arrow = row->findChild<QToolButton *>();
        const auto expanded = [&] {
            return row->findChildren<QLabel *>().constLast()->isVisible();
        };
        const auto at = [&](QWidget *widget) {
            return widget->mapTo(&window, widget->rect().center());
        };
        const auto tap = [&](QPoint point) {
            QTest::touchEvent(&window, screen).press(0, point);
            QTest::touchEvent(&window, screen).release(0, point);
        };
        // 150 px in 150 ms, then the finger lifts.
        const auto drag = [&](QPoint point, int dy) {
            QTest::touchEvent(&window, screen).press(0, point);
            for (int i = 0; i < 15; ++i) {
                QTest::qWait(10);
                point.ry() += dy / 15;
                QTest::touchEvent(&window, screen).move(0, point);
            }
            QTest::touchEvent(&window, screen).release(0, point);
        };

        // A tap on the row or its arrow expands and collapses it, as a click does. It leaves no
        // hover behind, which the mouse does. While the row is open, its detail is with a
        // sub-check, so the tap that closes it goes to the title.
        const QImage plain = header->grab().toImage();
        for (QWidget *target : {static_cast<QWidget *>(title), static_cast<QWidget *>(detail), static_cast<QWidget *>(arrow)}) {
            tap(at(target));
            QTRY_VERIFY(expanded());
            tap(at(target == detail ? title : target));
            QTRY_VERIFY(!expanded());
            QCOMPARE(header->grab().toImage(), plain);
        }
        // Qt drops a move to the spot the pointer is already at, so move next to it.
        QTest::mouseMove(title, title->rect().center() + QPoint(4, 0));
        QTRY_VERIFY(header->grab().toImage() != plain);
        QTest::mouseMove(&window, QPoint(1, 1));
        QTRY_COMPARE(header->grab().toImage(), plain);

        // A finger drags the list. Starting on a row or its arrow doesn't toggle the row, though the
        // finger lifts over the same spot.
        for (QWidget *start : {static_cast<QWidget *>(title), static_cast<QWidget *>(arrow)}) {
            bar->setValue(0);
            drag(at(start), -150);
            QTRY_VERIFY(bar->value() >= 140);
            QVERIFY(!expanded());
            QTRY_COMPARE(QScroller::scroller(viewport)->state(), QScroller::Inactive);
        }

        // A tap while the list still moves stops it and does nothing else. QScroller stops it for
        // a tap held 100 ms. A quicker one only slows it.
        bar->setValue(0);
        drag(at(title), -150);
        QCOMPARE(QScroller::scroller(viewport)->state(), QScroller::Scrolling);
        const QPoint middle = at(viewport);
        QTest::touchEvent(&window, screen).press(0, middle);
        const int stopped = bar->value();
        QVERIFY(stopped < bar->maximum());
        QTest::qWait(150);
        QTest::touchEvent(&window, screen).release(0, middle);
        QTest::qWait(100);
        QCOMPARE(bar->value(), stopped);
        const auto rowAt = [&](QPoint point) {
            QWidget *widget = window.childAt(point);
            while (widget && !qobject_cast<CheckRow *>(widget)) {
                widget = widget->parentWidget();
            }
            return qobject_cast<CheckRow *>(widget);
        };
        CheckRow *tapped = rowAt(middle);
        QVERIFY(tapped && tapped->findChild<QToolButton *>()->isVisible());
        QVERIFY(!tapped->findChildren<QLabel *>().constLast()->isVisible());

        // The mouse doesn't drag it.
        bar->setValue(0);
        QPoint point = at(title);
        QTest::mousePress(&window, Qt::LeftButton, {}, point);
        for (int i = 0; i < 15; ++i) {
            point.ry() -= 10;
            QTest::mouseMove(&window, point, 10);
        }
        QTest::mouseRelease(&window, Qt::LeftButton, {}, point);
        QTest::qWait(100);
        QCOMPARE(bar->value(), 0);
    }

    void fusionOnPlasmaLooksLikeBreeze()
    {
        // The AppImage on Plasma: Fusion, with Breeze's margins, row hover and scroll bar colours.
        qputenv("XDG_CURRENT_DESKTOP", "KDE");
        const QString style = QApplication::style()->name();
        const QPalette platform = QApplication::palette();
        QApplication::setStyle(u"Fusion"_s);
        const QColor highlight(61, 174, 233);
        QPalette kde = platform;
        kde.setColor(QPalette::Base, Qt::white);
        kde.setColor(QPalette::Highlight, highlight);
        QApplication::setPalette(kde);

        MainWindow window(HostAccess(HostAccess::Transport::Direct, {}, m_fixture));
        window.show();
        QVERIFY(QTest::qWaitForWindowExposed(&window));
        window.runChecks(false);
        QTRY_VERIFY(finished(window));

        // 10 px around the window's contents and 6 px inside, where Fusion has 9 for both. The
        // list's 4 px and a row's 6 line the arrows up with the banner's icon. The arrow has 6 px
        // around its icon, as Breeze's tool buttons do.
        QCOMPARE(window.findChild<SummaryBanner *>()->layout()->contentsMargins(), QMargins(10, 10, 10, 10));
        const QList<CheckRow *> rows = window.findChildren<CheckRow *>();
        QLabel *title = rows[4]->findChildren<QLabel *>().constFirst();
        QWidget *header = title->parentWidget();
        QCOMPARE(header->layout()->contentsMargins(), QMargins(6, 6, 6, 6));
        QCOMPARE(rows[4]->parentWidget()->layout()->contentsMargins(), QMargins(4, 4, 4, 4));
        const int arrow = window.style()->pixelMetric(QStyle::PM_SmallIconSize) + 12;
        QCOMPARE(rows[4]->findChild<QToolButton *>()->size(), QSize(arrow, arrow));

        // Breeze's hover: 30% of the highlight over the list, in a line of it at 80%.
        QTest::mouseMove(title);
        QTRY_VERIFY(header->underMouse());
        screenshot(window, u"mainwindow-plasma-hover"_s);
        const QImage image = window.grab().toImage();
        const int middle = header->height() / 2;
        const QColor fill = image.pixelColor(header->mapTo(&window, QPoint(header->width() - 6, middle)));
        const auto mix = [](int base, int colour) {
            return base + (colour - base) * 0.3;
        };
        QVERIFY(std::abs(fill.red() - mix(255, highlight.red())) <= 1);
        QVERIFY(std::abs(fill.green() - mix(255, highlight.green())) <= 1);
        QVERIFY(std::abs(fill.blue() - mix(255, highlight.blue())) <= 1);
        const QColor line = image.pixelColor(header->mapTo(&window, QPoint(header->width() - 3, middle)));
        QVERIFY(line.red() < fill.red() - 40);

        // The scroll bar's handle is half the highlight under the pointer, and 35% of it while the
        // list has focus.
        window.resize(window.width(), 300);
        QScrollArea *scroll = window.findChild<QScrollArea *>();
        QScrollBar *bar = scroll->verticalScrollBar();
        QTRY_VERIFY(bar->isVisible());
        QColor hover = highlight;
        hover.setAlphaF(0.5);
        QVERIFY(bar->styleSheet().contains(hover.name(QColor::HexArgb)));
        QColor focused = highlight;
        focused.setAlphaF(0.35);
        window.activateWindow();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        scroll->setFocus();
        QTRY_VERIFY(bar->styleSheet().contains(focused.name(QColor::HexArgb)));
        button(window, u"About"_s)->setFocus();
        QTRY_VERIFY(!bar->styleSheet().contains(focused.name(QColor::HexArgb)));

        QApplication::setPalette(platform);
        QApplication::setStyle(style);
        qunsetenv("XDG_CURRENT_DESKTOP");
    }

private:
    static bool hasColour(const QImage &image, const QColor &colour)
    {
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                if (image.pixelColor(x, y).rgb() == colour.rgb()) {
                    return true;
                }
            }
        }
        return false;
    }

    // Breeze Dark's main colours.
    static QPalette breezeDarkPalette()
    {
        QPalette p(QColor(0x31, 0x36, 0x3b), QColor(0x20, 0x23, 0x26));
        p.setColor(QPalette::WindowText, QColor(0xfc, 0xfc, 0xfc));
        p.setColor(QPalette::Text, QColor(0xfc, 0xfc, 0xfc));
        p.setColor(QPalette::ButtonText, QColor(0xfc, 0xfc, 0xfc));
        p.setColor(QPalette::Base, QColor(0x14, 0x16, 0x18));
        p.setColor(QPalette::PlaceholderText, QColor(0xa1, 0xa9, 0xb1));
        return p;
    }

    // Average lightness of an icon's opaque pixels.
    static int glyphLightness(const QIcon &icon)
    {
        const QImage image = icon.pixmap(16).toImage();
        qint64 sum = 0;
        qint64 count = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x) {
                const QColor c = image.pixelColor(x, y);
                if (c.alpha() > 128) {
                    sum += c.lightness();
                    ++count;
                }
            }
        }
        return count > 0 ? int(sum / count) : -1;
    }
};

QTEST_MAIN(TestMainWindow)
#include "tst_mainwindow.moc"
