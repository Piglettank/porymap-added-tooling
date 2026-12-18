#include "trainermonwidget.h"
#include "collapsiblesection.h"
#include "noscrollcombobox.h"
#include "noscrollspinbox.h"

#include <QCheckBox>
#include <QCompleter>
#include <QFormLayout>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QStandardItemModel>
#include <QToolButton>
#include <QVBoxLayout>

static const QStringList statNames = {"HP", "Atk", "Def", "SpA", "SpD", "Spe"};

void TrainerMonWidget::setupCombo(NoScrollComboBox *combo, QStandardItemModel *model) {
    combo->setModel(model);
    combo->setInsertPolicy(QComboBox::NoInsert);
    combo->setMaxVisibleItems(20);
    if (combo->completer()) {
        combo->completer()->setFilterMode(Qt::MatchContains);
        combo->completer()->setCaseSensitivity(Qt::CaseInsensitive);
    }
}

void TrainerMonWidget::selectConstant(NoScrollComboBox *combo, const QString &constant, const QString &rawText) {
    const QSignalBlocker b(combo);
    auto model = combo->model();
    for (int row = 0; row < model->rowCount(); row++) {
        if (model->index(row, 0).data(Qt::UserRole).toString() == constant) {
            combo->setCurrentIndex(row);
            return;
        }
    }
    // Unknown value: show it as written so nothing is lost.
    combo->setCurrentIndex(-1);
    combo->setEditText(rawText);
}

QString TrainerMonWidget::currentConstant(NoScrollComboBox *combo) {
    int index = combo->currentIndex();
    if (index >= 0 && combo->itemText(index) == combo->currentText())
        return combo->itemData(index, Qt::UserRole).toString();
    index = combo->findText(combo->currentText(), Qt::MatchFixedString);
    return index >= 0 ? combo->itemData(index, Qt::UserRole).toString() : QString();
}

TrainerMonWidget::TrainerMonWidget(TrainerDatabase *database, const TrainerEditorModels &models, QWidget *parent)
    : QFrame(parent), database(database)
{
    setFrameShape(QFrame::StyledPanel);

    auto layout = new QVBoxLayout(this);
    layout->setContentsMargins(6, 6, 6, 6);

    // Species row
    auto speciesRow = new QHBoxLayout();
    this->label_Icon = new QLabel(this);
    this->label_Icon->setFixedSize(32, 32);
    this->combo_Species = new NoScrollComboBox(this);
    setupCombo(this->combo_Species, models.species);
    this->combo_Species->setToolTip("The Pokémon's species.");
    this->spin_Level = new NoScrollSpinBox(this);
    this->spin_Level->setRange(1, 100);
    this->spin_Level->setPrefix("Lv ");
    this->spin_Level->setToolTip("Level. The last Pokémon's level also decides the prize money.");
    this->button_Up = new QToolButton(this);
    this->button_Up->setArrowType(Qt::UpArrow);
    this->button_Up->setToolTip("Move up");
    this->button_Down = new QToolButton(this);
    this->button_Down->setArrowType(Qt::DownArrow);
    this->button_Down->setToolTip("Move down");
    this->button_Remove = new QToolButton(this);
    this->button_Remove->setIcon(QIcon(QStringLiteral(":/icons/delete.ico")));
    this->button_Remove->setToolTip("Remove this Pokémon");
    speciesRow->addWidget(this->label_Icon);
    speciesRow->addWidget(this->combo_Species, 1);
    speciesRow->addWidget(this->spin_Level);
    speciesRow->addWidget(this->button_Up);
    speciesRow->addWidget(this->button_Down);
    speciesRow->addWidget(this->button_Remove);
    layout->addLayout(speciesRow);

    // Held item
    auto form = new QFormLayout();
    this->combo_Item = new NoScrollComboBox(this);
    setupCombo(this->combo_Item, models.heldItems ? models.heldItems : models.items);
    form->addRow("Held item", this->combo_Item);
    layout->addLayout(form);

    // Advanced (moves first)
    auto advanced = new CollapsibleSection("Advanced", false, 100, this);
    auto advancedForm = new QFormLayout();
    auto movesGrid = new QGridLayout();
    for (int i = 0; i < 4; i++) {
        auto combo = new NoScrollComboBox(this);
        setupCombo(combo, models.moves);
        combo->setToolTip("If no moves are set, the Pokémon uses the last 4 moves it learns by level up.");
        this->combo_Moves.append(combo);
        movesGrid->addWidget(combo, i / 2, i % 2);
    }
    advancedForm->addRow("Moves", movesGrid);
    this->edit_Nickname = new QLineEdit(this);
    this->edit_Nickname->setMaxLength(12);
    advancedForm->addRow("Nickname", this->edit_Nickname);
    this->combo_Gender = new NoScrollComboBox(this);
    this->combo_Gender->setEditable(false);
    this->combo_Gender->addItem("Random", QString());
    this->combo_Gender->addItem("Male", "M");
    this->combo_Gender->addItem("Female", "F");
    advancedForm->addRow("Gender", this->combo_Gender);
    this->combo_Ability = new NoScrollComboBox(this);
    setupCombo(this->combo_Ability, models.abilities);
    advancedForm->addRow("Ability", this->combo_Ability);
    this->combo_Nature = new NoScrollComboBox(this);
    setupCombo(this->combo_Nature, models.natures);
    advancedForm->addRow("Nature", this->combo_Nature);
    this->combo_Ball = new NoScrollComboBox(this);
    setupCombo(this->combo_Ball, models.balls);
    advancedForm->addRow("Ball", this->combo_Ball);
    this->spin_Happiness = new NoScrollSpinBox(this);
    this->spin_Happiness->setRange(0, 255);
    this->spin_Happiness->setSpecialValueText("Default");
    advancedForm->addRow("Happiness", this->spin_Happiness);
    this->check_Shiny = new QCheckBox(this);
    advancedForm->addRow("Shiny", this->check_Shiny);
    this->combo_Tera = new NoScrollComboBox(this);
    setupCombo(this->combo_Tera, models.types);
    advancedForm->addRow("Tera type", this->combo_Tera);

    auto makeStats = [this](QList<NoScrollSpinBox *> &spins, int max, const QString &tooltip) {
        auto grid = new QGridLayout();
        for (int i = 0; i < statNames.length(); i++) {
            auto spin = new NoScrollSpinBox(this);
            spin->setRange(0, max);
            spin->setToolTip(tooltip);
            grid->addWidget(new QLabel(statNames.at(i), this), 0, i, Qt::AlignHCenter);
            grid->addWidget(spin, 1, i);
            spins.append(spin);
        }
        return grid;
    };
    advancedForm->addRow("IVs", makeStats(this->spin_IVs, 31, "Individual values, 0-31 (default 31)."));
    advancedForm->addRow("EVs", makeStats(this->spin_EVs, 255, "Effort values (default 0)."));
    advanced->setContentLayout(advancedForm);
    layout->addWidget(advanced);

    // Signals
    connect(this->combo_Species, QOverload<int>::of(&QComboBox::currentIndexChanged), [this] {
        const QString constant = currentConstant(this->combo_Species);
        if (constant.isEmpty()) return;
        this->m_mon.species = TrainerConst::toPartySpecies(constant);
        updateIcon();
        emit changed();
    });
    connect(this->spin_Level, QOverload<int>::of(&QSpinBox::valueChanged), [this](int value) {
        this->m_mon.fields.setValue("Level", QString::number(value));
        emit changed();
    });
    connect(this->combo_Item, QOverload<int>::of(&QComboBox::currentIndexChanged), [this] {
        this->m_mon.heldItem = TrainerConst::toPartyValue("ITEM", currentConstant(this->combo_Item));
        emit changed();
    });
    for (auto combo : this->combo_Moves) {
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), [this] {
            writeMoves();
            emit changed();
        });
    }
    connect(this->edit_Nickname, &QLineEdit::textEdited, [this](const QString &text) {
        this->m_mon.nickname = text.trimmed();
        emit changed();
    });
    connect(this->combo_Gender, QOverload<int>::of(&QComboBox::currentIndexChanged), [this] {
        this->m_mon.gender = this->combo_Gender->currentData().toString();
        emit changed();
    });
    auto connectField = [this](NoScrollComboBox *combo, const QString &key, const QString &prefix) {
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), [this, combo, key, prefix] {
            this->m_mon.fields.setValue(key, TrainerConst::toPartyValue(prefix, currentConstant(combo)));
            emit changed();
        });
    };
    connectField(this->combo_Ability, "Ability", "ABILITY");
    connectField(this->combo_Nature, "Nature", "NATURE");
    connectField(this->combo_Ball, "Ball", "BALL");
    connectField(this->combo_Tera, "Tera Type", "TYPE");
    connect(this->spin_Happiness, QOverload<int>::of(&QSpinBox::valueChanged), [this](int value) {
        this->m_mon.fields.setValue("Happiness", value > 0 ? QString::number(value) : QString());
        emit changed();
    });
    connect(this->check_Shiny, &QCheckBox::toggled, [this](bool checked) {
        this->m_mon.fields.setValue("Shiny", checked ? "Yes" : QString());
        emit changed();
    });
    for (auto spin : this->spin_IVs) {
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), [this] {
            writeStats("IVs", this->spin_IVs, 31);
            emit changed();
        });
    }
    for (auto spin : this->spin_EVs) {
        connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), [this] {
            writeStats("EVs", this->spin_EVs, 0);
            emit changed();
        });
    }
    connect(this->button_Up, &QToolButton::clicked, this, &TrainerMonWidget::moveUpRequested);
    connect(this->button_Down, &QToolButton::clicked, this, &TrainerMonWidget::moveDownRequested);
    connect(this->button_Remove, &QToolButton::clicked, this, &TrainerMonWidget::removeRequested);
}

void TrainerMonWidget::setMoveButtonsEnabled(bool up, bool down) {
    this->button_Up->setEnabled(up);
    this->button_Down->setEnabled(down);
}

void TrainerMonWidget::setMon(const PartyMon &mon) {
    this->m_mon = mon;
    const QSignalBlocker blockThis(this);
    QList<QWidget *> widgets = {this->combo_Species, this->spin_Level, this->combo_Item, this->edit_Nickname, this->combo_Gender,
                                this->combo_Ability, this->combo_Nature, this->combo_Ball, this->spin_Happiness, this->check_Shiny, this->combo_Tera};
    for (auto w : this->combo_Moves) widgets.append(w);
    for (auto w : this->spin_IVs) widgets.append(w);
    for (auto w : this->spin_EVs) widgets.append(w);
    QList<QSharedPointer<QSignalBlocker>> blockers;
    for (auto w : widgets) blockers.append(QSharedPointer<QSignalBlocker>::create(w));

    selectConstant(this->combo_Species, mon.speciesConstant(), mon.species);
    this->spin_Level->setValue(mon.level());
    selectConstant(this->combo_Item, mon.heldItem.isEmpty() ? QString() : TrainerConst::toConstant("ITEM", mon.heldItem), mon.heldItem);
    for (int i = 0; i < 4; i++) {
        const QString raw = mon.moves.value(i);
        selectConstant(this->combo_Moves.at(i), raw.isEmpty() ? QString() : TrainerConst::toConstant("MOVE", raw), raw);
    }
    this->edit_Nickname->setText(mon.nickname);
    this->combo_Gender->setCurrentIndex(mon.gender == "M" ? 1 : (mon.gender == "F" ? 2 : 0));
    auto selectField = [&mon](NoScrollComboBox *combo, const QString &key, const QString &prefix) {
        const QString raw = mon.fields.value(key);
        selectConstant(combo, raw.isEmpty() ? QString() : TrainerConst::toConstant(prefix, raw), raw);
    };
    selectField(this->combo_Ability, "Ability", "ABILITY");
    selectField(this->combo_Nature, "Nature", "NATURE");
    selectField(this->combo_Ball, "Ball", "BALL");
    selectField(this->combo_Tera, "Tera Type", "TYPE");
    this->spin_Happiness->setValue(mon.fields.value("Happiness").toInt());
    this->check_Shiny->setChecked(mon.fields.value("Shiny").compare("Yes", Qt::CaseInsensitive) == 0);
    readStats("IVs", this->spin_IVs, 31);
    readStats("EVs", this->spin_EVs, 0);
    updateIcon();
}

void TrainerMonWidget::updateIcon() {
    QImage icon = this->database ? this->database->speciesIcon(this->m_mon.speciesConstant()) : QImage();
    this->label_Icon->setPixmap(QPixmap::fromImage(icon));
}

void TrainerMonWidget::writeMoves() {
    // Moves are written in order without gaps; unknown (unchanged) values are kept as written.
    QStringList moves;
    for (int i = 0; i < this->combo_Moves.length(); i++) {
        auto combo = this->combo_Moves.at(i);
        const QString constant = currentConstant(combo);
        if (!constant.isEmpty()) moves.append(TrainerConst::toPartyValue("MOVE", constant));
        else if (combo->currentIndex() < 0 && !combo->currentText().isEmpty()) moves.append(this->m_mon.moves.value(i));
    }
    this->m_mon.moves = moves;
}

void TrainerMonWidget::readStats(const QString &key, const QList<NoScrollSpinBox *> &spins, int defaultValue) {
    for (auto spin : spins) spin->setValue(defaultValue);
    // e.g. '0 HP / 252 Atk / 4 Spe'
    for (const QString &part : this->m_mon.fields.value(key).split('/', Qt::SkipEmptyParts)) {
        const QStringList pieces = part.trimmed().split(' ', Qt::SkipEmptyParts);
        if (pieces.length() != 2) continue;
        const int stat = statNames.indexOf(pieces.at(1));
        if (stat >= 0) spins.at(stat)->setValue(pieces.at(0).toInt());
    }
}

void TrainerMonWidget::writeStats(const QString &key, const QList<NoScrollSpinBox *> &spins, int defaultValue) {
    QStringList parts;
    bool allDefault = true;
    for (int i = 0; i < spins.length(); i++) {
        if (spins.at(i)->value() != defaultValue) allDefault = false;
        // IVs list every stat (as the vanilla file does); EVs only list non-zero stats.
        if (key == "IVs" || spins.at(i)->value() != 0)
            parts.append(QString("%1 %2").arg(spins.at(i)->value()).arg(statNames.at(i)));
    }
    this->m_mon.fields.setValue(key, allDefault ? QString() : parts.join(" / "));
}
