#include "trainerpicpicker.h"
#include "trainerdata.h"

#include <QDialog>
#include <QDialogButtonBox>
#include <QPushButton>
#include <QLineEdit>
#include <QListWidget>
#include <QVBoxLayout>

TrainerPicPicker::TrainerPicPicker(QWidget *parent) : QToolButton(parent) {
    setToolButtonStyle(Qt::ToolButtonTextUnderIcon);
    setIconSize(QSize(64, 64));
    setMinimumSize(110, 110);
    setToolTip("Choose how this trainer looks. This sets the battle picture, the class (title), gender, music "
               "and the overworld sprite, based on how your project's other trainers with this picture are set up.");
    connect(this, &QToolButton::clicked, this, &TrainerPicPicker::openPopup);
}

QString TrainerPicPicker::picName(const QString &picConstant) {
    return TrainerConst::humanize("TRAINER_PIC", picConstant);
}

QString TrainerPicPicker::lookTitle(TrainerDatabase *database, const QString &picConstant) {
    if (!database) return QString();
    const TrainerLook look = database->looks.value(picConstant);
    const QString classConstant = TrainerConst::toConstant("TRAINER_CLASS", look.klass);
    return database->classInfo.value(classConstant).title;
}

void TrainerPicPicker::setPic(const QString &picConstant) {
    this->currentPic = picConstant;
    QImage image = this->database ? this->database->picImage(picConstant) : QImage();
    setIcon(QIcon(QPixmap::fromImage(image)));
    setText(picConstant.isEmpty() ? QString("Choose look...") : picName(picConstant));
}

void TrainerPicPicker::openPopup() {
    if (!this->database) return;

    auto dialog = new QDialog(this);
    dialog->setAttribute(Qt::WA_DeleteOnClose);
    dialog->setWindowTitle("Choose Trainer Look");
    dialog->resize(760, 560);

    auto filter = new QLineEdit(dialog);
    filter->setPlaceholderText("Search (e.g. youngster, hiker, swimmer)");
    filter->setClearButtonEnabled(true);

    auto list = new QListWidget(dialog);
    list->setViewMode(QListView::IconMode);
    list->setIconSize(QSize(64, 64));
    list->setGridSize(QSize(120, 112));
    list->setResizeMode(QListView::Adjust);
    list->setMovement(QListView::Static);
    list->setWordWrap(true);
    list->setUniformItemSizes(true);

    for (const QString &pic : this->database->pics) {
        if (pic == "TRAINER_PIC_NONE") continue;
        const QString title = lookTitle(this->database, pic);
        auto item = new QListWidgetItem(QIcon(QPixmap::fromImage(this->database->picImage(pic))),
                                        title.isEmpty() ? picName(pic) : QString("%1\n%2").arg(picName(pic)).arg(title));
        item->setData(Qt::UserRole, pic);
        item->setToolTip(pic);
        list->addItem(item);
        if (pic == this->currentPic) list->setCurrentItem(item);
    }

    connect(filter, &QLineEdit::textChanged, [list](const QString &text) {
        for (int i = 0; i < list->count(); i++) {
            auto item = list->item(i);
            item->setHidden(!item->text().contains(text, Qt::CaseInsensitive)
                         && !item->data(Qt::UserRole).toString().contains(text, Qt::CaseInsensitive));
        }
    });
    // Clicking only selects; Choose (or double-click / Enter) confirms, Cancel keeps the current look.
    auto buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, dialog);
    auto chooseButton = buttons->button(QDialogButtonBox::Ok);
    chooseButton->setText("Choose");
    auto updateChoose = [list, chooseButton] {
        auto item = list->currentItem();
        chooseButton->setEnabled(item && !item->isHidden() && item->isSelected());
    };
    auto confirm = [this, dialog, list] {
        auto item = list->currentItem();
        if (!item || item->isHidden()) return;
        const QString pic = item->data(Qt::UserRole).toString();
        dialog->accept();
        if (pic == this->currentPic) return; // nothing changed
        setPic(pic);
        emit picChosen(pic);
    };
    connect(list, &QListWidget::itemSelectionChanged, dialog, updateChoose);
    connect(filter, &QLineEdit::textChanged, dialog, updateChoose);
    connect(list, &QListWidget::itemActivated, dialog, confirm);
    connect(buttons, &QDialogButtonBox::accepted, dialog, confirm);
    connect(buttons, &QDialogButtonBox::rejected, dialog, &QDialog::reject);

    auto layout = new QVBoxLayout(dialog);
    layout->addWidget(filter);
    layout->addWidget(list);
    layout->addWidget(buttons);
    if (list->currentItem()) list->scrollToItem(list->currentItem(), QAbstractItemView::PositionAtCenter);
    updateChoose();
    filter->setFocus();
    dialog->open();
}
