#include "itemballdialog.h"
#include "noscrollcombobox.h"
#include "editor.h"
#include "project.h"
#include "map.h"
#include "itemball.h"
#include "message.h"
#include "utility.h"
#include "config.h"

#include <QCheckBox>
#include <QDialogButtonBox>
#include <QFormLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

QString ItemBallDialog::unavailableReason(Editor *editor, Kind kind) {
    const QString what = kind == Kind::HiddenItem ? "hidden items" : "item balls";
    if (!editor || !editor->project)
        return QString("Open a project to add %1.").arg(what);
    if (!editor->map)
        return QString("Open a map to add %1.").arg(what);
    if (kind == Kind::HiddenItem) {
        const QString error = editor->project->scanItemFlagSlots().error;
        return error;
    }
    if (!editor->project->gfxDefines.contains(ItemBall::gfx))
        return QString("Item balls need the sprite '%1', which this project doesn't define.").arg(ItemBall::gfx);
    if (!editor->project->hasItemBallScript())
        return QString("Item balls need the script '%1' (from pokeemerald-expansion), which wasn't found in data/scripts.").arg(ItemBall::script);
    return QString();
}

ItemBallDialog::ItemBallDialog(Editor *editor, Kind kind, QWidget *parent) :
    QDialog(parent),
    editor(editor),
    kind(kind),
    project(editor ? editor->project : nullptr),
    map(editor ? editor->map : nullptr)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle(isHidden() ? "New Hidden Item" : "New Item Ball");
    const QString what = isHidden() ? "hidden item" : "item ball";
    setModal(true);

    auto form = new QFormLayout();

    this->combo_Item = new NoScrollComboBox(this);
    this->combo_Item->setToolTip(Util::toHtmlParagraph(QString("The item the player receives from this %1.").arg(what)));
    this->combo_Item->setMinimumContentsLength(24);
    form->addRow("Item", this->combo_Item);

    this->spinner_Quantity = new QSpinBox(this);
    if (isHidden()) {
        // The game stores a hidden item's quantity in 7 bits.
        this->spinner_Quantity->setRange(1, 127);
        this->spinner_Quantity->setToolTip(Util::toHtmlParagraph("How many of the item the player receives."));
        if (projectConfig.hiddenItemQuantityEnabled)
            form->addRow("Quantity", this->spinner_Quantity);
        else
            this->spinner_Quantity->hide();
        if (projectConfig.hiddenItemRequiresItemfinderEnabled) {
            this->check_Underfoot = new QCheckBox("Underfoot", this);
            this->check_Underfoot->setToolTip(Util::toHtmlParagraph(
                "If checked, the player can only find the item with the Itemfinder (by standing on it), "
                "not by pressing A while facing it."));
            form->addRow("", this->check_Underfoot);
        }
    } else {
        this->spinner_Quantity->setRange(1, ItemBall::maxQuantity);
        this->spinner_Quantity->setToolTip(Util::toHtmlParagraph("How many of the item the player receives. Stored in the object's movement range X."));
        form->addRow("Quantity", this->spinner_Quantity);
    }

    this->lineEdit_Flag = new QLineEdit(this);
    this->lineEdit_Flag->setToolTip(Util::toHtmlParagraph(QString(
        "The flag that marks the %1 as picked up. A free FLAG_UNUSED_0x... slot in the flags file "
        "is renamed to this name when the %1 is added. Clear the field to go back to the suggested name.").arg(what)
        + (isHidden() ? " Hidden items need a flag at or above FLAG_HIDDEN_ITEMS_START." : "")));
    form->addRow("Flag", this->lineEdit_Flag);

    this->label_FreeFlags = new QLabel(this);
    this->label_FreeFlags->setToolTip(Util::toHtmlParagraph(isHidden()
        ? "Unused flags that can be used for hidden items: flags named FLAG_UNUSED_0x... at or above FLAG_HIDDEN_ITEMS_START "
          "that are saved, never reset, and not referenced anywhere else in the project. Item balls use lower flags first, "
          "so these are kept for hidden items as long as possible."
        : "Unused flags that can safely be used for item balls: flags named FLAG_UNUSED_0x... that are saved, never reset, "
          "and not referenced anywhere else in the project. The total also counts flags already used by Porymap item balls "
          "and hidden items."));
    form->addRow(this->label_FreeFlags);

    auto note = new QLabel(QString("The flag is written to the flags file when you click Add. "
                                   "Deleting the %1 frees the flag again when the map is saved.").arg(what), this);
    note->setWordWrap(true);
    note->setEnabled(false);
    form->addRow(note);

    this->label_Error = new QLabel(this);
    this->label_Error->setWordWrap(true);
    this->label_Error->setStyleSheet("QLabel { color: red }");
    form->addRow(this->label_Error);

    this->buttonBox = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    this->buttonBox->button(QDialogButtonBox::Ok)->setText("Add");
    connect(this->buttonBox, &QDialogButtonBox::accepted, this, &ItemBallDialog::accept);
    connect(this->buttonBox, &QDialogButtonBox::rejected, this, &ItemBallDialog::reject);

    auto layout = new QVBoxLayout(this);
    layout->addLayout(form);
    layout->addWidget(this->buttonBox);

    if (this->project) {
        const QSignalBlocker b(this->combo_Item);
        this->combo_Item->addItems(this->project->itemNames);
        // Default to the first real item rather than ITEM_NONE.
        if (this->combo_Item->count() > 1 && this->combo_Item->itemText(0) == "ITEM_NONE")
            this->combo_Item->setCurrentIndex(1);
    }

    connect(this->combo_Item, &QComboBox::currentTextChanged, [this] {
        updateDefaultFlagName();
        validate();
    });
    connect(this->lineEdit_Flag, &QLineEdit::textEdited, [this](const QString &text) {
        this->flagNameEdited = !text.isEmpty();
        if (!this->flagNameEdited) updateDefaultFlagName();
        validate();
    });

    refreshFlagCount();
    updateDefaultFlagName();
    validate();
}

void ItemBallDialog::refreshFlagCount() {
    if (!this->project)
        return;

    const Project::ItemFlagSlots flagSlots = this->project->scanItemFlagSlots();
    if (!flagSlots.error.isEmpty()) {
        this->numFreeFlags = 0;
        this->label_FreeFlags->setText(flagSlots.error);
    } else {
        if (isHidden()) {
            this->numFreeFlags = flagSlots.freeHidden.length();
            this->label_FreeFlags->setText(QString("Free hidden item flags: %1").arg(this->numFreeFlags));
        } else {
            this->numFreeFlags = flagSlots.free.length();
            const int total = flagSlots.free.length() + flagSlots.claimed.length();
            this->label_FreeFlags->setText(QString("Free item flags: %1 / %2").arg(this->numFreeFlags).arg(total));
        }
    }
}

void ItemBallDialog::updateDefaultFlagName() {
    if (this->flagNameEdited)
        return;
    QString name;
    if (this->project && this->map && !this->combo_Item->currentText().isEmpty())
        name = this->project->getNewItemFlagName(this->map, this->combo_Item->currentText(), isHidden());
    this->lineEdit_Flag->setText(name);
}

void ItemBallDialog::validate() {
    QString error;
    bool flagInvalid = false;
    if (!this->project || !this->map) {
        error = "No map is open.";
    } else if (!this->project->itemNames.contains(this->combo_Item->currentText())) {
        error = QString("'%1' is not a known item.").arg(this->combo_Item->currentText());
    } else if (this->numFreeFlags <= 0) {
        error = isHidden()
            ? "There are no free flags at or above FLAG_HIDDEN_ITEMS_START left. Free a FLAG_UNUSED_0x... define there, or remove a hidden item and save its map."
            : "There are no free flags left. Free a FLAG_UNUSED_0x... define in the flags file, or remove an item ball and save its map.";
    } else if (!this->project->isValidNewFlagName(this->lineEdit_Flag->text(), &error)) {
        flagInvalid = true;
    }

    Util::setErrorStylesheet(this->lineEdit_Flag, flagInvalid);
    this->label_Error->setText(error);
    this->label_Error->setVisible(!error.isEmpty());
    this->buttonBox->button(QDialogButtonBox::Ok)->setEnabled(error.isEmpty());
}

void ItemBallDialog::accept() {
    validate();
    if (!this->buttonBox->button(QDialogButtonBox::Ok)->isEnabled() || !this->editor)
        return;

    const QString item = this->combo_Item->currentText();
    const QString flag = this->lineEdit_Flag->text();

    QString error;
    if (!this->project->claimItemFlag(flag, &error, isHidden())) {
        WarningMessage::show(QString("Could not create the %1's flag.").arg(isHidden() ? "hidden item" : "item ball"), error, this);
        refreshFlagCount();
        validate();
        return;
    }

    Event *added = isHidden()
        ? this->editor->addHiddenItem(item, this->spinner_Quantity->value(), this->check_Underfoot && this->check_Underfoot->isChecked(), flag)
        : this->editor->addItemBall(item, this->spinner_Quantity->value(), flag);
    if (!added) {
        // The flag was already claimed; it's released on the next save if nothing ends up using it.
        this->project->queueItemFlagRelease(flag);
    }
    QDialog::accept();
}
