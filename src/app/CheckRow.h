// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "core/CheckResult.h"

#include <QWidget>

#include <optional>
#include <utility>

class CheckRowHeader;
class IconWidget;
class QLabel;
class QToolButton;
class QVBoxLayout;
class Revealer;

class CheckRow : public QWidget
{
    Q_OBJECT

public:
    explicit CheckRow(const QString &title, QWidget *parent = nullptr);

    void setPending();
    void setResult(const CheckResult &result);
    QWidget *header() const;

Q_SIGNALS:
    void heightChanged();

protected:
    void changeEvent(QEvent *event) override;

private:
    enum class IconChange { AtOnce, Fade };
    void updateIcons(IconChange change = IconChange::AtOnce);
    void updateExpander();
    void setExpandable(bool expandable);
    void setExpanded(bool expanded, bool animate);
    void updateDetail(bool animate);
    void updateAccessibleState();
    void clearSubChecks();

    CheckRowHeader *m_header;
    QToolButton *m_expander;
    IconWidget *m_icon;
    QLabel *m_title;
    QLabel *m_detail;
    Revealer *m_detailReveal;
    QWidget *m_subChecks;
    QVBoxLayout *m_subLayout;
    Revealer *m_reveal;
    bool m_expanded = false;
    bool m_detailMoves = false;          // a sub-check has the same detail
    std::optional<CheckStatus> m_status; // empty while checking
    QList<std::pair<IconWidget *, CheckStatus>> m_subIcons;
};
