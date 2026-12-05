// SPDX-License-Identifier: GPL-3.0-or-later
#include "Style.h"

#include "ColorScheme.h"
#include "Desktop.h"

#include <QApplication>
#include <QKeyEvent>
#include <QProxyStyle>
#include <QStyleFactory>
#include <QStyleOption>
#include <qdrawutil.h>

using namespace Qt::StringLiterals;

namespace
{
class AdjustedFusion : public QProxyStyle
{
public:
    AdjustedFusion()
        : QProxyStyle(QStyleFactory::create(u"Fusion"_s))
    {
        qApp->installEventFilter(this);
    }

    void drawPrimitive(PrimitiveElement element, const QStyleOption *option, QPainter *painter, const QWidget *widget) const override
    {
        // Off KDE, where tooltips have libadwaita's colours (ColorScheme.h), also its faint border:
        // a tenth of the text colour, where Fusion's is all of it.
        if (element == PE_PanelTipLabel && !isKde()) {
            const QBrush fill = option->palette.toolTipBase();
            qDrawPlainRect(painter, option->rect, mixColours(fill.color(), option->palette.color(QPalette::ToolTipText), 0.1), 1, &fill);
            return;
        }
        QProxyStyle::drawPrimitive(element, option, painter, widget);
    }

    int styleHint(StyleHint hint, const QStyleOption *option, const QWidget *widget, QStyleHintReturn *returnData) const override
    {
        if (hint == SH_UnderlineShortcut) {
            return m_altHeld ? 1 : 0;
        }
        return QProxyStyle::styleHint(hint, option, widget, returnData);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::KeyPress:
        case QEvent::KeyRelease:
            if (static_cast<const QKeyEvent *>(event)->key() == Qt::Key_Alt) {
                setAltHeld(event->type() == QEvent::KeyPress);
            }
            break;
        case QEvent::ApplicationStateChange:
            // As after Alt+Tab, when the release goes to another app.
            setAltHeld(false);
            break;
        default:
            break;
        }
        return QProxyStyle::eventFilter(watched, event);
    }

private:
    void setAltHeld(bool held)
    {
        if (held == m_altHeld) {
            return;
        }
        m_altHeld = held;
        const QWidgetList windows = QApplication::topLevelWidgets();
        for (QWidget *window : windows) {
            window->update();
        }
    }

    bool m_altHeld = false;
};
} // namespace

void adjustFusionStyle()
{
    if (styleName(QApplication::style()).compare(u"fusion"_s, Qt::CaseInsensitive) == 0) {
        QApplication::setStyle(new AdjustedFusion);
    }
}
