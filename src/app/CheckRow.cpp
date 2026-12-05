// SPDX-License-Identifier: GPL-3.0-or-later
#include "CheckRow.h"

#include "Desktop.h"
#include "IconWidget.h"
#include "Icons.h"
#include "Motion.h"
#include "Revealer.h"

#include <QAccessible>
#include <QAccessibleWidget>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QSet>
#include <QStyle>
#include <QStyleOptionViewItem>
#include <QToolButton>
#include <QVBoxLayout>
#include <QVariantAnimation>

#include <cmath>
#include <functional>

using namespace Qt::StringLiterals;

// The part of a row above its sub-checks. While the row can expand, a click anywhere on it
// toggles them, and it shows a hover like an item view's. The hover fades in and out. Only the
// mouse or touchpad hovers: Qt also moves the pointer to where a finger taps, and leaves it there.
// Tab reaches every row, and Space or Enter toggles one that can expand.
class CheckRowHeader : public QWidget
{
    Q_OBJECT

public:
    explicit CheckRowHeader(QWidget *parent)
        : QWidget(parent)
        , m_hover(new QVariantAnimation(this))
    {
        setFocusPolicy(Qt::TabFocus);
        setMouseTracking(true);
        connect(m_hover, &QVariantAnimation::valueChanged, this, [this](const QVariant &value) {
            m_level = value.toReal();
            update();
        });
    }

    std::function<void()> toggle; // empty while the row can't expand
    bool expanded = false;

protected:
    void leaveEvent(QEvent *) override { fadeHover(0); }

    void focusInEvent(QFocusEvent *event) override
    {
        update();
        QWidget::focusInEvent(event);
    }

    void focusOutEvent(QFocusEvent *event) override
    {
        update();
        QWidget::focusOutEvent(event);
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        switch (event->key()) {
        case Qt::Key_Space:
        case Qt::Key_Return:
        case Qt::Key_Enter:
        case Qt::Key_Select:
            if (toggle) {
                if (!event->isAutoRepeat()) {
                    toggle();
                }
                return;
            }
            break;
        default:
            break;
        }
        QWidget::keyPressEvent(event);
    }

    // A move says whether a finger or the pointer caused it. An enter event doesn't.
    void mouseMoveEvent(QMouseEvent *event) override
    {
        if (event->pointingDevice()->type() != QInputDevice::DeviceType::TouchScreen) {
            fadeHover(1);
        }
        QWidget::mouseMoveEvent(event);
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        // Up to Qt 6.7.2, the move Qt sends to where a finger presses, just before the press, says
        // the mouse made it. The hover hasn't had time to fade in, so it goes without being drawn.
        if (event->pointingDevice()->type() == QInputDevice::DeviceType::TouchScreen) {
            fadeHover(0);
        }
        // Labels pass clicks on to here. Accepting the press keeps the release here too.
        event->setAccepted(toggle && event->button() == Qt::LeftButton);
    }

    void mouseReleaseEvent(QMouseEvent *event) override
    {
        if (toggle && event->button() == Qt::LeftButton && rect().contains(event->position().toPoint())) {
            toggle();
        }
    }

    void paintEvent(QPaintEvent *) override
    {
        QPainter painter(this);
        if (toggle && m_level > 0) {
            painter.save();
            painter.setOpacity(m_level);
            paintHover(painter);
            painter.restore();
        }
        // As buttons do, only once the keyboard has moved the focus.
        QStyleOption option;
        option.initFrom(this);
        if (!option.state.testFlags(QStyle::State_HasFocus | QStyle::State_KeyboardFocusChange)) {
            return;
        }
        if (isKde()) {
            // Breeze's focus frame, a 1 px line of the highlight, in the shape of the hover.
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(palette().color(QPalette::Highlight));
            painter.setBrush(Qt::NoBrush);
            painter.drawRoundedRect(QRectF(rect()).adjusted(2.5, 1.5, -2.5, -1.5), 4.5, 4.5);
        } else {
            // The style's own, as its item views draw it.
            QStyleOptionFocusRect frame;
            frame.initFrom(this);
            frame.rect = rect().adjusted(1, 1, -1, -1);
            frame.backgroundColor = palette().color(backgroundRole());
            style()->drawPrimitive(QStyle::PE_FrameFocusRect, &frame, &painter, this);
        }
    }

private:
    void paintHover(QPainter &painter)
    {
        if (isFusionOnPlasma(this)) {
            // Fusion draws no hover in item views. On Plasma, draw Breeze's: 30% of the highlight
            // with a 1 px line of it at 80%, inside a margin of 2 px at the sides and 1 px above
            // and below.
            QColor fill = palette().color(QPalette::Highlight);
            QColor line = fill;
            fill.setAlphaF(0.3);
            line.setAlphaF(0.8);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(line);
            painter.setBrush(fill);
            painter.drawRoundedRect(QRectF(rect()).adjusted(2.5, 1.5, -2.5, -1.5), 4.5, 4.5);
            return;
        }
        if (hasStyle(this, u"fusion")) {
            // Elsewhere, shade the row like GNOME's lists do.
            QColor colour = palette().color(foregroundRole());
            colour.setAlphaF(0.06);
            painter.setRenderHint(QPainter::Antialiasing);
            painter.setPen(Qt::NoPen);
            painter.setBrush(colour);
            painter.drawRoundedRect(rect(), 6, 6);
            return;
        }
        QStyleOptionViewItem option;
        option.initFrom(this);
        option.state |= QStyle::State_MouseOver;
        // An item on its own. Without a position, Breeze draws it square, as for a table cell.
        option.viewItemPosition = QStyleOptionViewItem::OnlyOne;
        style()->drawPrimitive(QStyle::PE_PanelItemViewItem, &option, &painter, this);
    }

    // From where it is, so a quick pass over the row doesn't flash.
    void fadeHover(qreal target)
    {
        if (target == m_target) {
            return;
        }
        m_target = target;
        m_hover->stop();
        const int ms = Motion::duration(int(std::lround(Motion::Short * std::abs(target - m_level))));
        if (ms == 0) {
            m_level = target;
            update();
            return;
        }
        m_hover->setDuration(ms);
        m_hover->setStartValue(m_level);
        m_hover->setEndValue(target);
        m_hover->start();
    }

    QVariantAnimation *m_hover;
    qreal m_level = 0; // 0 no hover, 1 full
    qreal m_target = 0;
};

namespace
{
constexpr int Spacing = 8;

// A row for screen readers: a list item named for its title, status and detail, which can be
// expanded when it has sub-checks.
class AccessibleHeader : public QAccessibleWidget
{
public:
    explicit AccessibleHeader(QWidget *widget)
        : QAccessibleWidget(widget, QAccessible::ListItem)
    {
    }

    QAccessible::State state() const override
    {
        QAccessible::State state = QAccessibleWidget::state();
        if (header()->toggle) {
            state.expandable = true;
            state.expanded = header()->expanded;
            state.collapsed = !header()->expanded;
        }
        return state;
    }

    QStringList actionNames() const override
    {
        QStringList names = QAccessibleWidget::actionNames();
        if (header()->toggle) {
            names.prepend(toggleAction());
        }
        return names;
    }

    void doAction(const QString &name) override
    {
        if (name == toggleAction() && header()->toggle) {
            header()->toggle();
            return;
        }
        QAccessibleWidget::doAction(name);
    }

private:
    CheckRowHeader *header() const { return static_cast<CheckRowHeader *>(widget()); }
};

QAccessibleInterface *accessibleHeader(const QString &className, QObject *object)
{
    if (className == u"CheckRowHeader" && object->isWidgetType()) {
        return new AccessibleHeader(static_cast<QWidget *>(object));
    }
    return nullptr;
}

int iconSize(const QWidget *w)
{
    return w->style()->pixelMetric(QStyle::PM_ToolBarIconSize, nullptr, w);
}

QLabel *secondaryLabel(QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setWordWrap(true);
    label->setForegroundRole(QPalette::PlaceholderText);
    label->setTextInteractionFlags(Qt::TextSelectableByMouse);
    return label;
}

// `icon` turned clockwise, for the arrow while it turns.
QIcon turned(const QIcon &icon, int size, qreal scale, qreal degrees)
{
    QPixmap pixmap(QSize(size, size) * scale);
    pixmap.setDevicePixelRatio(scale);
    pixmap.fill(Qt::transparent);
    QPainter painter(&pixmap);
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    const QPointF centre(size / 2.0, size / 2.0);
    painter.translate(centre);
    painter.rotate(degrees);
    painter.translate(-centre);
    painter.drawPixmap(0, 0, icon.pixmap(QSize(size, size), scale));
    return QIcon(pixmap);
}
} // namespace

CheckRow::CheckRow(const QString &title, QWidget *parent)
    : QWidget(parent)
    , m_header(new CheckRowHeader(this))
    , m_expander(new QToolButton(m_header))
    , m_icon(new IconWidget(m_header))
    , m_title(new QLabel(title, m_header))
    , m_detail(secondaryLabel(m_header))
    , m_detailReveal(new Revealer(m_detail, m_header))
    , m_subChecks(new QWidget(this))
    , m_subLayout(new QVBoxLayout(m_subChecks))
    , m_reveal(new Revealer(m_subChecks, this))
{
    static const bool accessible = [] {
        QAccessible::installFactory(accessibleHeader);
        return true;
    }();
    Q_UNUSED(accessible);

    // Breeze draws a checked tool button as pressed, which would box the arrow, so it isn't checkable.
    m_expander->setAutoRaise(true);
    m_expander->setAccessibleName(u"Show details"_s);
    m_expander->setFocusPolicy(Qt::NoFocus);
    // Keep the arrow's column when hidden so titles line up across rows.
    QSizePolicy policy = m_expander->sizePolicy();
    policy.setRetainSizeWhenHidden(true);
    m_expander->setSizePolicy(policy);
    connect(m_expander, &QToolButton::clicked, this, [this] {
        setExpanded(!m_expanded, true);
    });
    // Clicks and taps on the arrow go to the row, which toggles it, so the arrow has no hover of
    // its own. Under Fusion a tap would leave it raised, as Qt keeps the pointer where the finger
    // was. Keys go to the row too.
    m_expander->setAttribute(Qt::WA_TransparentForMouseEvents);

    m_detail->setObjectName(u"detail"_s);

    QFont titleFont = m_title->font();
    titleFont.setBold(true);
    m_title->setFont(titleFont);
    m_title->setWordWrap(true);

    m_subLayout->setSpacing(Spacing);
    // Qt would lay out the row, then the list, painting in between: for a frame, a collapsed row
    // keeps its height with the title and detail stretched into it. So lay out the row, its
    // header and the list at once, on each step while the sub-checks or the detail slide.
    for (Revealer *reveal : {m_reveal, m_detailReveal}) {
        connect(reveal, &Revealer::progressChanged, this, [this] {
            updateExpander();
            layout()->activate();
            m_header->layout()->activate();
            updateGeometry();
            Q_EMIT heightChanged();
        });
    }

    // Qt drops a move with no button held at a widget that doesn't track the mouse. These pass
    // moves on to the header, for its hover.
    for (QWidget *child : std::initializer_list<QWidget *>{m_icon, m_title, m_detailReveal, m_detail}) {
        child->setMouseTracking(true);
    }

    auto *header = new QGridLayout(m_header);
    header->setHorizontalSpacing(Spacing);
    header->setVerticalSpacing(0);
    header->setColumnStretch(2, 1);
    header->addWidget(m_expander, 0, 0, Qt::AlignTop);
    header->addWidget(m_icon, 0, 1, Qt::AlignTop);
    header->addWidget(m_title, 0, 2);
    header->addWidget(m_detailReveal, 1, 2);

    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins({});
    layout->setSpacing(0);
    layout->addWidget(m_header);
    layout->addWidget(m_reveal);

    setPending();
}

void CheckRow::setPending()
{
    m_status.reset();
    m_detail->setText(u"Checking…"_s);
    m_detailMoves = false;
    m_header->setAccessibleName(u"%1: %2"_s.arg(m_title->text(), m_detail->text()));
    // Drop the old sub-checks rather than show stale results while it checks. The row stays
    // expanded (or not) for when the result arrives.
    clearSubChecks();
    setExpandable(false);
    m_reveal->setRevealed(false, false);
    updateDetail(false);
    updateIcons();
}

QWidget *CheckRow::header() const
{
    return m_header;
}

void CheckRow::clearSubChecks()
{
    while (QLayoutItem *item = m_subLayout->takeAt(0)) {
        delete item->widget();
        delete item;
    }
    m_subIcons.clear();
}

void CheckRow::setResult(const CheckResult &result)
{
    m_status = result.status;
    m_icon->setToolTip(statusLabel(result.status));
    m_icon->setAccessibleName(statusLabel(result.status));
    // A pass needs no words. Anything else says why, even if the check gave no detail.
    const QString detail = result.detail.isEmpty() && result.status != CheckStatus::Pass ? statusLabel(result.status) : result.detail;
    m_detail->setText(detail);
    // Such as "Kexec disabled: Fail. Kexec is allowed", and "Secure Boot: Needs admin access"
    // rather than "Needs admin. Needs admin access".
    const QString label = statusLabel(result.status);
    QString summary = detail.startsWith(label) ? detail : label;
    if (!detail.isEmpty() && summary != detail) {
        summary += u". "_s + detail;
    }
    m_header->setAccessibleName(u"%1: %2"_s.arg(m_title->text(), summary));

    clearSubChecks();
    // A detail is shown once among the sub-checks. With no event log, for example, every sub-check
    // that needs it would say "No TPM event log" again.
    QSet<QString> shown;
    for (const SubCheckResult &sub : result.subChecks) {
        auto *item = new QWidget(m_subChecks);
        auto *icon = new IconWidget(item);
        m_subIcons.append({icon, sub.status});
        icon->setToolTip(statusLabel(sub.status));
        icon->setAccessibleName(statusLabel(sub.status));
        auto *title = new QLabel(sub.title, item);
        title->setWordWrap(true);
        auto *text = new QVBoxLayout;
        text->setSpacing(0);
        text->addWidget(title);
        if (!sub.detail.isEmpty() && !shown.contains(sub.detail)) {
            shown.insert(sub.detail);
            auto *subDetail = secondaryLabel(item);
            subDetail->setText(sub.detail);
            text->addWidget(subDetail);
        }
        auto *itemLayout = new QHBoxLayout(item);
        itemLayout->setContentsMargins({});
        itemLayout->setSpacing(Spacing);
        itemLayout->addWidget(icon, 0, Qt::AlignTop);
        itemLayout->addLayout(text, 1);
        m_subLayout->addWidget(item);
    }
    m_detailMoves = shown.contains(detail);
    updateIcons(IconChange::Fade);
    setExpandable(!result.subChecks.isEmpty());
    // Only a click slides the sub-checks. Here they're back as they were before the run.
    setExpanded(m_expanded && !result.subChecks.isEmpty(), false);
}

void CheckRow::changeEvent(QEvent *event)
{
    if (affectsIcons(event)) {
        syncIconThemes();
        updateIcons();
    }
    QWidget::changeEvent(event);
}

void CheckRow::updateIcons(IconChange change)
{
    const int size = iconSize(this);
    const QIcon icon = m_status ? statusIcon(*m_status) : themeIcon({u"view-refresh"_s});
    updateExpander();
    m_icon->setFixedSize(size, size);
    if (change == IconChange::Fade) {
        m_icon->fadeTo(icon);
    } else {
        m_icon->setIcon(icon);
    }
    const int subSize = size * 2 / 3;
    for (const auto &[subIcon, status] : std::as_const(m_subIcons)) {
        subIcon->setFixedSize(subSize, subSize);
        subIcon->setIcon(statusIcon(status));
    }

    // Under Fusion on Plasma, Breeze's margin and arrow size, which set a row's height and where
    // its title starts. Breeze's tool buttons have 6 px around their icon.
    const int margin = layoutMargin(m_header);
    m_header->layout()->setContentsMargins(margin, margin, margin, margin);
    if (isFusionOnPlasma(this)) {
        const int arrow = style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, this) + 12;
        m_expander->setFixedSize(arrow, arrow);
    } else {
        m_expander->setMinimumSize(0, 0);
        m_expander->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
    }
    // Sub-checks line up with the row's title. Both sizes depend on the style.
    const QMargins margins = m_header->layout()->contentsMargins();
    const int expander = m_expander->sizeHint().expandedTo(m_expander->minimumSize()).width();
    const int indent = margins.left() + expander + Spacing + size + Spacing;
    m_subLayout->setContentsMargins(indent, 0, margins.right(), margins.bottom());
}

void CheckRow::updateExpander()
{
    // Breeze's chevrons, which Breeze also draws on KDE, so the arrows look the same everywhere.
    // Fusion's own are small triangles. Adwaita's and Yaru's symbolic icons would be dark on dark,
    // so with those (Breeze isn't installed) it's the style's arrow.
    // While the sub-checks slide, the arrow turns with them.
    const qreal progress = m_reveal->progress();
    const QString name = progress == 1 ? u"arrow-down"_s : u"arrow-right"_s;
    if (!isGnomeIconTheme(QIcon::themeName()) && QIcon::hasThemeIcon(name)) {
        const int size = style()->pixelMetric(QStyle::PM_SmallIconSize, nullptr, this);
        m_expander->setArrowType(Qt::NoArrow);
        m_expander->setIconSize(QSize(size, size));
        m_expander->setIcon(progress == 0 || progress == 1 ? QIcon::fromTheme(name) : turned(QIcon::fromTheme(name), size, devicePixelRatio(), progress * 90));
    } else {
        m_expander->setIcon(QIcon());
        m_expander->setArrowType(progress >= 0.5 ? Qt::DownArrow : Qt::RightArrow);
    }
}

void CheckRow::setExpandable(bool expandable)
{
    m_expander->setVisible(expandable);
    // Clicking the row expands it, so its detail can't also be a place to select text.
    m_detail->setTextInteractionFlags(expandable ? Qt::NoTextInteraction : Qt::TextSelectableByMouse);
    m_header->toggle = nullptr;
    if (expandable) {
        m_header->toggle = [this] {
            setExpanded(!m_expanded, true);
        };
    }
    m_header->update();
    updateAccessibleState();
}

void CheckRow::setExpanded(bool expanded, bool animate)
{
    m_expanded = expanded;
    m_header->expanded = expanded;
    m_expander->setAccessibleName(expanded ? u"Hide details"_s : u"Show details"_s);
    m_reveal->setRevealed(expanded && m_subLayout->count() > 0, animate);
    updateDetail(animate);
    updateExpander();
    updateAccessibleState();
}

void CheckRow::updateDetail(bool animate)
{
    // While the sub-checks are open, the row's detail is shown with the sub-check it's about, if
    // one has it. It slides up under the title as they slide down.
    const bool open = m_expanded && m_subLayout->count() > 0;
    m_detailReveal->setRevealed(!m_detail->text().isEmpty() && !(open && m_detailMoves), animate);
}

void CheckRow::updateAccessibleState()
{
    QAccessible::State changed;
    changed.expandable = true;
    changed.expanded = true;
    changed.collapsed = true;
    QAccessibleStateChangeEvent event(m_header, changed);
    QAccessible::updateAccessibility(&event);
}

#include "CheckRow.moc"
