#include "trainerdata.h"
#include "project.h"
#include "config.h"
#include "log.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

namespace {

QString readTextFile(const QString &filepath, bool *ok = nullptr) {
    QFile file(filepath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (ok) *ok = false;
        return QString();
    }
    if (ok) *ok = true;
    return QString::fromUtf8(file.readAll());
}

// Returns the most common value in 'counts' (ties broken alphabetically).
QString mostCommon(const QHash<QString, int> &counts) {
    QString best;
    int bestCount = 0;
    for (auto it = counts.constBegin(); it != counts.constEnd(); it++) {
        if (it.key().isEmpty()) continue;
        if (it.value() > bestCount || (it.value() == bestCount && it.key() < best)) {
            best = it.key();
            bestCount = it.value();
        }
    }
    return best;
}

QStringList withoutCountNames(QStringList names) {
    names.erase(std::remove_if(names.begin(), names.end(), [](const QString &name) {
        return name.endsWith("_COUNT") || name.startsWith("NUM_");
    }), names.end());
    return names;
}

// Position of the '}' matching the '{' at 'openPos', skipping strings and comments. -1 if not found.
int findMatchingBrace(const QString &text, int openPos) {
    int depth = 0;
    for (int i = openPos; i < text.length(); i++) {
        const QChar c = text.at(i);
        if (c == '"') {
            for (i++; i < text.length() && text.at(i) != '"'; i++) {
                if (text.at(i) == '\\') i++;
            }
        } else if (c == '/' && i + 1 < text.length() && text.at(i + 1) == '/') {
            while (i < text.length() && text.at(i) != '\n') i++;
        } else if (c == '/' && i + 1 < text.length() && text.at(i + 1) == '*') {
            int end = text.indexOf("*/", i + 2);
            if (end < 0) return -1;
            i = end + 1;
        } else if (c == '{') {
            depth++;
        } else if (c == '}') {
            if (--depth == 0) return i;
        }
    }
    return -1;
}

// Splits 'a, b, "c, d", e' on top-level commas.
QStringList splitArgs(const QString &args) {
    QStringList result;
    QString current;
    int depth = 0;
    bool inString = false;
    for (int i = 0; i < args.length(); i++) {
        const QChar c = args.at(i);
        if (inString) {
            current += c;
            if (c == '\\' && i + 1 < args.length()) current += args.at(++i);
            else if (c == '"') inString = false;
            continue;
        }
        if (c == '"') inString = true;
        else if (c == '(') depth++;
        else if (c == ')') depth--;
        else if (c == ',' && depth == 0) {
            result.append(current.trimmed());
            current.clear();
            continue;
        }
        current += c;
    }
    if (!current.trimmed().isEmpty()) result.append(current.trimmed());
    return result;
}

// Splits a game string into the pieces written on separate lines: a break follows each \n, \l and \p.
QStringList splitGameStringLines(const QString &gameString) {
    QStringList lines;
    QString current;
    for (int i = 0; i < gameString.length(); i++) {
        current += gameString.at(i);
        if (gameString.at(i) == '\\' && i + 1 < gameString.length()) {
            const QChar code = gameString.at(++i);
            current += code;
            if (code == 'n' || code == 'l' || code == 'p') {
                lines.append(current);
                current.clear();
            }
        }
    }
    if (!current.isEmpty() || lines.isEmpty()) lines.append(current);
    return lines;
}

const QRegularExpression asmLabelRegex(QStringLiteral(R"re(^\s*(\w+)::?\s*(?:@.*)?$)re"));
const QRegularExpression poryBlockRegex(QStringLiteral(R"re(^\s*(script|text|movement|mart|mapscripts)\s*(?:\([^)]*\))?\s+(\w+)\s*\{?)re"));
const QRegularExpression trainerBattleRegex(QStringLiteral(R"re(\b(trainerbattle_\w+)\b\s*\(?\s*(.*?)\)?\s*$)re"));
const QRegularExpression msgboxRegex(QStringLiteral(R"re(\bmsgbox\b\s*\(?\s*(\w+|"(?:[^"\\]|\\.)*"))re"));
const QRegularExpression stringLineRegex(QStringLiteral(R"re(^(\s*)\.string\s+"((?:[^"\\]|\\.)*)"\s*$)re"));

} // namespace


// ---------------------------------------------------------------------------------------------------------------------
// Name conversion
// ---------------------------------------------------------------------------------------------------------------------

QString TrainerConst::toConstant(const QString &prefix, const QString &text) {
    const QString trimmed = text.trimmed();
    if (trimmed.startsWith(prefix + "_")) return trimmed;
    QString result = prefix + "_";
    if (trimmed.isEmpty()) return result + "NONE";
    for (const QChar c : trimmed) {
        const ushort u = c.unicode();
        if ((u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9')) result += c;
        else if (u >= 'a' && u <= 'z') result += QChar(u - 'a' + 'A');
        else if (c == '\'') continue;
        else result += '_';
    }
    return result;
}

QString TrainerConst::toSpeciesConstant(const QString &text) {
    const QString prefix = QStringLiteral("SPECIES");
    const QString trimmed = text.trimmed();
    if (trimmed.startsWith(prefix + "_")) return trimmed;
    QString result = prefix + "_";
    if (trimmed.isEmpty()) return result + "NONE";
    bool underscore = false;
    for (const QChar c : trimmed) {
        const ushort u = c.unicode();
        QString out;
        if ((u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9')) out = c;
        else if (u >= 'a' && u <= 'z') out = QChar(u - 'a' + 'A');
        else if (c == QChar(0x2642)) out = "_M";     // ♂
        else if (c == QChar(0x2640)) out = "_F";     // ♀
        else if (c == QChar(0x00E9)) out = "E";      // é
        else if (c == '\'' || c == QChar(0x2019)) continue;
        else { underscore = true; continue; }
        if (underscore && !out.startsWith('_')) result += '_';
        underscore = false;
        result += out;
    }
    return result;
}

QString TrainerConst::humanize(const QString &prefix, const QString &constant) {
    QString rest = constant.startsWith(prefix + "_") ? constant.mid(prefix.length() + 1) : constant;
    QStringList words = rest.split('_', Qt::SkipEmptyParts);
    for (auto &word : words) {
        word = word.toLower();
        if (!word.isEmpty()) word[0] = word[0].toUpper();
    }
    return words.join(' ');
}

QString TrainerConst::toPartyValue(const QString &prefix, const QString &constant) {
    if (constant.isEmpty()) return QString();
    const QString readable = humanize(prefix, constant);
    return (toConstant(prefix, readable) == constant) ? readable : constant;
}

QString TrainerConst::toPartySpecies(const QString &constant) {
    if (constant.isEmpty()) return QString();
    const QString readable = humanize("SPECIES", constant);
    return (toSpeciesConstant(readable) == constant) ? readable : constant;
}


// ---------------------------------------------------------------------------------------------------------------------
// Party data
// ---------------------------------------------------------------------------------------------------------------------

QString PartyFields::value(const QString &key) const {
    for (const auto &item : items)
        if (item.first == key) return item.second;
    return QString();
}

bool PartyFields::contains(const QString &key) const {
    for (const auto &item : items)
        if (item.first == key) return true;
    return false;
}

void PartyFields::setValue(const QString &key, const QString &value) {
    for (int i = 0; i < items.length(); i++) {
        if (items[i].first == key) {
            if (value.isEmpty()) items.removeAt(i);
            else items[i].second = value;
            return;
        }
    }
    if (!value.isEmpty()) items.append({key, value});
}

int PartyMon::level() const {
    bool ok;
    int level = fields.value("Level").trimmed().toInt(&ok);
    return ok ? level : 100;
}

bool PartyTrainer::isDoubleBattle() const {
    const QString doubles = fields.value("Double Battle").trimmed();
    if (!doubles.isEmpty()) return doubles.compare("Yes", Qt::CaseInsensitive) == 0;
    return fields.value("Battle Type").trimmed().compare("Doubles", Qt::CaseInsensitive) == 0;
}

QString PartyTrainer::serialize() const {
    QStringList lines;
    lines.append(QString("=== %1 ===").arg(this->id));
    lines.append(this->preamble);
    for (const auto &field : this->fields.items)
        lines.append(field.second.isEmpty() ? QString("%1:").arg(field.first) : QString("%1: %2").arg(field.first).arg(field.second));
    for (const auto &mon : this->mons) {
        lines.append(QString());
        QString speciesLine = mon.nickname.isEmpty() ? mon.species : QString("%1 (%2)").arg(mon.nickname).arg(mon.species);
        if (!mon.gender.isEmpty()) speciesLine += QString(" (%1)").arg(mon.gender);
        if (!mon.heldItem.isEmpty()) speciesLine += QString(" @ %1").arg(mon.heldItem);
        lines.append(speciesLine);
        for (const auto &field : mon.fields.items)
            lines.append(QString("%1: %2").arg(field.first).arg(field.second));
        for (const auto &move : mon.moves)
            lines.append(QString("- %1").arg(move));
    }
    return lines.join('\n') + '\n';
}

static PartyMon parseMon(const QStringList &lines) {
    static const QRegularExpression fieldRegex(QStringLiteral(R"re(^([A-Za-z][A-Za-z ]*):\s?(.*)$)re"));
    PartyMon mon;
    if (lines.isEmpty()) return mon;

    // [Nickname (]Species[)] [(M|F)] [@ Item]
    QString speciesLine = lines.first().trimmed();
    int at = speciesLine.indexOf(" @ ");
    if (at < 0 && speciesLine.contains('@')) at = speciesLine.indexOf('@');
    if (at >= 0) {
        mon.heldItem = speciesLine.mid(at + 1).trimmed();
        if (mon.heldItem.startsWith('@')) mon.heldItem = mon.heldItem.mid(1).trimmed();
        speciesLine = speciesLine.left(at).trimmed();
    }
    static const QRegularExpression genderRegex(QStringLiteral(R"re(\s*\((M|F)\)$)re"));
    auto genderMatch = genderRegex.match(speciesLine);
    if (genderMatch.hasMatch()) {
        mon.gender = genderMatch.captured(1);
        speciesLine = speciesLine.left(genderMatch.capturedStart()).trimmed();
    }
    static const QRegularExpression nickRegex(QStringLiteral(R"re(^(.*\S)\s*\(([^()]+)\)$)re"));
    auto nickMatch = nickRegex.match(speciesLine);
    if (nickMatch.hasMatch()) {
        mon.nickname = nickMatch.captured(1);
        mon.species = nickMatch.captured(2).trimmed();
    } else {
        mon.species = speciesLine;
    }

    for (int i = 1; i < lines.length(); i++) {
        const QString line = lines.at(i);
        if (line.startsWith("- ")) {
            mon.moves.append(line.mid(2).trimmed());
            continue;
        }
        auto match = fieldRegex.match(line);
        if (match.hasMatch()) mon.fields.items.append({match.captured(1), match.captured(2).trimmed()});
        else mon.fields.items.append({line, QString()}); // Unknown line, kept as-is
    }
    return mon;
}

static PartyTrainer parseTrainerBlock(const QString &id, const QString &blockText) {
    static const QRegularExpression fieldRegex(QStringLiteral(R"re(^([A-Za-z][A-Za-z ]*):\s?(.*)$)re"));
    PartyTrainer trainer;
    trainer.id = id;
    trainer.originalText = blockText;

    QStringList lines = blockText.split('\n');
    if (!lines.isEmpty()) lines.removeFirst(); // header
    while (!lines.isEmpty() && lines.last().trimmed().isEmpty()) lines.removeLast();

    // Trainer fields run until the first blank line, then each blank-line separated group is a Pokémon.
    int i = 0;
    for (; i < lines.length() && !lines.at(i).trimmed().isEmpty(); i++) {
        auto match = fieldRegex.match(lines.at(i));
        if (match.hasMatch()) trainer.fields.items.append({match.captured(1), match.captured(2).trimmed()});
        else trainer.preamble.append(lines.at(i));
    }
    QStringList monLines;
    for (; i <= lines.length(); i++) {
        if (i == lines.length() || lines.at(i).trimmed().isEmpty()) {
            if (!monLines.isEmpty()) trainer.mons.append(parseMon(monLines));
            monLines.clear();
        } else {
            monLines.append(lines.at(i));
        }
    }
    return trainer;
}


// ---------------------------------------------------------------------------------------------------------------------
// Database
// ---------------------------------------------------------------------------------------------------------------------

TrainerDatabase::TrainerDatabase(Project *project) : project(project) {}

QString TrainerDatabase::path(const QString &relative) const {
    return QString("%1/%2").arg(this->project->root).arg(relative);
}

QString TrainerDatabase::partyPath() const {
    return path("src/data/trainers.party");
}

bool TrainerDatabase::writeFile(const QString &filepath, const QString &text, QString *error) {
    if (!this->project->saveProjectFile(filepath, text)) {
        if (error) *error = QString("Could not write '%1'").arg(filepath);
        return false;
    }
    logInfo(QString("Trainer editor wrote '%1'").arg(QDir(this->project->root).relativeFilePath(filepath)));
    return true;
}

bool TrainerDatabase::load(QString *error) {
    this->loaded = false;
    if (!QFileInfo::exists(partyPath())) {
        if (error) *error = "This project has no src/data/trainers.party. The trainer editor needs pokeemerald-expansion.";
        return false;
    }

    auto names = [this](const QString &file, const QString &regex) {
        QString err;
        return withoutCountNames(this->project->parser.readCDefineNames(file, {regex}, &err));
    };
    this->species = names("include/constants/species.h", "\\bSPECIES_");
    this->moves = names("include/constants/moves.h", "\\bMOVE_");
    this->abilities = names("include/constants/abilities.h", "\\bABILITY_");
    this->natures = names("include/constants/pokemon.h", "\\bNATURE_");
    this->types = names("include/constants/pokemon.h", "\\bTYPE_");
    this->balls = names("include/constants/pokeball.h", "\\bBALL_");
    this->pics = names("include/constants/trainers.h", "\\bTRAINER_PIC_");
    this->classes = names("include/constants/trainers.h", "\\bTRAINER_CLASS_");
    this->music = names("include/constants/trainers.h", "\\bTRAINER_ENCOUNTER_MUSIC_");
    this->aiFlags = names("include/constants/battle_ai.h", "\\bAI_FLAG_");
    this->slideTypes = names("include/constants/trainer_slide.h", "\\bTRAINER_SLIDE_");
    this->slideTypes.removeAll("TRAINER_SLIDE_NONE");
    this->slideTypes.erase(std::remove_if(this->slideTypes.begin(), this->slideTypes.end(), [](const QString &s) {
        return s.startsWith("TRAINER_SLIDE_TARGET_") || s.startsWith("TRAINER_SLIDE_ARRAY") || s.startsWith("TRAINER_SLIDES_");
    }), this->slideTypes.end());

    if (!readTrainers(error))
        return false;
    readClassInfo();
    readPicPaths();
    buildScriptIndex();
    learnLooks();
    this->loaded = true;
    return true;
}

bool TrainerDatabase::readTrainers(QString *error) {
    bool ok;
    const QString text = readTextFile(partyPath(), &ok);
    if (!ok) {
        if (error) *error = QString("Could not read '%1'").arg(partyPath());
        return false;
    }
    this->trainers.clear();
    static const QRegularExpression headerRegex(QStringLiteral(R"re(^===\s*(\w+)\s*===\s*$)re"), QRegularExpression::MultilineOption);
    QList<QPair<QString, int>> headers;
    auto it = headerRegex.globalMatch(text);
    while (it.hasNext()) {
        auto match = it.next();
        headers.append({match.captured(1), int(match.capturedStart())});
    }
    for (int i = 0; i < headers.length(); i++) {
        const int start = headers[i].second;
        const int end = (i + 1 < headers.length()) ? headers[i + 1].second : text.length();
        this->trainers.append(parseTrainerBlock(headers[i].first, text.mid(start, end - start)));
    }
    return true;
}

int TrainerDatabase::indexOfTrainer(const QString &id) const {
    for (int i = 0; i < this->trainers.length(); i++)
        if (this->trainers.at(i).id == id) return i;
    return -1;
}

const PartyTrainer *TrainerDatabase::trainer(const QString &id) const {
    int i = indexOfTrainer(id);
    return i < 0 ? nullptr : &this->trainers.at(i);
}

QStringList TrainerDatabase::trainerIds() const {
    QStringList ids;
    for (const auto &trainer : this->trainers) ids.append(trainer.id);
    return ids;
}

void TrainerDatabase::readClassInfo() {
    this->classInfo.clear();
    const QString text = readTextFile(path("src/battle_main.c"));
    static const QRegularExpression classRegex(QStringLiteral(R"re(\[(TRAINER_CLASS_\w+)\]\s*=\s*\{\s*_\("((?:[^"\\]|\\.)*)"\)\s*(?:,\s*(\d+))?)re"));
    auto it = classRegex.globalMatch(text);
    while (it.hasNext()) {
        auto match = it.next();
        TrainerClassInfo info;
        info.title = match.captured(2).replace("{PKMN}", "PKMN");
        bool ok;
        int money = match.captured(3).toInt(&ok);
        info.money = (ok && money > 0) ? money : 5;
        if (!this->classInfo.contains(match.captured(1)))
            this->classInfo.insert(match.captured(1), info);
    }
}

int TrainerDatabase::classMoney(const QString &classConstant) const {
    return this->classInfo.contains(classConstant) ? this->classInfo.value(classConstant).money : 5;
}

void TrainerDatabase::readPicPaths() {
    this->picImagePaths.clear();
    const QString text = readTextFile(path("src/data/graphics/trainers.h"));
    QHash<QString, QString> symbolToPath;
    static const QRegularExpression symbolRegex(QStringLiteral(R"re((gTrainerFrontPic_\w+)\[\]\s*=\s*INC\w+\(\s*"([^"]+\.png)\")re"));
    auto symbols = symbolRegex.globalMatch(text);
    while (symbols.hasNext()) {
        auto match = symbols.next();
        if (!symbolToPath.contains(match.captured(1)))
            symbolToPath.insert(match.captured(1), match.captured(2));
    }
    static const QRegularExpression picRegex(QStringLiteral(R"re(\[(TRAINER_PIC_\w+)\]\s*=\s*\{\s*\.frontPic\s*=\s*\w+\(\s*(gTrainerFrontPic_\w+))re"));
    auto pics = picRegex.globalMatch(text);
    while (pics.hasNext()) {
        auto match = pics.next();
        const QString relative = symbolToPath.value(match.captured(2));
        if (!relative.isEmpty() && !this->picImagePaths.contains(match.captured(1)))
            this->picImagePaths.insert(match.captured(1), path(relative));
    }
}

static QImage loadSpriteFrame(const QString &filepath, int size) {
    QImage image(filepath);
    if (image.isNull()) return image;
    if (image.format() == QImage::Format_Indexed8 && image.colorCount() > 0) {
        image.setColor(0, qRgba(0, 0, 0, 0));
    }
    image = image.convertToFormat(QImage::Format_ARGB32);
    if (image.height() > size || image.width() > size) image = image.copy(0, 0, qMin(size, image.width()), qMin(size, image.height()));
    return image;
}

QImage TrainerDatabase::picImage(const QString &picConstant) const {
    return loadSpriteFrame(this->picImagePaths.value(picConstant), 64);
}

QImage TrainerDatabase::speciesIcon(const QString &speciesConstant) const {
    QStringList parts = speciesConstant.mid(QString("SPECIES_").length()).toLower().split('_', Qt::SkipEmptyParts);
    for (int k = parts.length(); k >= 1; k--) {
        QString dir = parts.mid(0, k).join('_');
        if (k < parts.length()) dir += "/" + parts.mid(k).join('/');
        const QString filepath = path(QString("graphics/pokemon/%1/icon.png").arg(dir));
        if (QFileInfo::exists(filepath)) return loadSpriteFrame(filepath, 32);
    }
    return QImage();
}

void TrainerDatabase::buildScriptIndex() {
    this->scriptLabels.clear();
    this->trainerToScripts.clear();

    const QString dataDir = path("data");
    QDirIterator it(dataDir, {"*.inc", "*.pory"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        const QString filepath = it.next();
        // A .inc next to a .pory with the same name is generated from it, so the .pory is the real source.
        if (filepath.endsWith(".inc") && QFileInfo::exists(filepath.chopped(4) + ".pory"))
            continue;
        const bool isPoryFile = filepath.endsWith(".pory");
        const QString text = readTextFile(filepath);
        if (!text.contains("::") && !text.contains(':') && !isPoryFile) continue;

        QString currentLabel;
        bool inRaw = false; // inside a poryscript raw `...` block, which holds asm
        for (const QString &line : text.split('\n')) {
            if (isPoryFile) {
                const QString trimmed = line.trimmed();
                if (!inRaw && trimmed.startsWith("raw") && trimmed.contains('`')) {
                    inRaw = trimmed.count('`') == 1;
                    continue;
                }
                if (inRaw && trimmed.startsWith('`')) {
                    inRaw = false;
                    continue;
                }
                if (!inRaw) {
                    auto poryMatch = poryBlockRegex.match(line);
                    if (poryMatch.hasMatch()) {
                        currentLabel = poryMatch.captured(2);
                        this->scriptLabels.insert(currentLabel, {filepath, true});
                        continue;
                    }
                }
            }
            auto labelMatch = asmLabelRegex.match(line);
            if (labelMatch.hasMatch() && (!isPoryFile || inRaw)) {
                currentLabel = labelMatch.captured(1);
                if (!this->scriptLabels.contains(currentLabel))
                    this->scriptLabels.insert(currentLabel, {filepath, false});
                continue;
            }
            if (!currentLabel.isEmpty() && line.contains("trainerbattle_")) {
                static const QRegularExpression idRegex(QStringLiteral(R"re(\b(TRAINER_\w+))re"));
                auto idMatch = idRegex.match(line);
                if (idMatch.hasMatch()) {
                    auto &list = this->trainerToScripts[idMatch.captured(1)];
                    if (!list.contains(currentLabel)) list.append(currentLabel);
                }
            }
        }
    }
    this->scriptIndexBuilt = true;
}

// Returns the lines of 'label''s body: for asm, until the next label; for poryscript, until the closing brace.
static QStringList scriptBody(const QString &text, const QString &label, bool isPory) {
    const QStringList lines = text.split('\n');
    QStringList body;
    bool inBody = false;
    int depth = 0;
    for (const QString &line : lines) {
        if (!inBody) {
            if (isPory) {
                auto match = poryBlockRegex.match(line);
                if (match.hasMatch() && match.captured(2) == label) {
                    inBody = true;
                    depth = line.count('{') - line.count('}');
                    // Content on the header line itself, e.g. 'text X { "Hi" }'
                    int brace = line.indexOf('{');
                    if (brace >= 0) {
                        QString rest = line.mid(brace + 1);
                        if (depth <= 0 && rest.contains('}')) {
                            body.append(rest.left(rest.lastIndexOf('}')));
                            break;
                        }
                        if (!rest.trimmed().isEmpty()) body.append(rest);
                    }
                }
            } else {
                auto match = asmLabelRegex.match(line);
                if (match.hasMatch() && match.captured(1) == label) inBody = true;
            }
            continue;
        }
        if (isPory) {
            depth += line.count('{') - line.count('}');
            if (depth <= 0 && line.contains('}')) break;
        } else if (asmLabelRegex.match(line).hasMatch() || line.trimmed() == "`") {
            break;
        }
        body.append(line);
    }
    return body;
}

TrainerScriptInfo TrainerDatabase::findScript(const QString &scriptLabel) {
    TrainerScriptInfo info;
    if (!this->scriptIndexBuilt) buildScriptIndex();
    if (scriptLabel.isEmpty() || !this->scriptLabels.contains(scriptLabel)) return info;

    const ScriptLocation location = this->scriptLabels.value(scriptLabel);
    info.scriptLabel = scriptLabel;
    info.filepath = location.filepath;
    info.isPoryscript = location.isPoryscript;

    const QStringList body = scriptBody(readTextFile(location.filepath), scriptLabel, location.isPoryscript);
    bool foundBattle = false;
    for (const QString &line : body) {
        if (!foundBattle) {
            auto match = trainerBattleRegex.match(line);
            if (!match.hasMatch()) continue;
            foundBattle = true;
            info.command = match.captured(1);
            QString argText = match.captured(2).trimmed();
            if (argText.endsWith(')')) argText.chop(1);
            const QStringList args = splitArgs(argText);
            auto arg = [&args](int i) { return args.value(i); };
            if (info.command == "trainerbattle_no_intro") {
                info.trainerId = arg(0); info.defeatLabel = arg(1);
            } else if (info.command == "trainerbattle_two_trainers") {
                info.trainerId = arg(0); info.defeatLabel = arg(1);
            } else if (info.command == "trainerbattle_earlyrival") {
                info.trainerId = arg(0); info.defeatLabel = arg(2);
            } else if (info.command == "trainerbattle_lavaridge") {
                info.trainerId = arg(1); info.introLabel = arg(2); info.defeatLabel = arg(3);
            } else {
                info.trainerId = arg(0); info.introLabel = arg(1); info.defeatLabel = arg(2);
                if (info.command.contains("double")) info.notEnoughMonsLabel = arg(3);
            }
            continue;
        }
        auto msgMatch = msgboxRegex.match(line);
        if (msgMatch.hasMatch()) {
            info.postBattleLabel = msgMatch.captured(1);
            break;
        }
    }
    return info;
}

bool TrainerDatabase::hasLabel(const QString &label) {
    if (!this->scriptIndexBuilt) buildScriptIndex();
    return this->scriptLabels.contains(label);
}

QList<TrainerScriptInfo> TrainerDatabase::scriptsForTrainer(const QString &trainerId) {
    if (!this->scriptIndexBuilt) buildScriptIndex();
    QList<TrainerScriptInfo> result;
    for (const auto &label : this->trainerToScripts.value(trainerId)) {
        TrainerScriptInfo info = findScript(label);
        if (info.trainerId == trainerId) result.append(info);
    }
    return result;
}

TrainerText TrainerDatabase::readText(const QString &label) {
    TrainerText result;
    result.label = label;
    if (label.isEmpty() || label == "NULL") return result;

    // Poryscript inline string, e.g. trainerbattle_single(TRAINER_X, "Hi!", "Bye")
    if (label.startsWith('"') || label.startsWith("format(")) {
        result.kind = TrainerText::Kind::Inline;
        static const QRegularExpression literal(QStringLiteral(R"re("((?:[^"\\]|\\.)*)")re"));
        auto it = literal.globalMatch(label);
        while (it.hasNext()) result.gameString += it.next().captured(1);
        return result;
    }

    if (!this->scriptIndexBuilt) buildScriptIndex();
    if (!this->scriptLabels.contains(label)) return result;
    const ScriptLocation location = this->scriptLabels.value(label);
    result.filepath = location.filepath;
    const QString text = readTextFile(location.filepath);

    if (location.isPoryscript) {
        const QStringList body = scriptBody(text, label, true);
        static const QRegularExpression literal(QStringLiteral(R"re("((?:[^"\\]|\\.)*)")re"));
        bool usesFormat = false;
        for (const QString &line : body) {
            if (line.contains("format(")) usesFormat = true;
            auto it = literal.globalMatch(line);
            while (it.hasNext()) result.gameString += it.next().captured(1);
        }
        result.kind = usesFormat ? TrainerText::Kind::Inline : TrainerText::Kind::PoryText;
    } else {
        const QStringList lines = text.split('\n');
        bool found = false;
        for (const QString &line : lines) {
            if (!found) {
                auto match = asmLabelRegex.match(line);
                if (match.hasMatch() && match.captured(1) == label) found = true;
                continue;
            }
            auto stringMatch = stringLineRegex.match(line);
            if (!stringMatch.hasMatch()) break;
            result.gameString += stringMatch.captured(2);
        }
        result.kind = found ? TrainerText::Kind::Asm : TrainerText::Kind::None;
    }
    return result;
}

QString TrainerDatabase::gameStringToPlain(QString gameString) {
    if (gameString.endsWith('$')) gameString.chop(1);
    QString plain;
    for (int i = 0; i < gameString.length(); i++) {
        const QChar c = gameString.at(i);
        if (c == '\\' && i + 1 < gameString.length()) {
            const QChar code = gameString.at(++i);
            if (code == 'n' || code == 'l') plain += '\n';
            else if (code == 'p') plain += "\n\n";
            else if (code == '"') plain += '"';
            else plain += QString("\\") + code;
        } else {
            plain += c;
        }
    }
    return plain;
}

QString TrainerDatabase::plainToGameString(const QString &plain) {
    QString text = plain;
    text.replace("\r", "");
    while (text.endsWith('\n')) text.chop(1);
    static const QRegularExpression paragraphBreak(QStringLiteral("\\n\\s*\\n+"));
    const QStringList paragraphs = text.split(paragraphBreak);
    QStringList encoded;
    for (const QString &paragraph : paragraphs) {
        const QStringList lines = paragraph.split('\n');
        QString result;
        for (int i = 0; i < lines.length(); i++) {
            QString line = lines.at(i);
            line.replace("\"", "\\\"");
            if (i > 0) result += (i == 1) ? "\\n" : "\\l";
            result += line;
        }
        encoded.append(result);
    }
    return encoded.join("\\p");
}

bool TrainerDatabase::writeText(const TrainerText &text, const QString &newGameString, QString *error) {
    if (text.kind != TrainerText::Kind::Asm && text.kind != TrainerText::Kind::PoryText) {
        if (error) *error = QString("The text '%1' can't be edited here.").arg(text.label);
        return false;
    }
    bool ok;
    const QString fileText = readTextFile(text.filepath, &ok);
    if (!ok) {
        if (error) *error = QString("Could not read '%1'").arg(text.filepath);
        return false;
    }
    QStringList lines = fileText.split('\n');

    if (text.kind == TrainerText::Kind::Asm) {
        for (int i = 0; i < lines.length(); i++) {
            auto match = asmLabelRegex.match(lines.at(i));
            if (!match.hasMatch() || match.captured(1) != text.label) continue;
            int start = i + 1, end = start;
            QString indent = "\t";
            while (end < lines.length()) {
                auto stringMatch = stringLineRegex.match(lines.at(end));
                if (!stringMatch.hasMatch()) break;
                if (end == start) indent = stringMatch.captured(1);
                end++;
            }
            QStringList newLines;
            for (const QString &piece : splitGameStringLines(newGameString + "$"))
                newLines.append(QString("%1.string \"%2\"").arg(indent).arg(piece));
            for (int j = start; j < end; j++) lines.removeAt(start);
            for (int j = 0; j < newLines.length(); j++) lines.insert(start + j, newLines.at(j));
            return writeFile(text.filepath, lines.join('\n'), error);
        }
    } else {
        for (int i = 0; i < lines.length(); i++) {
            auto match = poryBlockRegex.match(lines.at(i));
            if (!match.hasMatch() || match.captured(1) != "text" || match.captured(2) != text.label) continue;
            // Find the closing brace of this text block.
            int end = i;
            int depth = 0;
            for (; end < lines.length(); end++) {
                depth += lines.at(end).count('{') - lines.at(end).count('}');
                if (depth <= 0 && lines.at(end).contains('}')) break;
            }
            if (end >= lines.length()) break;
            const QString headerIndent = lines.at(i).left(lines.at(i).indexOf(QRegularExpression("\\S")));
            QStringList newLines;
            newLines.append(QString("%1text %2 {").arg(headerIndent).arg(text.label));
            for (const QString &piece : splitGameStringLines(newGameString))
                newLines.append(QString("%1    \"%2\"").arg(headerIndent).arg(piece));
            newLines.append(headerIndent + "}");
            for (int j = i; j <= end; j++) lines.removeAt(i);
            for (int j = 0; j < newLines.length(); j++) lines.insert(i + j, newLines.at(j));
            return writeFile(text.filepath, lines.join('\n'), error);
        }
    }
    if (error) *error = QString("Could not find the text '%1' in '%2'").arg(text.label).arg(text.filepath);
    return false;
}


// ---------------------------------------------------------------------------------------------------------------------
// Looks learned from existing trainers
// ---------------------------------------------------------------------------------------------------------------------

// Finds the overworld sprite whose name matches a trainer pic, e.g. TRAINER_PIC_LEADER_ROXANNE -> OBJ_EVENT_GFX_ROXANNE,
// TRAINER_PIC_AQUA_GRUNT_F -> OBJ_EVENT_GFX_AQUA_MEMBER_F. Only exact names are accepted, so a pic without an obvious
// sprite gets none rather than a wrong one.
static QString guessGfxForPic(const QString &pic, const QSet<QString> &gfxNames) {
    QStringList words = QString(pic).remove(QRegularExpression("^TRAINER_PIC_")).split('_', Qt::SkipEmptyParts);
    if (words.isEmpty()) return QString();
    const bool frlg = words.last() == "FRLG";
    if (frlg) words.removeLast();
    QString gender;
    if (!words.isEmpty() && (words.last() == "M" || words.last() == "F")) gender = words.takeLast();
    if (words.isEmpty()) return QString();

    static const QHash<QString, QString> aliases = {{"GRUNT", "MEMBER"}, {"ADMIN", "MEMBER"}};
    QList<QStringList> variants = {words};
    QStringList aliased;
    for (const auto &word : words) aliased.append(aliases.value(word, word));
    if (aliased != words) variants.append(aliased);
    variants.append(QStringList{"LINK"} + words);

    // Longest runs of words first. A single word is only tried if it's the last one (usually a name: LEADER_ROXANNE).
    QStringList bases;
    for (const auto &variant : variants) {
        const int n = variant.length();
        for (int length = n; length > 0; length--) {
            for (int start = n - length; start >= 0; start--) {
                if (length == 1 && n > 1 && start != n - 1) continue;
                const QStringList run = variant.mid(start, length);
                if (run.last() == "AND") continue;
                bases.append(run.join('_'));
            }
        }
    }
    for (const auto &base : bases) {
        QStringList forms;
        if (frlg) {
            if (!gender.isEmpty()) forms.append(QString("%1_%2_FRLG").arg(base, gender));
            forms.append(base + "_FRLG");
        }
        if (!gender.isEmpty()) forms.append(QString("%1_%2").arg(base, gender));
        forms.append(base);
        forms.append(QString("RIVAL_%1_NORMAL").arg(base));
        forms.append(base + "_NORMAL");
        for (const auto &form : forms) {
            const QString gfx = "OBJ_EVENT_GFX_" + form;
            if (gfxNames.contains(gfx)) return gfx;
        }
    }
    return QString();
}

// Finds the trainer class whose name matches a pic, e.g. TRAINER_PIC_YOUNGSTER -> TRAINER_CLASS_YOUNGSTER,
// TRAINER_PIC_LEADER_BROCK_FRLG -> TRAINER_CLASS_LEADER_FRLG. Exact names only.
static QString guessClassForPic(const QString &pic, const QSet<QString> &classNames) {
    QStringList words = QString(pic).remove(QRegularExpression("^TRAINER_PIC_")).split('_', Qt::SkipEmptyParts);
    if (words.isEmpty()) return QString();
    const bool frlg = words.last() == "FRLG";
    if (frlg) words.removeLast();
    QString gender;
    if (!words.isEmpty() && (words.last() == "M" || words.last() == "F")) gender = words.takeLast();
    if (words.isEmpty()) return QString();

    QList<QStringList> variants = {words};
    QStringList aliased;
    for (const auto &word : words) aliased.append(word == "POKEMON" ? "PKMN" : word);
    if (aliased != words) variants.append(aliased);

    for (const auto &variant : variants) {
        const int n = variant.length();
        for (int length = n; length > 0; length--) {
            for (int start = 0; start + length <= n; start++) {
                const QStringList run = variant.mid(start, length);
                const QString base = run.join('_');
                QStringList forms;
                if (frlg) {
                    if (!gender.isEmpty()) forms.append(QString("%1_%2_FRLG").arg(base, gender));
                    forms.append(base + "_FRLG");
                }
                if (!gender.isEmpty()) forms.append(QString("%1_%2").arg(base, gender));
                forms.append(base);
                forms.append("TEAM_" + base); // AQUA_GRUNT -> TEAM_AQUA, ROCKET_GRUNT -> TEAM_ROCKET
                if (frlg) forms.append(QString("TEAM_%1_FRLG").arg(base));
                for (const auto &form : forms) {
                    const QString klass = "TRAINER_CLASS_" + form;
                    if (classNames.contains(klass)) return klass;
                }
            }
        }
    }
    return QString();
}

void TrainerDatabase::noteScriptOnMap(const QString &scriptLabel, const QString &mapName) {
    if (scriptLabel.isEmpty() || scriptLabel == "0x0" || scriptLabel == "NULL" || mapName.isEmpty()) return;
    QStringList &maps = this->scriptMaps[scriptLabel];
    if (!maps.contains(mapName)) maps.append(mapName);
}

void TrainerDatabase::learnLooks() {
    this->looks.clear();
    this->scriptMaps.clear();
    QHash<QString, QHash<QString, int>> classCounts, genderCounts, musicCounts, gfxCounts;
    QHash<QString, QString> trainerPic;
    for (const auto &trainer : this->trainers) {
        const QString pic = trainer.picConstant();
        trainerPic.insert(trainer.id, pic);
        classCounts[pic][trainer.fields.value("Class")]++;
        genderCounts[pic][trainer.fields.value("Gender")]++;
        musicCounts[pic][trainer.fields.value("Music")]++;
    }

    // Overworld sprites: objects whose script battles a trainer.
    QHash<QString, QString> scriptToTrainer;
    for (auto it = this->trainerToScripts.constBegin(); it != this->trainerToScripts.constEnd(); it++)
        for (const auto &label : it.value()) scriptToTrainer.insert(label, it.key());

    const QString mapsDir = path(projectConfig.getFilePath(ProjectFilePath::data_map_folders));
    QDirIterator it(mapsDir, {"map.json"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile file(it.next());
        if (!file.open(QIODevice::ReadOnly)) continue;
        const QJsonObject root = QJsonDocument::fromJson(file.readAll()).object();
        const QString mapName = root.value("name").toString();
        for (const auto &value : root.value("object_events").toArray()) {
            const QJsonObject object = value.toObject();
            noteScriptOnMap(object.value("script").toString(), mapName);
            const QString trainerId = scriptToTrainer.value(object.value("script").toString());
            if (trainerId.isEmpty()) continue;
            gfxCounts[trainerPic.value(trainerId)][object.value("graphics_id").toString()]++;
        }
    }

    const QList<QString> gfxKeys = this->project->gfxDefines.keys();
    const QSet<QString> gfxNames(gfxKeys.begin(), gfxKeys.end());
    const QSet<QString> classNames(this->classes.begin(), this->classes.end());
    for (const auto &pic : this->pics) {
        TrainerLook look;
        look.pic = pic;
        look.klass = mostCommon(classCounts.value(pic));
        if (look.klass.isEmpty()) {
            const QString klass = guessClassForPic(pic, classNames);
            if (!klass.isEmpty()) look.klass = TrainerConst::toPartyValue("TRAINER_CLASS", klass);
        }
        look.gender = mostCommon(genderCounts.value(pic));
        look.music = mostCommon(musicCounts.value(pic));
        look.gfx = mostCommon(gfxCounts.value(pic));
        if (look.gfx.isEmpty()) {
            look.gfx = guessGfxForPic(pic, gfxNames);
            look.gfxGuessed = !look.gfx.isEmpty();
        }
        this->looks.insert(pic, look);
    }
}


// ---------------------------------------------------------------------------------------------------------------------
// Writing trainers and ids
// ---------------------------------------------------------------------------------------------------------------------

bool TrainerDatabase::saveTrainer(const PartyTrainer &trainer, QString *error) {
    bool ok;
    QString text = readTextFile(partyPath(), &ok);
    if (!ok) {
        if (error) *error = QString("Could not read '%1'").arg(partyPath());
        return false;
    }

    int index = indexOfTrainer(trainer.id);
    const QString newBlock = trainer.serialize();
    if (index >= 0) {
        const PartyTrainer &existing = this->trainers.at(index);
        // Nothing changed: leave the file exactly as it is.
        if (parseTrainerBlock(existing.id, existing.originalText).serialize() == newBlock)
            return true;
        int start = text.indexOf(existing.originalText);
        if (start < 0) {
            if (error) *error = QString("'%1' changed on disk. Reopen the trainer editor and try again.").arg(trainer.id);
            return false;
        }
        // Keep the blank lines that separated this block from the next one.
        QString trailing;
        QString original = existing.originalText;
        while (original.endsWith('\n')) { trailing += '\n'; original.chop(1); }
        QString replacement = newBlock;
        replacement.chop(1);
        replacement += trailing.isEmpty() ? QString("\n") : trailing;
        text.replace(start, existing.originalText.length(), replacement);
        if (!writeFile(partyPath(), text, error)) return false;
        PartyTrainer updated = trainer;
        updated.originalText = replacement;
        this->trainers[index] = updated;
    } else {
        if (!text.endsWith("\n\n")) text += text.endsWith('\n') ? "\n" : "\n\n";
        text += newBlock;
        if (!writeFile(partyPath(), text, error)) return false;
        PartyTrainer added = trainer;
        added.originalText = newBlock;
        this->trainers.append(added);
    }
    learnLooks();
    return true;
}

static const QRegularExpression trainersCountRegex(QStringLiteral(R"re(^(#define\s+TRAINERS_COUNT_EMERALD\s+)(\d+))re"), QRegularExpression::MultilineOption);
static const QRegularExpression maxTrainersCountRegex(QStringLiteral(R"re(^#define\s+MAX_TRAINERS_COUNT_EMERALD\s+(\d+))re"), QRegularExpression::MultilineOption);
static const QRegularExpression trainersCountFallbackRegex(QStringLiteral(R"re(^(#define\s+TRAINERS_COUNT\s+)(\d+))re"), QRegularExpression::MultilineOption);
static const QRegularExpression maxTrainersCountFallbackRegex(QStringLiteral(R"re(^#define\s+MAX_TRAINERS_COUNT\s+(\d+))re"), QRegularExpression::MultilineOption);

int TrainerDatabase::numFreeTrainerSlots(int *maxSlots) const {
    const QString text = readTextFile(path("include/constants/opponents.h"));
    auto count = trainersCountRegex.match(text);
    auto max = maxTrainersCountRegex.match(text);
    if (!count.hasMatch() || !max.hasMatch()) {
        count = trainersCountFallbackRegex.match(text);
        max = maxTrainersCountFallbackRegex.match(text);
    }
    if (!count.hasMatch() || !max.hasMatch()) {
        if (maxSlots) *maxSlots = 0;
        return 0;
    }
    const int free = max.captured(1).toInt() - count.captured(2).toInt();
    // The total is what's free now plus the trainers added past the original count, which we can't know; show the max.
    if (maxSlots) *maxSlots = max.captured(1).toInt();
    return qMax(0, free);
}

bool TrainerDatabase::addTrainerId(const QString &id, QString *error) {
    const QString filepath = path("include/constants/opponents.h");
    bool ok;
    QString text = readTextFile(filepath, &ok);
    if (!ok) {
        if (error) *error = QString("Could not read '%1'").arg(filepath);
        return false;
    }
    auto count = trainersCountRegex.match(text);
    if (!count.hasMatch()) count = trainersCountFallbackRegex.match(text);
    if (!count.hasMatch()) {
        if (error) *error = "Could not find TRAINERS_COUNT_EMERALD in opponents.h";
        return false;
    }
    if (numFreeTrainerSlots() <= 0) {
        if (error) *error = "There are no free trainer slots left (TRAINERS_COUNT has reached MAX_TRAINERS_COUNT).";
        return false;
    }
    static const QRegularExpression existingRegex(QStringLiteral(R"re(^#define\s+(\w+)\b)re"), QRegularExpression::MultilineOption);
    if (QRegularExpression(QString("^#define\\s+%1\\b").arg(QRegularExpression::escape(id)), QRegularExpression::MultilineOption).match(text).hasMatch()) {
        if (error) *error = QString("'%1' is already defined.").arg(id);
        return false;
    }
    Q_UNUSED(existingRegex);

    const int value = count.captured(2).toInt();
    // Insert after the define with value (count - 1), aligned like it.
    static const QRegularExpression defineRegex(QStringLiteral(R"re(^(#define\s+TRAINER_\w+)(\s+)(\d+)[ \t]*$)re"), QRegularExpression::MultilineOption);
    int insertPos = -1;
    int valueColumn = 0;
    auto it = defineRegex.globalMatch(text);
    while (it.hasNext()) {
        auto match = it.next();
        if (match.capturedStart() > count.capturedStart()) break;
        if (match.captured(3).toInt() == value - 1) {
            int lineEnd = text.indexOf('\n', match.capturedEnd());
            insertPos = (lineEnd < 0) ? text.length() : lineEnd + 1;
            valueColumn = match.captured(1).length() + match.captured(2).length();
        }
    }
    if (insertPos < 0) {
        if (error) *error = QString("Could not find the trainer define with value %1 in opponents.h").arg(value - 1);
        return false;
    }
    QString define = QString("#define %1").arg(id);
    define += QString(qMax(1, valueColumn - int(define.length())), ' ') + QString::number(value) + "\n";

    // Bump the count first (it comes after the insert position, so do it from the end).
    text.replace(count.capturedStart(2), count.capturedLength(2), QString::number(value + 1));
    text.insert(insertPos, define);
    return writeFile(filepath, text, error);
}


// ---------------------------------------------------------------------------------------------------------------------
// Trainer slides (src/trainer_slide.c)
// ---------------------------------------------------------------------------------------------------------------------

// Finds the body of 'sTrainerSlides' -> '[DIFFICULTY_NORMAL] = { ... }'. Returns the positions of its braces.
static bool findNormalSlidesBlock(const QString &text, int *open, int *close) {
    int arrayPos = text.indexOf(QRegularExpression("\\bsTrainerSlides\\s*\\["));
    if (arrayPos < 0) return false;
    int normalPos = text.indexOf("[DIFFICULTY_NORMAL]", arrayPos);
    if (normalPos < 0) return false;
    *open = text.indexOf('{', normalPos);
    if (*open < 0) return false;
    *close = findMatchingBrace(text, *open);
    return *close >= 0;
}

// Finds '[TRAINER_X] = { ... },' inside the normal block. Returns the range to replace (including a trailing comma).
static bool findTrainerSlideEntry(const QString &text, int blockOpen, int blockClose, const QString &trainerId, int *start, int *end, int *braceOpen) {
    QRegularExpression entryRegex(QString("\\[%1\\]\\s*=\\s*\\{").arg(QRegularExpression::escape(trainerId)));
    auto match = entryRegex.match(text, blockOpen);
    if (!match.hasMatch() || match.capturedStart() > blockClose) return false;
    *braceOpen = match.capturedEnd() - 1;
    int closeBrace = findMatchingBrace(text, *braceOpen);
    if (closeBrace < 0) return false;
    *start = match.capturedStart();
    // Include leading indentation and a trailing comma.
    while (*start > 0 && (text.at(*start - 1) == ' ' || text.at(*start - 1) == '\t')) (*start)--;
    *end = closeBrace + 1;
    if (*end < text.length() && text.at(*end) == ',') (*end)++;
    if (*end < text.length() && text.at(*end) == '\n') (*end)++;
    return true;
}

bool TrainerDatabase::readSlides(const QString &trainerId, QMap<QString, QString> *slides) {
    slides->clear();
    const QString text = readTextFile(path("src/trainer_slide.c"));
    int open, close;
    if (!findNormalSlidesBlock(text, &open, &close)) return false;
    int start, end, braceOpen;
    if (!findTrainerSlideEntry(text, open, close, trainerId, &start, &end, &braceOpen)) return true;
    const QString entry = text.mid(braceOpen, end - braceOpen);
    static const QRegularExpression slideRegex(QStringLiteral(R"re(\[(TRAINER_SLIDE_\w+)\]\s*=\s*COMPOUND_STRING\(\s*"((?:[^"\\]|\\.)*)"\s*\))re"));
    auto it = slideRegex.globalMatch(entry);
    while (it.hasNext()) {
        auto match = it.next();
        slides->insert(match.captured(1), match.captured(2));
    }
    // Entries we couldn't read (e.g. pointing at a global string) make the block read-only.
    static const QRegularExpression anyEntryRegex(QStringLiteral(R"re(\[(TRAINER_SLIDE_\w+)\]\s*=)re"));
    int numEntries = 0;
    auto all = anyEntryRegex.globalMatch(entry);
    while (all.hasNext()) { all.next(); numEntries++; }
    return numEntries == slides->size();
}

bool TrainerDatabase::writeSlides(const QString &trainerId, const QMap<QString, QString> &slides, QString *error) {
    const QString filepath = path("src/trainer_slide.c");
    bool ok;
    QString text = readTextFile(filepath, &ok);
    if (!ok) {
        if (error) *error = QString("Could not read '%1'").arg(filepath);
        return false;
    }
    int open, close;
    if (!findNormalSlidesBlock(text, &open, &close)) {
        if (error) *error = "Could not find sTrainerSlides[DIFFICULTY_NORMAL] in src/trainer_slide.c";
        return false;
    }

    QString entry;
    if (!slides.isEmpty()) {
        entry += QString("        [%1] =\n        {\n").arg(trainerId);
        for (const auto &slide : this->slideTypes) {
            if (slides.contains(slide))
                entry += QString("            [%1] = COMPOUND_STRING(\"%2\"),\n").arg(slide).arg(slides.value(slide));
        }
        entry += "        },\n";
    }

    int start, end, braceOpen;
    if (findTrainerSlideEntry(text, open, close, trainerId, &start, &end, &braceOpen)) {
        text.replace(start, end - start, entry);
    } else if (!entry.isEmpty()) {
        // Insert at the end of the normal block, on its own line.
        int insertPos = close;
        while (insertPos > open && (text.at(insertPos - 1) == ' ' || text.at(insertPos - 1) == '\t')) insertPos--;
        if (insertPos > 0 && text.at(insertPos - 1) != '\n') {
            entry.prepend('\n');
        }
        text.insert(insertPos, entry);
    } else {
        return true;
    }
    return writeFile(filepath, text, error);
}


// ---------------------------------------------------------------------------------------------------------------------
// New scripts
// ---------------------------------------------------------------------------------------------------------------------

bool TrainerDatabase::hasPoryscriptTool() const {
    return QFileInfo::exists(path("tools/poryscript/poryscript")) || QFileInfo::exists(path("tools/poryscript/poryscript.exe"));
}

QString TrainerDatabase::mapScriptsPath(const QString &mapName, bool pory) const {
    return path(projectConfig.getFilePath(ProjectFilePath::data_map_folders) + mapName + (pory ? "/scripts.pory" : "/scripts.inc"));
}

static QString asmTextBlock(const QString &label, const QString &gameString) {
    QString block = label + ":\n";
    for (const QString &piece : splitGameStringLines(gameString + "$"))
        block += QString("\t.string \"%1\"\n").arg(piece);
    return block;
}

static QString poryTextBlock(const QString &label, const QString &gameString) {
    QString block = QString("text %1 {\n").arg(label);
    for (const QString &piece : splitGameStringLines(gameString))
        block += QString("    \"%1\"\n").arg(piece);
    return block + "}\n";
}

bool TrainerDatabase::writeNewScript(const NewScript &script, ScriptFormat format, QString *error) {
    const QString incPath = mapScriptsPath(script.mapName, false);
    const QString poryPath = mapScriptsPath(script.mapName, true);
    const bool hasPory = QFileInfo::exists(poryPath);

    QString code;
    if (format == ScriptFormat::Asm) {
        code += script.scriptLabel + "::\n";
        if (script.isDouble)
            code += QString("\ttrainerbattle_double %1, %2, %3, %4\n").arg(script.trainerId).arg(script.introLabel).arg(script.defeatLabel).arg(script.notEnoughMonsLabel);
        else
            code += QString("\ttrainerbattle_single %1, %2, %3\n").arg(script.trainerId).arg(script.introLabel).arg(script.defeatLabel);
        code += QString("\tmsgbox %1, MSGBOX_AUTOCLOSE\n\tend\n\n").arg(script.postBattleLabel);
        code += asmTextBlock(script.introLabel, script.introText) + "\n";
        code += asmTextBlock(script.defeatLabel, script.defeatText) + "\n";
        code += asmTextBlock(script.postBattleLabel, script.postBattleText);
        if (script.isDouble) code += "\n" + asmTextBlock(script.notEnoughMonsLabel, script.notEnoughMonsText);
    } else {
        code += QString("script %1 {\n").arg(script.scriptLabel);
        if (script.isDouble)
            code += QString("    trainerbattle_double(%1, %2, %3, %4)\n").arg(script.trainerId).arg(script.introLabel).arg(script.defeatLabel).arg(script.notEnoughMonsLabel);
        else
            code += QString("    trainerbattle_single(%1, %2, %3)\n").arg(script.trainerId).arg(script.introLabel).arg(script.defeatLabel);
        code += QString("    msgbox(%1, MSGBOX_AUTOCLOSE)\n    end\n}\n\n").arg(script.postBattleLabel);
        code += poryTextBlock(script.introLabel, script.introText) + "\n";
        code += poryTextBlock(script.defeatLabel, script.defeatText) + "\n";
        code += poryTextBlock(script.postBattleLabel, script.postBattleText);
        if (script.isDouble) code += "\n" + poryTextBlock(script.notEnoughMonsLabel, script.notEnoughMonsText);
    }

    auto appendTo = [this, error](const QString &filepath, const QString &addition) {
        bool ok;
        QString text = readTextFile(filepath, &ok);
        if (!ok) {
            if (error) *error = QString("Could not read '%1'").arg(filepath);
            return false;
        }
        if (!text.isEmpty() && !text.endsWith("\n\n")) text += text.endsWith('\n') ? "\n" : "\n\n";
        return writeFile(filepath, text + addition, error);
    };

    bool success;
    if (hasPory) {
        // scripts.inc is generated from scripts.pory, so everything goes into the .pory file.
        success = appendTo(poryPath, (format == ScriptFormat::Asm) ? QString("raw `\n%1`\n").arg(code) : code);
    } else if (format == ScriptFormat::Asm) {
        success = appendTo(incPath, code);
    } else {
        // Convert the map to poryscript: keep the existing asm in a raw block.
        bool ok;
        const QString incText = readTextFile(incPath, &ok);
        if (!ok) {
            if (error) *error = QString("Could not read '%1'").arg(incPath);
            return false;
        }
        if (incText.contains('`')) {
            if (error) *error = QString("'%1' contains a backtick, so it can't be wrapped in a poryscript raw block.").arg(incPath);
            return false;
        }
        QString poryText = QString("raw `\n%1%2`\n\n").arg(incText).arg(incText.endsWith('\n') ? "" : "\n");
        success = writeFile(poryPath, poryText + code, error);
    }
    if (success) invalidateScriptIndex();
    return success;
}
