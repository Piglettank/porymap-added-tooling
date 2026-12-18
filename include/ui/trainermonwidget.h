#pragma once
#ifndef TRAINERMONWIDGET_H
#define TRAINERMONWIDGET_H

#include "trainerdata.h"

#include <QFrame>

class QCheckBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QStandardItemModel;
class QToolButton;
class NoScrollComboBox;
class NoScrollSpinBox;

// Shared dropdown models for every Pokémon card (display text = readable name, Qt::UserRole = constant).
struct TrainerEditorModels {
    QStandardItemModel *species = nullptr;
    QStandardItemModel *moves = nullptr;     // first row: none
    QStandardItemModel *items = nullptr;     // first row: none
    QStandardItemModel *heldItems = nullptr; // none, common held items, then every item
    QStandardItemModel *abilities = nullptr; // first row: default
    QStandardItemModel *natures = nullptr;   // first row: default
    QStandardItemModel *balls = nullptr;     // first row: default
    QStandardItemModel *types = nullptr;     // first row: none
};

// One Pokémon in a trainer's team. Edits only touch the fields that were changed, so unchanged values keep the
// exact form they were written in.
class TrainerMonWidget : public QFrame
{
    Q_OBJECT
public:
    TrainerMonWidget(TrainerDatabase *database, const TrainerEditorModels &models, QWidget *parent = nullptr);

    void setMon(const PartyMon &mon);
    const PartyMon &mon() const { return this->m_mon; }
    void setMoveButtonsEnabled(bool up, bool down);

    // Helpers shared with the trainer editor.
    static void setupCombo(NoScrollComboBox *combo, QStandardItemModel *model);
    static void selectConstant(NoScrollComboBox *combo, const QString &constant, const QString &rawText);
    static QString currentConstant(NoScrollComboBox *combo);

signals:
    void changed();
    void removeRequested();
    void moveUpRequested();
    void moveDownRequested();

private:
    TrainerDatabase *database;
    PartyMon m_mon;

    QLabel *label_Icon;
    NoScrollComboBox *combo_Species;
    NoScrollSpinBox *spin_Level;
    NoScrollComboBox *combo_Item;
    QList<NoScrollComboBox *> combo_Moves;
    QToolButton *button_Up;
    QToolButton *button_Down;
    QToolButton *button_Remove;

    QLineEdit *edit_Nickname;
    NoScrollComboBox *combo_Gender;
    NoScrollComboBox *combo_Ability;
    NoScrollComboBox *combo_Nature;
    NoScrollComboBox *combo_Ball;
    NoScrollSpinBox *spin_Happiness;
    QCheckBox *check_Shiny;
    NoScrollComboBox *combo_Tera;
    QList<NoScrollSpinBox *> spin_IVs;
    QList<NoScrollSpinBox *> spin_EVs;

    void updateIcon();
    void writeMoves();
    void writeStats(const QString &key, const QList<NoScrollSpinBox *> &spins, int defaultValue);
    void readStats(const QString &key, const QList<NoScrollSpinBox *> &spins, int defaultValue);
};

#endif // TRAINERMONWIDGET_H
