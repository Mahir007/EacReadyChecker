// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QWidget>

class QVariantAnimation;

// The content keeps its full size and is cut off, so its text doesn't squeeze while it moves.
class Revealer : public QWidget
{
    Q_OBJECT

public:
    explicit Revealer(QWidget *content, QWidget *parent = nullptr);

    void setRevealed(bool revealed, bool animate);
    // 0 closed, 1 open.
    qreal progress() const { return m_progress; }

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;
    bool hasHeightForWidth() const override { return true; }
    int heightForWidth(int width) const override;

Q_SIGNALS:
    void progressChanged();

protected:
    bool event(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;

private:
    void setProgress(qreal progress);
    int contentHeight(int width) const;
    void placeContent();

    QWidget *m_content;
    QVariantAnimation *m_animation;
    qreal m_progress = 0;
};
