#include "trainereditor.h"
#include "trainerpicpicker.h"
#include "collapsiblesection.h"
#include "noscrollcombobox.h"
#include "editor.h"
#include "project.h"
#include "map.h"
#include "events.h"
#include "eventframes.h"
#include "eventpixmapitem.h"
#include "message.h"
#include "log.h"

#include <QButtonGroup>
#include <QCheckBox>
#include <QCloseEvent>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QScrollArea>
#include <QSettings>
#include <QStandardItemModel>
#include <QTabWidget>
#include <QVBoxLayout>

namespace {

enum LineIndex { Intro = 0, Defeat, PostBattle, NotEnoughMons };
const char *lineNames[4] = {"Intro", "Defeat", "After defeat", "Not enough Pokémon"};
const char *lineHelp[4] = {
    "Said when the trainer spots you (or you talk to them) before the battle.",
    "Shown in battle when you win.",
    "Said when you talk to the trainer after beating them.",
    "Double battles only: said when you don't have two Pokémon that can battle.",
};
const char *lineLabelSuffix[4] = {"Intro", "Defeat", "PostBattle", "NotEnoughMons"};
constexpr int maxLineLength = 36; // roughly the width of the overworld text box
const QString pauseCode = QStringLiteral("{PAUSE_UNTIL_PRESS}");
const QStringList mugshotColors = {"Purple", "Green", "Pink", "Blue", "Yellow"};

QStandardItemModel *makeModel(QObject *parent, const QStringList &constants, const QString &prefix, const QString &noneText,
                              bool species = false) {
    auto model = new QStandardItemModel(parent);
    if (!noneText.isEmpty()) {
        auto item = new QStandardItem(noneText);
        item->setData(QString(), Qt::UserRole);
        model->appendRow(item);
    }
    for (const QString &constant : constants) {
        if (constant.endsWith("_NONE")) continue;
        auto item = new QStandardItem(TrainerConst::humanize(species ? "SPECIES" : prefix, constant));
        item->setData(constant, Qt::UserRole);
        item->setToolTip(constant);
        model->appendRow(item);
    }
    return model;
}

// Held items that trainers' Pokémon commonly carry, shown before the full item list.
const QStringList commonHeldItems = {
    // Common berries first: what most trainers' Pokémon hold
    "ITEM_ORAN_BERRY", "ITEM_SITRUS_BERRY", "ITEM_CHERI_BERRY", "ITEM_CHESTO_BERRY", "ITEM_PECHA_BERRY", "ITEM_RAWST_BERRY",
    "ITEM_ASPEAR_BERRY", "ITEM_PERSIM_BERRY", "ITEM_LUM_BERRY", "ITEM_LEPPA_BERRY",
    // Popular battle items
    "ITEM_LEFTOVERS", "ITEM_LIFE_ORB", "ITEM_FOCUS_SASH", "ITEM_CHOICE_BAND", "ITEM_CHOICE_SPECS", "ITEM_CHOICE_SCARF",
    "ITEM_ASSAULT_VEST", "ITEM_ROCKY_HELMET", "ITEM_EVIOLITE", "ITEM_HEAVY_DUTY_BOOTS", "ITEM_WEAKNESS_POLICY",
    "ITEM_AIR_BALLOON", "ITEM_BLACK_SLUDGE", "ITEM_LIGHT_CLAY", "ITEM_EXPERT_BELT", "ITEM_MUSCLE_BAND", "ITEM_WISE_GLASSES",
    "ITEM_SCOPE_LENS", "ITEM_QUICK_CLAW", "ITEM_KINGS_ROCK", "ITEM_BRIGHT_POWDER", "ITEM_SHELL_BELL", "ITEM_FOCUS_BAND",
    "ITEM_WHITE_HERB", "ITEM_MENTAL_HERB", "ITEM_POWER_HERB", "ITEM_FLAME_ORB", "ITEM_TOXIC_ORB",
    // Other berries that do something in battle
    "ITEM_FIGY_BERRY", "ITEM_WIKI_BERRY", "ITEM_MAGO_BERRY", "ITEM_AGUAV_BERRY", "ITEM_IAPAPA_BERRY",
    "ITEM_LIECHI_BERRY", "ITEM_GANLON_BERRY", "ITEM_SALAC_BERRY", "ITEM_PETAYA_BERRY", "ITEM_APICOT_BERRY",
    "ITEM_LANSAT_BERRY", "ITEM_STARF_BERRY", "ITEM_MICLE_BERRY", "ITEM_CUSTAP_BERRY", "ITEM_JABOCA_BERRY", "ITEM_ROWAP_BERRY",
    "ITEM_KEE_BERRY", "ITEM_MARANGA_BERRY",
    "ITEM_OCCA_BERRY", "ITEM_PASSHO_BERRY", "ITEM_WACAN_BERRY", "ITEM_RINDO_BERRY", "ITEM_YACHE_BERRY", "ITEM_CHOPLE_BERRY",
    "ITEM_KEBIA_BERRY", "ITEM_SHUCA_BERRY", "ITEM_COBA_BERRY", "ITEM_PAYAPA_BERRY", "ITEM_TANGA_BERRY", "ITEM_CHARTI_BERRY",
    "ITEM_KASIB_BERRY", "ITEM_HABAN_BERRY", "ITEM_COLBUR_BERRY", "ITEM_BABIRI_BERRY", "ITEM_CHILAN_BERRY", "ITEM_ROSELI_BERRY",
    // Type boosters
    "ITEM_CHARCOAL", "ITEM_MYSTIC_WATER", "ITEM_MIRACLE_SEED", "ITEM_MAGNET", "ITEM_NEVER_MELT_ICE", "ITEM_BLACK_BELT",
    "ITEM_POISON_BARB", "ITEM_SOFT_SAND", "ITEM_SHARP_BEAK", "ITEM_TWISTED_SPOON", "ITEM_SILVER_POWDER", "ITEM_HARD_STONE",
    "ITEM_SPELL_TAG", "ITEM_DRAGON_FANG", "ITEM_BLACK_GLASSES", "ITEM_METAL_COAT", "ITEM_SILK_SCARF", "ITEM_FAIRY_FEATHER",
};

QStandardItem *makeHeader(const QString &text) {
    auto header = new QStandardItem(text);
    header->setData(QStringLiteral("#header"), Qt::UserRole); // never matches a real constant
    header->setFlags(Qt::NoItemFlags);                        // can't be selected
    QFont font = header->font();
    font.setBold(true);
    header->setFont(font);
    return header;
}

// "None", the common held items that exist in this project, then every item (as in the plain item list).
QStandardItemModel *makeHeldItemModel(QObject *parent, const QStringList &itemNames) {
    auto model = makeModel(parent, itemNames, "ITEM", "None");
    const QSet<QString> available(itemNames.begin(), itemNames.end());
    int row = 1;
    model->insertRow(row++, makeHeader("Common held items"));
    for (const QString &constant : commonHeldItems) {
        if (!available.contains(constant)) continue;
        auto item = new QStandardItem(TrainerConst::humanize("ITEM", constant));
        item->setData(constant, Qt::UserRole);
        item->setToolTip(constant);
        model->insertRow(row++, item);
    }
    model->insertRow(row, makeHeader("All items"));
    return model;
}

// Lines in 'plain' that are probably too long for the text box.
QString lineLengthWarning(const QString &plain) {
    QStringList longLines;
    const QStringList lines = plain.split('\n');
    for (int i = 0; i < lines.length(); i++) {
        if (lines.at(i).length() > maxLineLength)
            longLines.append(QString::number(i + 1));
    }
    if (longLines.isEmpty()) return QString();
    return QString("Line %1 may be too long for the text box (about %2 characters fit).").arg(longLines.join(", ")).arg(maxLineLength);
}

} // namespace

TrainerEditor::TrainerEditor(Project *project, Editor *editor, QWidget *parent)
    : QMainWindow(parent), project(project), editor(editor), database(project ? project->getTrainerDatabase() : nullptr)
{
    setAttribute(Qt::WA_DeleteOnClose);
    setWindowTitle("Trainer Editor");
    resize(900, 820);

    buildModels();

    auto central = new QWidget(this);
    auto mainLayout = new QVBoxLayout(central);

    // Header: picture | [trainer dropdown, new, free slots] / [sprite] Name [box] caption | money
    auto header = new QHBoxLayout();
    this->picPicker = new TrainerPicPicker(this);
    this->picPicker->setDatabase(this->database);
    header->addWidget(this->picPicker, 0, Qt::AlignTop);

    // The rows sit together (6px apart) in a block centred vertically next to the picture.
    auto headerBlock = new QWidget(this);
    headerBlock->setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Maximum);
    auto headerInfo = new QVBoxLayout(headerBlock);
    headerInfo->setContentsMargins(0, 0, 0, 0);
    headerInfo->setSpacing(6);
    // Row 1: [trainer dropdown] [New Trainer] free slots
    auto topRow = new QHBoxLayout();
    this->combo_Trainer = new NoScrollComboBox(this);
    this->combo_Trainer->setToolTip("Choose a trainer to edit.");
    if (this->combo_Trainer->completer()) this->combo_Trainer->completer()->setFilterMode(Qt::MatchContains);
    topRow->addWidget(this->combo_Trainer, 1);
    this->button_NewTrainer = new QPushButton(QIcon(QStringLiteral(":/icons/add.ico")), "New Trainer...", this);
    topRow->addWidget(this->button_NewTrainer);
    this->label_FreeSlots = new QLabel(this);
    this->label_FreeSlots->setToolTip("Every trainer uses a 'defeated' flag. pokeemerald-expansion only has room for a few "
                                      "trainers past the vanilla ones (MAX_TRAINERS_COUNT in include/constants/opponents.h). "
                                      "You can also reuse a vanilla trainer you don't need.");
    topRow->addWidget(this->label_FreeSlots);
    headerInfo->addLayout(topRow);

    // Row 2: Name [box]
    auto nameRow = new QHBoxLayout();
    nameRow->addWidget(new QLabel("Name", this));
    this->edit_Name = new QLineEdit(this);
    this->edit_Name->setMaxLength(12);
    this->edit_Name->setMaximumWidth(220);
    this->edit_Name->setToolTip("The name shown in battle. Vanilla trainers use capital letters.");
    nameRow->addWidget(this->edit_Name);
    nameRow->addStretch(1);
    headerInfo->addLayout(nameRow);

    // Row 3: prize money (faint; hover for the calculation)
    this->label_Money = new QLabel(this);
    QPalette faint = this->label_Money->palette();
    faint.setColor(QPalette::WindowText, faint.color(QPalette::PlaceholderText));
    this->label_Money->setPalette(faint);
    headerInfo->addWidget(this->label_Money);
    header->addWidget(headerBlock, 1, Qt::AlignVCenter);

    mainLayout->addLayout(header);

    this->widget_Content = new QWidget(this);
    auto contentLayout = new QVBoxLayout(this->widget_Content);
    contentLayout->setContentsMargins(0, 0, 0, 0);

    auto tabs = new QTabWidget(this);
    tabs->addTab(createTeamTab(), "Team");
    tabs->addTab(createLinesTab(), "Lines");
    tabs->addTab(createDetailsTab(), "Details");
    contentLayout->addWidget(tabs, 1);
    mainLayout->addWidget(this->widget_Content, 1);

    // Bottom
    auto bottom = new QHBoxLayout();
    this->label_Status = new QLabel(this);
    this->label_Status->setWordWrap(true);
    bottom->addWidget(this->label_Status, 1);
    this->button_Revert = new QPushButton("Revert", this);
    this->button_Save = new QPushButton("Save", this);
    this->button_Save->setDefault(true);
    auto closeButton = new QPushButton("Close", this);
    bottom->addWidget(this->button_Revert);
    bottom->addWidget(this->button_Save);
    bottom->addWidget(closeButton);
    mainLayout->addLayout(bottom);
    setCentralWidget(central);

    // Signals
    connect(this->combo_Trainer, QOverload<int>::of(&QComboBox::activated), [this](int index) {
        const QString id = this->combo_Trainer->itemData(index).toString();
        if (id == this->trainer.id && this->hasTrainer) return;
        if (!confirmDiscard()) {
            const QSignalBlocker b(this->combo_Trainer);
            this->combo_Trainer->setCurrentIndex(this->combo_Trainer->findData(this->trainer.id));
            return;
        }
        openTrainer(id);
    });
    connect(this->button_NewTrainer, &QPushButton::clicked, this, &TrainerEditor::createNewTrainer);
    connect(this->picPicker, &TrainerPicPicker::picChosen, this, &TrainerEditor::choosePic);
    connect(this->edit_Name, &QLineEdit::textEdited, [this](const QString &text) {
        this->trainer.fields.setValue("Name", text);
        updateTitleAndMoney();
        setDirty();
    });
    connect(this->button_Save, &QPushButton::clicked, this, &TrainerEditor::save);
    connect(this->button_Revert, &QPushButton::clicked, [this] {
        if (this->isNewTrainer) {
            this->hasTrainer = false;
            this->isNewTrainer = false;
            setDirty(false);
            populateTrainerCombo();
            loadTrainerIntoUi();
        } else if (this->hasTrainer) {
            setDirty(false);
            openTrainer(this->trainer.id);
        }
    });
    connect(closeButton, &QPushButton::clicked, this, &QWidget::close);

    if (!this->database) {
        this->widget_Content->setEnabled(false);
        this->picPicker->setEnabled(false);
        this->edit_Name->setEnabled(false);
        this->combo_Trainer->setEnabled(false);
        this->button_NewTrainer->setEnabled(false);
        this->label_Status->setText("The trainer editor needs a pokeemerald-expansion project (src/data/trainers.party was not found).");
        return;
    }
    populateTrainerCombo();
    refreshFreeSlots();
    loadTrainerIntoUi();
}

void TrainerEditor::buildModels() {
    if (!this->database) return;
    this->models.species = makeModel(this, this->database->species, "SPECIES", QString(), true);
    this->models.moves = makeModel(this, this->database->moves, "MOVE", "-");
    this->models.items = makeModel(this, this->project->itemNames, "ITEM", "None");
    this->models.heldItems = makeHeldItemModel(this, this->project->itemNames);
    this->models.abilities = makeModel(this, this->database->abilities, "ABILITY", "Default");
    this->models.natures = makeModel(this, this->database->natures, "NATURE", "Default");
    this->models.balls = makeModel(this, this->database->balls, "BALL", "Default");
    this->models.types = makeModel(this, this->database->types, "TYPE", "None");
}

QWidget *TrainerEditor::createTeamTab() {
    auto scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    auto container = new QWidget(scroll);
    auto layout = new QVBoxLayout(container);
    this->layout_Team = new QVBoxLayout();
    layout->addLayout(this->layout_Team);
    this->button_AddMon = new QPushButton(QIcon(QStringLiteral(":/icons/add.ico")), "Add Pokémon", container);
    layout->addWidget(this->button_AddMon, 0, Qt::AlignLeft);
    layout->addStretch();
    scroll->setWidget(container);

    connect(this->button_AddMon, &QPushButton::clicked, [this] {
        PartyMon mon;
        // Start from the previous Pokémon's level, or 5.
        const int level = this->trainer.mons.isEmpty() ? 5 : this->trainer.mons.last().level();
        mon.species = this->trainer.mons.isEmpty() ? TrainerConst::toPartySpecies("SPECIES_ZIGZAGOON") : this->trainer.mons.last().species;
        mon.fields.setValue("Level", QString::number(level));
        this->trainer.mons.append(mon);
        rebuildTeam();
        setDirty();
    });
    return scroll;
}

QWidget *TrainerEditor::createLinesTab() {
    auto scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    auto container = new QWidget(scroll);
    auto layout = new QVBoxLayout(container);

    // Script
    auto scriptBox = new QGroupBox("Script", container);
    auto scriptLayout = new QVBoxLayout(scriptBox);
    this->combo_Script = new NoScrollComboBox(scriptBox);
    this->combo_Script->setEditable(false);
    this->combo_Script->setToolTip("Which battle script the object uses, and whose lines are shown below.");
    scriptLayout->addWidget(this->combo_Script);
    this->label_ScriptInfo = new QLabel(scriptBox);
    this->label_ScriptInfo->setWordWrap(true);
    scriptLayout->addWidget(this->label_ScriptInfo);

    this->group_ScriptFormat = new QGroupBox("Write the new script as", scriptBox);
    auto formatLayout = new QVBoxLayout(this->group_ScriptFormat);
    this->radio_Pory = new QRadioButton("Poryscript (scripts.pory)", this->group_ScriptFormat);
    this->radio_Asm = new QRadioButton("Assembly (.inc)", this->group_ScriptFormat);
    this->label_FormatNote = new QLabel(this->group_ScriptFormat);
    this->label_FormatNote->setWordWrap(true);
    formatLayout->addWidget(this->radio_Pory);
    formatLayout->addWidget(this->radio_Asm);
    formatLayout->addWidget(this->label_FormatNote);
    scriptLayout->addWidget(this->group_ScriptFormat);
    layout->addWidget(scriptBox);

    // Overworld lines
    auto linesBox = new QGroupBox("Overworld lines", container);
    auto linesLayout = new QVBoxLayout(linesBox);
    for (int i = 0; i < 4; i++) {
        auto row = new QWidget(linesBox);
        auto rowLayout = new QVBoxLayout(row);
        rowLayout->setContentsMargins(0, 0, 0, 4);
        auto title = new QLabel(QString("<b>%1</b> - %2").arg(lineNames[i]).arg(lineHelp[i]), row);
        title->setWordWrap(true);
        rowLayout->addWidget(title);
        this->edit_Lines[i] = new QPlainTextEdit(row);
        this->edit_Lines[i]->setPlaceholderText("Type the text. New line = line break, blank line = next text box.");
        this->edit_Lines[i]->setFixedHeight(90);
        this->edit_Lines[i]->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
        rowLayout->addWidget(this->edit_Lines[i]);
        this->label_LineInfo[i] = new QLabel(row);
        this->label_LineInfo[i]->setWordWrap(true);
        this->label_LineInfo[i]->setEnabled(false);
        rowLayout->addWidget(this->label_LineInfo[i]);
        this->widget_LineRows[i] = row;
        linesLayout->addWidget(row);

        connect(this->edit_Lines[i], &QPlainTextEdit::textChanged, [this] {
            if (this->loading) return;
            updateLinesUi();
            setDirty();
        });
    }
    layout->addWidget(linesBox);

    // In-battle lines
    auto slidesSection = new CollapsibleSection("In-battle lines (trainer slides)", false, 150, container);
    auto slidesLayout = new QVBoxLayout();
    this->widget_Slides = new QWidget(container);
    auto slidesForm = new QFormLayout(this->widget_Slides);
    auto slidesNote = new QLabel("Optional lines the trainer says during the battle, stored in src/trainer_slide.c. "
                                 "Leave a box empty to say nothing.", this->widget_Slides);
    slidesNote->setWordWrap(true);
    slidesForm->addRow(slidesNote);
    if (this->database) {
        for (const QString &slide : this->database->slideTypes) {
            auto edit = new QPlainTextEdit(this->widget_Slides);
            edit->setFixedHeight(48);
            edit->setToolTip(slide);
            auto wait = new QCheckBox("Wait for button press", this->widget_Slides);
            wait->setChecked(true);
            wait->setToolTip("Adds {PAUSE_UNTIL_PRESS}, so the battle waits until the player presses a button.");
            auto cell = new QVBoxLayout();
            cell->setSpacing(1);
            cell->addWidget(edit);
            cell->addWidget(wait);
            slidesForm->addRow(TrainerConst::humanize("TRAINER_SLIDE", slide), cell);
            this->edit_Slides.append(edit);
            this->check_SlideWait.append(wait);
            connect(edit, &QPlainTextEdit::textChanged, [this] { if (!this->loading) setDirty(); });
            connect(wait, &QCheckBox::toggled, [this] { if (!this->loading) setDirty(); });
        }
    }
    slidesLayout->addWidget(this->widget_Slides);
    slidesSection->setContentLayout(slidesLayout);
    layout->addWidget(slidesSection);
    layout->addStretch();
    scroll->setWidget(container);

    connect(this->combo_Script, QOverload<int>::of(&QComboBox::activated), [this] {
        loadScriptLines();
        setDirty();
    });
    auto formatChanged = [this] {
        if (this->loading) return;
        QSettings settings;
        settings.setValue("trainerEditor/scriptFormat/" + this->project->root, this->radio_Pory->isChecked() ? "pory" : "asm");
        updateLinesUi();
        updateStatus();
    };
    connect(this->radio_Pory, &QRadioButton::toggled, formatChanged);
    connect(this->radio_Asm, &QRadioButton::toggled, formatChanged);
    return scroll;
}

QWidget *TrainerEditor::createDetailsTab() {
    auto scroll = new QScrollArea(this);
    scroll->setWidgetResizable(true);
    auto container = new QWidget(scroll);
    auto form = new QFormLayout(container);

    this->combo_Class = new NoScrollComboBox(container);
    this->combo_Class->setToolTip("Set by the trainer's picture (click the picture to change it). The class decides the "
                                  "title shown before the name and the base prize money.");
    this->combo_Class->setEnabled(false); // follows the picture for now
    if (this->database) {
        auto model = new QStandardItemModel(this);
        for (const QString &constant : this->database->classes) {
            const QString title = this->database->classInfo.value(constant).title;
            auto item = new QStandardItem(QString("%1  (%2, base money %3)").arg(TrainerConst::humanize("TRAINER_CLASS", constant))
                                          .arg(title).arg(this->database->classMoney(constant)));
            item->setData(constant, Qt::UserRole);
            model->appendRow(item);
        }
        TrainerMonWidget::setupCombo(this->combo_Class, model);
    }
    form->addRow("Class", this->combo_Class);

    this->combo_Gender = new NoScrollComboBox(container);
    this->combo_Gender->setEditable(false);
    this->combo_Gender->addItem("Male", "Male");
    this->combo_Gender->addItem("Female", "Female");
    form->addRow("Gender", this->combo_Gender);

    this->combo_Music = new NoScrollComboBox(container);
    if (this->database) TrainerMonWidget::setupCombo(this->combo_Music, makeModel(this, this->database->music, "TRAINER_ENCOUNTER_MUSIC", QString()));
    this->combo_Music->setToolTip("The music that plays when the trainer spots you.");
    form->addRow("Encounter music", this->combo_Music);

    this->check_Double = new QCheckBox("Double battle", container);
    form->addRow(this->check_Double);

    auto itemsGrid = new QGridLayout();
    for (int i = 0; i < 4; i++) {
        auto combo = new NoScrollComboBox(container);
        if (this->models.items) TrainerMonWidget::setupCombo(combo, this->models.items);
        combo->setToolTip("Items the trainer can use in battle (e.g. potions).");
        this->combo_Items.append(combo);
        itemsGrid->addWidget(combo, i / 2, i % 2);
    }
    form->addRow("Battle items", itemsGrid);

    this->list_AI = new QListWidget(container);
    this->list_AI->setMinimumHeight(160);
    this->list_AI->setToolTip("AI flags, see include/constants/battle_ai.h.");
    if (this->database) {
        for (const QString &flag : this->database->aiFlags) {
            auto item = new QListWidgetItem(TrainerConst::humanize("AI_FLAG", flag), this->list_AI);
            item->setData(Qt::UserRole, flag);
            item->setFlags(item->flags() | Qt::ItemIsUserCheckable);
            item->setCheckState(Qt::Unchecked);
            item->setToolTip(flag);
        }
    }
    form->addRow("AI", this->list_AI);

    this->combo_Mugshot = new NoScrollComboBox(container);
    this->combo_Mugshot->setEditable(false);
    this->combo_Mugshot->addItem("None", QString());
    for (const auto &color : mugshotColors) this->combo_Mugshot->addItem(color, color);
    form->addRow("Mugshot", this->combo_Mugshot);

    this->combo_Gfx = new NoScrollComboBox(container);
    this->combo_Gfx->setToolTip("The sprite of the trainer object on the map. Only available when the editor was opened from an object.");
    if (this->project) this->combo_Gfx->addItems(this->project->gfxDefines.keys());
    form->addRow("Overworld sprite", this->combo_Gfx);
    scroll->setWidget(container);

    // Signals
    connect(this->combo_Class, QOverload<int>::of(&QComboBox::currentIndexChanged), [this] {
        if (this->loading) return;
        const QString constant = TrainerMonWidget::currentConstant(this->combo_Class);
        if (constant.isEmpty()) return;
        this->trainer.fields.setValue("Class", TrainerConst::toPartyValue("TRAINER_CLASS", constant));
        updateTitleAndMoney();
        setDirty();
    });
    connect(this->combo_Gender, QOverload<int>::of(&QComboBox::currentIndexChanged), [this] {
        if (this->loading) return;
        this->trainer.fields.setValue("Gender", this->combo_Gender->currentData().toString());
        setDirty();
    });
    connect(this->combo_Music, QOverload<int>::of(&QComboBox::currentIndexChanged), [this] {
        if (this->loading) return;
        const QString constant = TrainerMonWidget::currentConstant(this->combo_Music);
        if (constant.isEmpty()) return;
        this->trainer.fields.setValue("Music", TrainerConst::toPartyValue("TRAINER_ENCOUNTER_MUSIC", constant));
        setDirty();
    });
    connect(this->check_Double, &QCheckBox::toggled, [this](bool checked) {
        if (this->loading) return;
        if (this->trainer.fields.contains("Battle Type") && !this->trainer.fields.contains("Double Battle"))
            this->trainer.fields.setValue("Battle Type", checked ? "Doubles" : "Singles");
        else
            this->trainer.fields.setValue("Double Battle", checked ? "Yes" : "No");
        updateTitleAndMoney();
        updateLinesUi();
        setDirty();
    });
    for (auto combo : this->combo_Items) {
        connect(combo, QOverload<int>::of(&QComboBox::currentIndexChanged), [this] {
            if (this->loading) return;
            QStringList items;
            for (auto c : this->combo_Items) {
                const QString constant = TrainerMonWidget::currentConstant(c);
                if (!constant.isEmpty()) items.append(TrainerConst::toPartyValue("ITEM", constant));
            }
            this->trainer.fields.setValue("Items", items.join(" / "));
            setDirty();
        });
    }
    connect(this->list_AI, &QListWidget::itemChanged, [this] {
        if (this->loading) return;
        QStringList flags;
        for (int i = 0; i < this->list_AI->count(); i++) {
            auto item = this->list_AI->item(i);
            if (item->checkState() == Qt::Checked)
                flags.append(TrainerConst::toPartyValue("AI_FLAG", item->data(Qt::UserRole).toString()));
        }
        this->trainer.fields.setValue("AI", flags.join(" / "));
        setDirty();
    });
    connect(this->combo_Mugshot, QOverload<int>::of(&QComboBox::currentIndexChanged), [this] {
        if (this->loading) return;
        this->trainer.fields.setValue("Mugshot", this->combo_Mugshot->currentData().toString());
        setDirty();
    });
    connect(this->combo_Gfx, &QComboBox::currentTextChanged, [this](const QString &text) {
        if (this->loading) return;
        this->pendingGfx = text;
        setDirty();
    });
    return scroll;
}

void TrainerEditor::populateTrainerCombo() {
    const QSignalBlocker b(this->combo_Trainer);
    this->combo_Trainer->clear();
    for (const auto &t : this->database->trainers) {
        const QString name = t.fields.value("Name");
        const QString klass = t.fields.value("Class");
        this->combo_Trainer->addItem(QString("%1  -  %2 %3").arg(t.id).arg(klass).arg(name).trimmed(), t.id);
    }
    if (this->isNewTrainer) this->combo_Trainer->addItem(QString("%1  -  (new)").arg(this->trainer.id), this->trainer.id);
    this->combo_Trainer->setCurrentIndex(this->hasTrainer ? this->combo_Trainer->findData(this->trainer.id) : -1);
    if (!this->hasTrainer) this->combo_Trainer->setEditText(QString());
    this->combo_Trainer->lineEdit()->setPlaceholderText("Choose a trainer or create a new one");
}

void TrainerEditor::refreshFreeSlots() {
    const int free = this->database->numFreeTrainerSlots() - (this->isNewTrainer ? 1 : 0);
    this->label_FreeSlots->setText(QString("Free trainer slots: %1").arg(qMax(0, free)));
    this->button_NewTrainer->setEnabled(free > 0 && !this->isNewTrainer);
    this->button_NewTrainer->setToolTip(free > 0 ? "Add a new TRAINER_ constant and party."
                                                 : "There are no free trainer slots. Reuse an existing trainer, or raise MAX_TRAINERS_COUNT in opponents.h.");
}

void TrainerEditor::openForObject(Map *map, ObjectEvent *object) {
    this->map = map;
    this->object = object;
    this->pendingGfx = object ? object->getGfx() : QString();
    if (object && this->database) {
        const TrainerScriptInfo info = this->database->findScript(object->getScript());
        if (!info.trainerId.isEmpty() && this->database->trainer(info.trainerId)) {
            openTrainer(info.trainerId);
            return;
        }
    }
    loadTrainerIntoUi();
}

bool TrainerEditor::openTrainer(const QString &trainerId) {
    if (!this->database) return false;
    const PartyTrainer *t = this->database->trainer(trainerId);
    if (!t) return false;
    this->trainer = *t;
    this->hasTrainer = true;
    this->isNewTrainer = false;
    if (!objectStillExists()) this->pendingGfx = this->database->looks.value(this->trainer.picConstant()).gfx;
    populateTrainerCombo();
    refreshFreeSlots();
    loadTrainerIntoUi();
    setDirty(false);
    return true;
}

bool TrainerEditor::objectStillExists() const {
    return this->map && this->object && this->map->getEvents(Event::Group::Object).contains(this->object);
}

QString TrainerEditor::linkedObjectScript() const {
    return objectStillExists() ? this->object->getScript() : QString();
}

void TrainerEditor::loadTrainerIntoUi() {
    this->loading = true;
    this->widget_Content->setEnabled(this->hasTrainer);
    this->picPicker->setEnabled(this->hasTrainer);
    this->edit_Name->setEnabled(this->hasTrainer);
    this->combo_Gfx->setEnabled(objectStillExists());

    if (this->hasTrainer) {
        this->picPicker->setPic(this->trainer.picConstant());
        this->edit_Name->setText(this->trainer.fields.value("Name"));
        TrainerMonWidget::selectConstant(this->combo_Class, this->trainer.classConstant(), this->trainer.fields.value("Class"));
        this->combo_Gender->setCurrentIndex(this->trainer.fields.value("Gender").compare("Female", Qt::CaseInsensitive) == 0 ? 1 : 0);
        const QString music = this->trainer.fields.value("Music");
        TrainerMonWidget::selectConstant(this->combo_Music, TrainerConst::toConstant("TRAINER_ENCOUNTER_MUSIC", music), music);
        this->check_Double->setChecked(this->trainer.isDoubleBattle());
        const QStringList items = this->trainer.fields.value("Items").split('/', Qt::SkipEmptyParts);
        for (int i = 0; i < this->combo_Items.length(); i++) {
            const QString raw = items.value(i).trimmed();
            TrainerMonWidget::selectConstant(this->combo_Items.at(i), raw.isEmpty() ? QString() : TrainerConst::toConstant("ITEM", raw), raw);
        }
        QSet<QString> aiFlags;
        for (const QString &flag : this->trainer.fields.value("AI").split('/', Qt::SkipEmptyParts))
            aiFlags.insert(TrainerConst::toConstant("AI_FLAG", flag.trimmed()));
        for (int i = 0; i < this->list_AI->count(); i++) {
            auto item = this->list_AI->item(i);
            item->setCheckState(aiFlags.contains(item->data(Qt::UserRole).toString()) ? Qt::Checked : Qt::Unchecked);
        }
        const int mugshot = this->combo_Mugshot->findData(this->trainer.fields.value("Mugshot"), Qt::UserRole, Qt::MatchFixedString);
        this->combo_Mugshot->setCurrentIndex(qMax(0, mugshot));
    } else {
        this->picPicker->setPic(QString());
        this->edit_Name->clear();
    }
    this->combo_Gfx->setTextItem(this->pendingGfx);
    rebuildTeam();
    loadScriptLines();
    this->loading = false;
    updateTitleAndMoney();
    updateStatus();
}

void TrainerEditor::rebuildTeam() {
    for (auto widget : this->monWidgets) widget->deleteLater();
    this->monWidgets.clear();
    if (!this->hasTrainer) return;

    for (int i = 0; i < this->trainer.mons.length(); i++) {
        auto widget = new TrainerMonWidget(this->database, this->models, this);
        widget->setMon(this->trainer.mons.at(i));
        widget->setMoveButtonsEnabled(i > 0, i < this->trainer.mons.length() - 1);
        this->layout_Team->addWidget(widget);
        this->monWidgets.append(widget);

        connect(widget, &TrainerMonWidget::changed, [this, widget] {
            int index = this->monWidgets.indexOf(widget);
            if (index < 0) return;
            this->trainer.mons[index] = widget->mon();
            updateTitleAndMoney();
            setDirty();
        });
        connect(widget, &TrainerMonWidget::removeRequested, [this, widget] {
            int index = this->monWidgets.indexOf(widget);
            if (index < 0) return;
            this->trainer.mons.removeAt(index);
            rebuildTeam();
            setDirty();
        });
        auto move = [this, widget](int delta) {
            int index = this->monWidgets.indexOf(widget);
            int target = index + delta;
            if (index < 0 || target < 0 || target >= this->trainer.mons.length()) return;
            this->trainer.mons.swapItemsAt(index, target);
            rebuildTeam();
            setDirty();
        };
        connect(widget, &TrainerMonWidget::moveUpRequested, [move] { move(-1); });
        connect(widget, &TrainerMonWidget::moveDownRequested, [move] { move(1); });
    }
    this->button_AddMon->setEnabled(this->trainer.mons.length() < 6);
    updateTitleAndMoney();
}

void TrainerEditor::updateTitleAndMoney() {
    if (!this->hasTrainer) {
        this->label_Money->clear();
        this->label_Money->setToolTip(QString());
        return;
    }
    const QString classConstant = this->trainer.classConstant();

    if (this->trainer.mons.isEmpty()) {
        this->label_Money->setText("Prize money: -");
        this->label_Money->setToolTip("Add a Pokémon to see the prize money.");
        return;
    }
    const PartyMon &last = this->trainer.mons.last();
    const int level = last.level();
    const int base = this->database->classMoney(classConstant);
    const bool isDouble = this->trainer.isDoubleBattle();
    const int money = 4 * level * base * (isDouble ? 2 : 1);
    this->label_Money->setText(QString("Prize money: ₽%1").arg(money));
    // Short form, e.g. "Bug Catcher (base 4) × 4 × Wurmple Lv 5 = ₽80". The × 4 is fixed in the game's formula.
    QString details = QString("%1 (base %2) × 4 × %3 Lv %4")
                          .arg(TrainerConst::humanize("TRAINER_CLASS", classConstant)).arg(base)
                          .arg(TrainerConst::humanize("SPECIES", last.speciesConstant())).arg(level);
    if (isDouble) details += " × 2 (double)";
    details += QString(" = ₽%1").arg(money);
    this->label_Money->setToolTip(details);
}

void TrainerEditor::choosePic(const QString &pic) {
    if (!this->hasTrainer) return;
    this->trainer.fields.setValue("Pic", TrainerConst::toPartyValue("TRAINER_PIC", pic));
    const TrainerLook look = this->database->looks.value(pic);
    if (!look.klass.isEmpty()) this->trainer.fields.setValue("Class", look.klass);
    if (!look.gender.isEmpty()) this->trainer.fields.setValue("Gender", look.gender);
    if (!look.music.isEmpty()) this->trainer.fields.setValue("Music", look.music);
    // The sprite follows the picture. If no sprite matches, an unlinked preview shows nothing rather than a stale one;
    // a linked object keeps its current sprite.
    if (!look.gfx.isEmpty()) this->pendingGfx = look.gfx;
    else if (!objectStillExists()) this->pendingGfx.clear();
    loadTrainerIntoUi();
    setDirty();
}

// ---------------------------------------------------------------------------------------------------------------------
// Lines
// ---------------------------------------------------------------------------------------------------------------------

void TrainerEditor::loadScriptLines() {
    const bool wasLoading = this->loading;
    this->loading = true;

    // Decide which script's lines to show.
    const QString previousChoice = this->combo_Script->currentData().toString();
    this->trainerScripts = this->hasTrainer && !this->isNewTrainer ? this->database->scriptsForTrainer(this->trainer.id) : QList<TrainerScriptInfo>();
    const QString objectScript = linkedObjectScript();
    const bool objectBattlesTrainer = !objectScript.isEmpty()
        && std::any_of(this->trainerScripts.begin(), this->trainerScripts.end(), [&](const TrainerScriptInfo &s) { return s.scriptLabel == objectScript; });

    {
        const QSignalBlocker b(this->combo_Script);
        this->combo_Script->clear();
        for (const auto &s : this->trainerScripts) {
            QString text = s.scriptLabel;
            if (s.scriptLabel == objectScript) text += "  (this object's script)";
            else text += QString("  -  %1").arg(usedOnText(s.scriptLabel));
            const int row = this->combo_Script->count();
            this->combo_Script->addItem(text, s.scriptLabel);
            this->combo_Script->setItemData(row, usedOnText(s.scriptLabel), Qt::ToolTipRole);
        }
        if (objectStillExists() && this->hasTrainer && !objectBattlesTrainer)
            this->combo_Script->addItem("Create a new script for this object", QString());

        int index = this->combo_Script->findData(previousChoice);
        if (objectBattlesTrainer) index = this->combo_Script->findData(objectScript);
        else if (index < 0 && objectStillExists()) index = this->combo_Script->findData(QString()); // prefer creating one for the object
        if (index < 0) index = 0;
        this->combo_Script->setCurrentIndex(index);
    }

    const QString chosen = this->combo_Script->currentData().toString();
    this->script = TrainerScriptInfo();
    for (const auto &s : this->trainerScripts)
        if (s.scriptLabel == chosen) this->script = s;

    // Texts
    for (int i = 0; i < 4; i++) {
        this->texts[i] = TrainerText();
        this->originalPlain[i].clear();
    }
    if (!this->script.scriptLabel.isEmpty()) {
        const QString labels[4] = {this->script.introLabel, this->script.defeatLabel, this->script.postBattleLabel, this->script.notEnoughMonsLabel};
        for (int i = 0; i < 4; i++) {
            this->texts[i] = this->database->readText(labels[i]);
            this->originalPlain[i] = TrainerDatabase::gameStringToPlain(this->texts[i].gameString);
        }
    }
    for (int i = 0; i < 4; i++) this->edit_Lines[i]->setPlainText(this->originalPlain[i]);

    // Default script format
    const QString mapName = this->map ? this->map->name() : QString();
    const bool mapHasPory = !mapName.isEmpty() && QFileInfo::exists(this->database->mapScriptsPath(mapName, true));
    QSettings settings;
    const QString remembered = settings.value("trainerEditor/scriptFormat/" + this->project->root).toString();
    const bool poryAvailable = this->database->hasPoryscriptTool();
    bool usePory = remembered.isEmpty() ? mapHasPory : remembered == "pory";
    if (!poryAvailable) usePory = false;
    this->radio_Pory->setEnabled(poryAvailable);
    this->radio_Pory->setToolTip(poryAvailable ? QString() : "tools/poryscript/poryscript was not found in this project.");
    (usePory ? this->radio_Pory : this->radio_Asm)->setChecked(true);

    // Slides
    this->originalSlides.clear();
    this->slidesEditable = true;
    if (this->hasTrainer && !this->isNewTrainer)
        this->slidesEditable = this->database->readSlides(this->trainer.id, &this->originalSlides);
    for (int i = 0; i < this->edit_Slides.length(); i++) {
        QString value = this->originalSlides.value(this->database->slideTypes.value(i));
        const bool wait = value.isEmpty() || value.endsWith(pauseCode);
        if (value.endsWith(pauseCode)) value.chop(pauseCode.length());
        this->edit_Slides.at(i)->setPlainText(TrainerDatabase::gameStringToPlain(value));
        this->check_SlideWait.at(i)->setChecked(wait);
    }
    this->widget_Slides->setEnabled(this->slidesEditable);
    this->widget_Slides->setToolTip(this->slidesEditable ? QString()
        : "This trainer's slides in src/trainer_slide.c use something other than COMPOUND_STRING, so they can't be edited here.");

    this->loading = wasLoading;
    updateLinesUi();
}

bool TrainerEditor::willCreateScript() const {
    return this->hasTrainer && objectStillExists() && this->script.scriptLabel.isEmpty();
}

TrainerDatabase::ScriptFormat TrainerEditor::chosenFormat() const {
    return this->radio_Pory->isChecked() ? TrainerDatabase::ScriptFormat::Poryscript : TrainerDatabase::ScriptFormat::Asm;
}

void TrainerEditor::updateLinesUi() {
    const bool creating = willCreateScript();
    const bool hasScript = !this->script.scriptLabel.isEmpty();
    const bool isDouble = this->hasTrainer && this->trainer.isDoubleBattle();
    const QString root = this->project->root + "/";
    auto relative = [&root](const QString &path) { return QString(path).remove(root); };

    this->combo_Script->setVisible(this->combo_Script->count() > 0);
    this->group_ScriptFormat->setVisible(creating);
    if (creating) {
        const QString mapName = this->map ? this->map->name() : QString();
        const bool mapHasPory = QFileInfo::exists(this->database->mapScriptsPath(mapName, true));
        this->label_ScriptInfo->setText(QString("A new script will be created for the object on %1 when you save.").arg(mapName));
        if (mapHasPory && chosenFormat() == TrainerDatabase::ScriptFormat::Asm)
            this->label_FormatNote->setText("This map has a scripts.pory (its scripts.inc is generated from it), so the assembly "
                                            "is added inside a raw `...` block in scripts.pory.");
        else if (!mapHasPory && chosenFormat() == TrainerDatabase::ScriptFormat::Poryscript)
            this->label_FormatNote->setText("This map has no scripts.pory yet. One will be created with the current scripts.inc "
                                            "wrapped in a raw `...` block, and make will generate scripts.inc from it.");
        else
            this->label_FormatNote->setText(QString("Added to the end of %1.")
                                            .arg(relative(this->database->mapScriptsPath(mapName, mapHasPory))));
    } else if (hasScript) {
        this->label_ScriptInfo->setText(QString("%1 in %2 (%3)<br>%4").arg(this->script.command).arg(relative(this->script.filepath))
                                        .arg(this->script.isPoryscript ? "poryscript" : "assembly")
                                        .arg(usedOnText(this->script.scriptLabel)));
    } else if (this->hasTrainer) {
        this->label_ScriptInfo->setText("No script battles this trainer yet. Open the editor from a trainer object on the map "
                                        "(Open Trainer Editor) to create one.");
    } else {
        this->label_ScriptInfo->clear();
    }

    for (int i = 0; i < 4; i++) {
        const bool needed = (i != NotEnoughMons) || isDouble || (hasScript && !this->script.notEnoughMonsLabel.isEmpty());
        this->widget_LineRows[i]->setVisible(needed);

        QString info;
        bool editable = false;
        if (creating) {
            editable = true;
            info = QString("Will be created as %1").arg(uniqueLabel(QString("%1_Text_%2%3")
                       .arg(this->map ? this->map->name() : QString()).arg(TrainerConst::humanize("TRAINER", this->trainer.id).remove(' '))
                       .arg(lineLabelSuffix[i])));
        } else if (hasScript) {
            const TrainerText &text = this->texts[i];
            switch (text.kind) {
            case TrainerText::Kind::Asm:
            case TrainerText::Kind::PoryText:
                editable = true;
                info = QString("%1 in %2").arg(text.label).arg(relative(text.filepath));
                break;
            case TrainerText::Kind::Inline:
                info = "Written inline or with format() in poryscript. Edit it in the script file.";
                break;
            case TrainerText::Kind::None:
                info = text.label.isEmpty() || text.label == "NULL" ? QString("This script has no %1 line.").arg(QString(lineNames[i]).toLower())
                                                                     : QString("Couldn't find the text %1.").arg(text.label);
                break;
            }
        } else {
            info = "No script.";
        }
        const QString warning = lineLengthWarning(this->edit_Lines[i]->toPlainText());
        if (!warning.isEmpty()) info += "<br><font color='#c0392b'>" + warning + "</font>";
        this->label_LineInfo[i]->setText(info);
        this->edit_Lines[i]->setReadOnly(!editable);
    }
}

QString TrainerEditor::usedOnText(const QString &scriptLabel) const {
    const QStringList maps = this->database->mapsUsingScript(scriptLabel);
    if (maps.isEmpty()) return "not used by any object on a map";
    return QString("used on %1").arg(maps.join(", "));
}

QString TrainerEditor::uniqueLabel(const QString &base) const {
    QString label = base;
    int suffix = 2;
    while (this->database->hasLabel(label)) label = QString("%1_%2").arg(base).arg(suffix++);
    return label;
}

// ---------------------------------------------------------------------------------------------------------------------
// New trainers, saving
// ---------------------------------------------------------------------------------------------------------------------

void TrainerEditor::createNewTrainer() {
    if (!confirmDiscard()) return;
    bool ok;
    const QString name = QInputDialog::getText(this, "New Trainer", "Trainer name (e.g. Joey):", QLineEdit::Normal, QString(), &ok).trimmed();
    if (!ok || name.isEmpty()) return;

    QString base = TrainerConst::toConstant("TRAINER", name);
    QString id = base;
    int suffix = 2;
    while (this->database->trainer(id) || !this->project->isValidNewIdentifier(id)) id = QString("%1_%2").arg(base).arg(suffix++);

    // Start from the look the object already has (if it matches a pic), else a Youngster.
    QString pic = "TRAINER_PIC_YOUNGSTER";
    if (objectStillExists()) {
        for (const auto &look : this->database->looks)
            if (!look.gfx.isEmpty() && look.gfx == this->object->getGfx()) { pic = look.pic; break; }
    }
    const TrainerLook look = this->database->looks.value(pic);

    PartyTrainer t;
    t.id = id;
    t.fields.setValue("Name", name.toUpper());
    t.fields.setValue("Class", look.klass.isEmpty() ? "Youngster" : look.klass);
    t.fields.setValue("Pic", TrainerConst::toPartyValue("TRAINER_PIC", pic));
    t.fields.setValue("Gender", look.gender.isEmpty() ? "Male" : look.gender);
    t.fields.setValue("Music", look.music.isEmpty() ? "Male" : look.music);
    t.fields.setValue("Double Battle", "No");
    t.fields.setValue("AI", "Check Bad Move");
    PartyMon mon;
    mon.species = TrainerConst::toPartySpecies("SPECIES_ZIGZAGOON");
    mon.fields.setValue("Level", "5");
    t.mons.append(mon);

    this->trainer = t;
    this->hasTrainer = true;
    this->isNewTrainer = true;
    if (!look.gfx.isEmpty()) this->pendingGfx = look.gfx;
    populateTrainerCombo();
    refreshFreeSlots();
    loadTrainerIntoUi();
    setDirty();
}

void TrainerEditor::setDirty(bool newDirty) {
    if (this->loading) return;
    this->dirty = newDirty;
    setWindowTitle(QString("Trainer Editor%1").arg(this->dirty ? " *" : ""));
    updateStatus();
}

void TrainerEditor::updateStatus() {
    this->button_Save->setEnabled(this->hasTrainer && this->dirty);
    this->button_Revert->setEnabled(this->hasTrainer && this->dirty);
    if (!this->hasTrainer) {
        this->label_Status->setText(this->database ? "Choose a trainer, or create a new one." : this->label_Status->text());
        return;
    }
    QStringList actions;
    if (this->isNewTrainer) actions.append(QString("add %1 to opponents.h").arg(this->trainer.id));
    if (willCreateScript()) actions.append(QString("create a %1 script").arg(chosenFormat() == TrainerDatabase::ScriptFormat::Poryscript ? "poryscript" : "assembly"));
    if (objectStillExists()) actions.append("update the map object");
    this->label_Status->setText(actions.isEmpty() ? QString() : "Saving will also " + actions.join(", ") + ".");
}

bool TrainerEditor::confirmDiscard() {
    if (!this->dirty) return true;
    auto result = QMessageBox::question(this, "Trainer Editor", "Save your changes to this trainer?",
                                        QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel, QMessageBox::Save);
    if (result == QMessageBox::Cancel) return false;
    if (result == QMessageBox::Save) return save();
    this->dirty = false;
    this->isNewTrainer = false;
    return true;
}

bool TrainerEditor::save() {
    if (!this->hasTrainer) return false;
    QString error;
    auto fail = [this, &error](const QString &what) {
        ErrorMessage::show(QString("Could not save the trainer: %1").arg(what), error, this);
        return false;
    };
    if (this->trainer.mons.isEmpty())
        return fail("a trainer needs at least one Pokémon.");

    // 1. Trainer id
    if (this->isNewTrainer) {
        if (!this->database->addTrainerId(this->trainer.id, &error)) return fail("adding the trainer id");
    }
    // 2. Party
    if (!this->database->saveTrainer(this->trainer, &error)) return fail("writing trainers.party");
    this->isNewTrainer = false;

    // 3. Lines
    const bool creating = willCreateScript();
    QString newScriptLabel;
    if (creating) {
        const QString mapName = this->map->name();
        const QString name = TrainerConst::humanize("TRAINER", this->trainer.id).remove(' ');
        TrainerDatabase::NewScript ns;
        ns.mapName = mapName;
        ns.trainerId = this->trainer.id;
        ns.isDouble = this->trainer.isDoubleBattle();
        ns.scriptLabel = uniqueLabel(QString("%1_EventScript_%2").arg(mapName).arg(name));
        QString *labels[4] = {&ns.introLabel, &ns.defeatLabel, &ns.postBattleLabel, &ns.notEnoughMonsLabel};
        QString *textsOut[4] = {&ns.introText, &ns.defeatText, &ns.postBattleText, &ns.notEnoughMonsText};
        for (int i = 0; i < 4; i++) {
            *labels[i] = uniqueLabel(QString("%1_Text_%2%3").arg(mapName).arg(name).arg(lineLabelSuffix[i]));
            QString plain = this->edit_Lines[i]->toPlainText();
            if (plain.trimmed().isEmpty()) plain = "...";
            *textsOut[i] = TrainerDatabase::plainToGameString(plain);
        }
        if (!this->database->writeNewScript(ns, chosenFormat(), &error)) return fail("writing the new script");
        newScriptLabel = ns.scriptLabel;
    } else if (!this->script.scriptLabel.isEmpty()) {
        for (int i = 0; i < 4; i++) {
            const QString plain = this->edit_Lines[i]->toPlainText();
            if (this->edit_Lines[i]->isReadOnly() || plain == this->originalPlain[i]) continue;
            if (!this->database->writeText(this->texts[i], TrainerDatabase::plainToGameString(plain), &error))
                return fail(QString("writing the %1 text").arg(lineNames[i]));
        }
    }

    // 4. Slides
    if (this->slidesEditable) {
        QMap<QString, QString> slides;
        for (int i = 0; i < this->edit_Slides.length(); i++) {
            const QString plain = this->edit_Slides.at(i)->toPlainText();
            if (plain.trimmed().isEmpty()) continue;
            slides.insert(this->database->slideTypes.value(i),
                          TrainerDatabase::plainToGameString(plain) + (this->check_SlideWait.at(i)->isChecked() ? pauseCode : QString()));
        }
        if (slides != this->originalSlides && !this->database->writeSlides(this->trainer.id, slides, &error))
            return fail("writing src/trainer_slide.c");
    }

    // 5. Map object
    if (objectStillExists()) {
        bool changed = false;
        QString targetScript = newScriptLabel;
        if (targetScript.isEmpty() && !this->script.scriptLabel.isEmpty() && this->object->getScript() != this->script.scriptLabel)
            targetScript = this->script.scriptLabel;
        if (!targetScript.isEmpty()) {
            this->object->setScript(targetScript);
            this->database->noteScriptOnMap(targetScript, this->map->name());
            changed = true;
        }
        if (!this->pendingGfx.isEmpty() && this->object->getGfx() != this->pendingGfx) {
            this->object->setGfx(this->pendingGfx);
            if (this->object->getPixmapItem()) this->object->getPixmapItem()->render(this->project);
            changed = true;
        }
        if (changed) {
            this->object->modify();
            this->map->invalidateScripts();
            if (auto frame = this->object->getEventFrame()) {
                frame->invalidateUi();
                frame->invalidateValues();
                frame->initialize();
            }
        }
    }

    logInfo(QString("Saved trainer %1").arg(this->trainer.id));
    this->dirty = false;
    openTrainer(this->trainer.id);
    this->label_Status->setText(QString("Saved %1.%2").arg(this->trainer.id)
                                .arg(objectStillExists() ? " Remember to save the map too." : QString()));
    return true;
}

void TrainerEditor::closeEvent(QCloseEvent *event) {
    if (!confirmDiscard()) {
        event->ignore();
        return;
    }
    event->accept();
}
