#pragma once
#ifndef TRAINERPICPICKER_H
#define TRAINERPICPICKER_H

#include <QToolButton>

class TrainerDatabase;

// A button showing the trainer's battle picture. Clicking it opens a searchable grid of every trainer picture,
// each labelled with its name and the class title it's normally used with.
class TrainerPicPicker : public QToolButton
{
    Q_OBJECT
public:
    explicit TrainerPicPicker(QWidget *parent = nullptr);

    void setDatabase(TrainerDatabase *database) { this->database = database; }
    void setPic(const QString &picConstant);
    QString pic() const { return this->currentPic; }

    // 'Bug Catcher' / 'BUG CATCHER' for a pic, using the class it's normally paired with.
    static QString picName(const QString &picConstant);
    static QString lookTitle(TrainerDatabase *database, const QString &picConstant);

signals:
    void picChosen(const QString &picConstant);

private:
    TrainerDatabase *database = nullptr;
    QString currentPic;

    void openPopup();
};

#endif // TRAINERPICPICKER_H
