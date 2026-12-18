#pragma once
#ifndef TRAINEREDITOR_H
#define TRAINEREDITOR_H

#include "trainerdata.h"
#include "trainermonwidget.h"

#include <QMainWindow>
#include <QPointer>

class QButtonGroup;
class QCheckBox;
class QGroupBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QRadioButton;
class QVBoxLayout;
class NoScrollComboBox;
class TrainerPicPicker;
class Project;
class Editor;
class Map;
class ObjectEvent;

// Edits a trainer's look, team, lines and details (pokeemerald-expansion).
// Can be opened for a trainer object on the map, in which case it can also link the object to the trainer
// (creating a battle script if needed) and update the object's overworld sprite.
class TrainerEditor : public QMainWindow
{
    Q_OBJECT
public:
    TrainerEditor(Project *project, Editor *editor, QWidget *parent = nullptr);

    // Links the editor to a trainer object and opens the trainer its script battles (if any).
    void openForObject(Map *map, ObjectEvent *object);
    bool openTrainer(const QString &trainerId);

protected:
    void closeEvent(QCloseEvent *event) override;

private:
    Project *project;
    Editor *editor;
    TrainerDatabase *database;
    TrainerEditorModels models;

    // Linked object (optional)
    QPointer<Map> map;
    ObjectEvent *object = nullptr;
    QString pendingGfx;

    // Current trainer
    PartyTrainer trainer;
    bool hasTrainer = false;
    bool isNewTrainer = false;
    bool dirty = false;
    bool loading = false;

    // Script and lines
    QList<TrainerScriptInfo> trainerScripts; // existing scripts that battle this trainer
    TrainerScriptInfo script;                // the script whose lines are shown ('' label = a new one will be created)
    TrainerText texts[4];                    // intro, defeat, post battle, not enough mons
    QString originalPlain[4];
    QMap<QString, QString> originalSlides;
    bool slidesEditable = true;

    // Widgets
    NoScrollComboBox *combo_Trainer;
    QPushButton *button_NewTrainer;
    QLabel *label_FreeSlots;
    QWidget *widget_Content;
    TrainerPicPicker *picPicker;
    QLineEdit *edit_Name;
    QLabel *label_Money;

    QVBoxLayout *layout_Team;
    QList<TrainerMonWidget *> monWidgets;
    QPushButton *button_AddMon;

    QLabel *label_ScriptInfo;
    NoScrollComboBox *combo_Script;
    QGroupBox *group_ScriptFormat;
    QRadioButton *radio_Pory;
    QRadioButton *radio_Asm;
    QLabel *label_FormatNote;
    QPlainTextEdit *edit_Lines[4];
    QLabel *label_LineInfo[4];
    QWidget *widget_LineRows[4];
    QList<QPlainTextEdit *> edit_Slides;
    QList<QCheckBox *> check_SlideWait;
    QWidget *widget_Slides;

    NoScrollComboBox *combo_Class;
    NoScrollComboBox *combo_Gender;
    NoScrollComboBox *combo_Music;
    QCheckBox *check_Double;
    QList<NoScrollComboBox *> combo_Items;
    QListWidget *list_AI;
    NoScrollComboBox *combo_Mugshot;
    NoScrollComboBox *combo_Gfx;

    QLabel *label_Status;
    QPushButton *button_Save;
    QPushButton *button_Revert;

    void buildModels();
    QWidget *createTeamTab();
    QWidget *createLinesTab();
    QWidget *createDetailsTab();
    void populateTrainerCombo();
    void refreshFreeSlots();

    void loadTrainerIntoUi();
    void loadScriptLines();
    void rebuildTeam();
    void updateTitleAndMoney();
    void updateLinesUi();
    void updateStatus();
    void setDirty(bool dirty = true);
    bool confirmDiscard();

    void createNewTrainer();
    void choosePic(const QString &pic);
    bool save();
    QString linkedObjectScript() const;
    bool objectStillExists() const;
    bool willCreateScript() const;
    TrainerDatabase::ScriptFormat chosenFormat() const;
    QString uniqueLabel(const QString &base) const;
    QString usedOnText(const QString &scriptLabel) const;
};

#endif // TRAINEREDITOR_H
