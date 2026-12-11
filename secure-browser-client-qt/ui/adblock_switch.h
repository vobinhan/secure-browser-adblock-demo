#pragma once

#include <QCheckBox>

class AdBlockSwitch final : public QCheckBox {
public:
    explicit AdBlockSwitch(QWidget *parent = nullptr) : QCheckBox(parent) {}

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;
    bool hitButton(const QPoint &position) const override;
};
