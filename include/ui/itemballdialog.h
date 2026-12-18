#pragma once
#ifndef ITEMBALLDIALOG_H
#define ITEMBALLDIALOG_H

#include <QDialog>
#include <QPointer>

class QDialogButtonBox;
class QLabel;
class QLineEdit;
class QSpinBox;
class QCheckBox;
class NoScrollComboBox;
class Editor;
class Project;
class Map;

// Dialog opened from "New Item Ball" / "New Hidden Item" in the new event dropdown.
// Asks for the item, quantity and flag name, creates the flag in the flags file, and places the event.
class ItemBallDialog : public QDialog
{
    Q_OBJECT
public:
    enum class Kind { ItemBall, HiddenItem };
    explicit ItemBallDialog(Editor *editor, Kind kind = Kind::ItemBall, QWidget *parent = nullptr);

    // Returns a reason the event can't be created for the current project/map, or an empty string if it can.
    static QString unavailableReason(Editor *editor, Kind kind = Kind::ItemBall);

    void accept() override;

private:
    Editor *editor;
    Kind kind;
    QPointer<Project> project;
    QPointer<Map> map;

    NoScrollComboBox *combo_Item;
    QSpinBox *spinner_Quantity;
    QCheckBox *check_Underfoot = nullptr;
    QLineEdit *lineEdit_Flag;
    QLabel *label_FreeFlags;
    QLabel *label_Error;
    QDialogButtonBox *buttonBox;
    bool flagNameEdited = false;
    int numFreeFlags = 0;

    bool isHidden() const { return this->kind == Kind::HiddenItem; }
    void refreshFlagCount();
    void updateDefaultFlagName();
    void validate();
};

#endif // ITEMBALLDIALOG_H
