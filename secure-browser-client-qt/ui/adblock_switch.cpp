#include "adblock_switch.h"

#include <QPainter>
#include <QStyle>
#include <QStyleOptionFocusRect>

namespace {
constexpr int TRACK_WIDTH = 34;
constexpr int TRACK_HEIGHT = 18;
constexpr int THUMB_INSET = 3;
constexpr int LABEL_GAP = 8;
constexpr int PADDING = 4;
}

QSize AdBlockSwitch::sizeHint() const {
    const auto metrics = fontMetrics();
    return QSize(TRACK_WIDTH + LABEL_GAP + metrics.horizontalAdvance(text()) + 2 * PADDING,
                 qMax(TRACK_HEIGHT, metrics.height()) + 2 * PADDING);
}

QSize AdBlockSwitch::minimumSizeHint() const {
    return sizeHint();
}

bool AdBlockSwitch::hitButton(const QPoint &position) const {
    return rect().contains(position);
}

void AdBlockSwitch::paintEvent(QPaintEvent *) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing);

    const QRect content = rect().adjusted(PADDING, PADDING, -PADDING, -PADDING);
    const QRect track(content.left(), content.top() + (content.height() - TRACK_HEIGHT) / 2,
                      TRACK_WIDTH, TRACK_HEIGHT);
    const int thumbDiameter = TRACK_HEIGHT - 2 * THUMB_INSET;
    QRect thumb(track.left() + THUMB_INSET, track.top() + THUMB_INSET, thumbDiameter, thumbDiameter);

    QPalette::ColorRole trackColor = QPalette::Mid;
    QPalette::ColorRole thumbColor = QPalette::Base;
    if (isChecked()) {
        thumb.moveRight(track.right() - THUMB_INSET);
        trackColor = QPalette::Highlight;
        thumbColor = QPalette::HighlightedText;
    }

    painter.setPen(Qt::NoPen);
    painter.setBrush(palette().brush(trackColor));
    painter.drawRoundedRect(QStyle::visualRect(layoutDirection(), content, track),
                            TRACK_HEIGHT / 2, TRACK_HEIGHT / 2);
    painter.setBrush(palette().brush(thumbColor));
    painter.drawEllipse(QStyle::visualRect(layoutDirection(), content, thumb));

    QRect label = content;
    label.setLeft(track.right() + 1 + LABEL_GAP);
    style()->drawItemText(&painter, QStyle::visualRect(layoutDirection(), content, label),
                          QStyle::visualAlignment(layoutDirection(), Qt::AlignLeft | Qt::AlignVCenter),
                          palette(), isEnabled(), text(), QPalette::WindowText);

    if (hasFocus()) {
        QStyleOptionFocusRect focus;
        focus.initFrom(this);
        focus.rect = rect().adjusted(1, 1, -1, -1);
        style()->drawPrimitive(QStyle::PE_FrameFocusRect, &focus, &painter, this);
    }
}
