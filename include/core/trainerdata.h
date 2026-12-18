#pragma once
#ifndef TRAINERDATA_H
#define TRAINERDATA_H

// Reading and writing pokeemerald-expansion trainer data:
//  - src/data/trainers.party       (trainer + team, parsed by tools/trainerproc)
//  - include/constants/opponents.h (TRAINER_* ids)
//  - map scripts (.inc or .pory)   (trainerbattle_* scripts and their texts)
//  - src/trainer_slide.c           (in-battle lines)
//
// Edits are always limited to the affected block so that the rest of each file is left byte-for-byte unchanged.

#include <QString>
#include <QStringList>
#include <QList>
#include <QPair>
#include <QHash>
#include <QMap>
#include <QImage>

class Project;

namespace TrainerConst {
    // Mirrors trainerproc's 'fprint_constant': 'Aqua Grunt M' -> 'TRAINER_PIC_AQUA_GRUNT_M'.
    QString toConstant(const QString &prefix, const QString &text);
    // Mirrors trainerproc's 'fprint_species': 'Mr. Mime' -> 'SPECIES_MR_MIME'.
    QString toSpeciesConstant(const QString &text);
    // 'TRAINER_PIC_AQUA_GRUNT_M' -> 'Aqua Grunt M' (for display, and for writing when it converts back exactly).
    QString humanize(const QString &prefix, const QString &constant);
    // The value to write for 'constant': the readable form if trainerproc converts it back exactly, else the constant.
    QString toPartyValue(const QString &prefix, const QString &constant);
    QString toPartySpecies(const QString &constant);
}

// An ordered list of 'Key: Value' fields, preserving keys we don't know about.
struct PartyFields {
    QList<QPair<QString, QString>> items;

    QString value(const QString &key) const;
    bool contains(const QString &key) const;
    // An empty value removes the field. New fields are appended (or inserted before 'beforeKey' if given).
    void setValue(const QString &key, const QString &value);
};

struct PartyMon {
    QString nickname;
    QString species;    // raw, as written (e.g. 'Wurmple' or 'SPECIES_WURMPLE')
    QString gender;     // '', 'M' or 'F'
    QString heldItem;   // raw, as written
    PartyFields fields; // Level, IVs, EVs, Ability, Nature, ...
    QStringList moves;  // raw, as written

    QString speciesConstant() const { return TrainerConst::toSpeciesConstant(species); }
    int level() const; // Defaults to 100, like trainerproc.
};

struct PartyTrainer {
    QString id;          // TRAINER_*
    QStringList preamble; // Lines between the '===' header and the first field (normally none)
    PartyFields fields;  // Name, Class, Pic, Gender, Music, Double Battle, AI, ...
    QList<PartyMon> mons;

    QString originalText; // The exact text of this block in the file ('' for new trainers)

    QString serialize() const;
    bool isDoubleBattle() const;
    QString picConstant() const { return TrainerConst::toConstant("TRAINER_PIC", fields.value("Pic")); }
    QString classConstant() const { return TrainerConst::toConstant("TRAINER_CLASS", fields.value("Class")); }
};

// A trainerbattle_* command found in a script.
struct TrainerScriptInfo {
    QString scriptLabel;
    QString filepath;          // file containing the script
    bool isPoryscript = false; // script{} block (as opposed to asm, which may also be inside a .pory raw block)
    QString command;           // e.g. 'trainerbattle_single'
    QString trainerId;
    QString introLabel;
    QString defeatLabel;
    QString notEnoughMonsLabel;
    QString postBattleLabel;   // first msgbox after the battle command
};

// Where a text label is defined, and its contents.
struct TrainerText {
    enum class Kind { None, Asm, PoryText, Inline };
    Kind kind = Kind::None;
    QString label;
    QString filepath;
    QString gameString; // e.g. "Hello!\nNice to\lmeet you$" (without the '$' for PoryText)
};

struct TrainerClassInfo {
    QString title; // e.g. 'BUG CATCHER'
    int money = 5;
};

// Suggested appearance for each trainer pic, learned from the project's existing trainers.
struct TrainerLook {
    QString pic;     // TRAINER_PIC_*
    QString klass;   // raw party value for Class
    QString gender;  // raw party value for Gender
    QString music;   // raw party value for Music
    QString gfx;     // OBJ_EVENT_GFX_* ('' if none was found)
    bool gfxGuessed = false; // gfx comes from the pic's name, not from an existing trainer on a map
};

class TrainerDatabase {
public:
    explicit TrainerDatabase(Project *project);

    bool load(QString *error);
    bool isLoaded() const { return loaded; }

    // Constant lists
    QStringList species, moves, abilities, natures, balls, types, pics, classes, music, aiFlags;

    // Lookups
    QMap<QString, TrainerClassInfo> classInfo;   // TRAINER_CLASS_* -> title/money
    QMap<QString, QString> picImagePaths;        // TRAINER_PIC_* -> absolute png path
    QMap<QString, TrainerLook> looks;            // TRAINER_PIC_* -> suggested look
    QStringList slideTypes;                      // TRAINER_SLIDE_* (without NONE/COUNT)

    // Trainers (in file order)
    QList<PartyTrainer> trainers;
    int indexOfTrainer(const QString &id) const;
    const PartyTrainer *trainer(const QString &id) const;
    QStringList trainerIds() const;

    // Ids
    int numFreeTrainerSlots(int *maxSlots = nullptr) const;

    // Scripts. 'scriptsForTrainer' lists every script that battles the trainer.
    TrainerScriptInfo findScript(const QString &scriptLabel);
    QList<TrainerScriptInfo> scriptsForTrainer(const QString &trainerId);
    TrainerText readText(const QString &label);
    void invalidateScriptIndex() { scriptIndexBuilt = false; }
    bool hasLabel(const QString &label);

    // Images
    QImage picImage(const QString &picConstant) const;
    QImage speciesIcon(const QString &speciesConstant) const;

    // Money
    int classMoney(const QString &classConstant) const;

    // Maps whose objects use a script (from every map.json, read at load).
    QStringList mapsUsingScript(const QString &scriptLabel) const { return this->scriptMaps.value(scriptLabel); }
    void noteScriptOnMap(const QString &scriptLabel, const QString &mapName);

    // Writing. All return false and set 'error' on failure.
    bool saveTrainer(const PartyTrainer &trainer, QString *error);
    bool addTrainerId(const QString &id, QString *error);
    bool writeText(const TrainerText &text, const QString &newGameString, QString *error);
    bool readSlides(const QString &trainerId, QMap<QString, QString> *slides);
    bool writeSlides(const QString &trainerId, const QMap<QString, QString> &slides, QString *error);

    enum class ScriptFormat { Asm, Poryscript };
    struct NewScript {
        QString mapName;
        QString scriptLabel;
        QString trainerId;
        bool isDouble = false;
        QString introLabel, defeatLabel, postBattleLabel, notEnoughMonsLabel;
        QString introText, defeatText, postBattleText, notEnoughMonsText; // game strings, without '$'
    };
    bool hasPoryscriptTool() const;
    QString mapScriptsPath(const QString &mapName, bool pory) const;
    bool writeNewScript(const NewScript &script, ScriptFormat format, QString *error);

    // Text conversion between game strings and the plain text shown in the editor.
    static QString gameStringToPlain(QString gameString);
    static QString plainToGameString(const QString &plain);

private:
    Project *project;
    bool loaded = false;

    struct ScriptLocation {
        QString filepath;
        bool isPoryscript = false;
    };
    bool scriptIndexBuilt = false;
    QHash<QString, ScriptLocation> scriptLabels;   // every script/text label -> file
    QHash<QString, QStringList> trainerToScripts;   // TRAINER_* -> script labels battling it
    QHash<QString, QStringList> scriptMaps;         // script label -> map names with an object using it

    QString path(const QString &relative) const;
    QString partyPath() const;
    bool readTrainers(QString *error);
    void readClassInfo();
    void readPicPaths();
    void learnLooks();
    void buildScriptIndex();
    bool writeFile(const QString &filepath, const QString &text, QString *error);
};

#endif // TRAINERDATA_H
