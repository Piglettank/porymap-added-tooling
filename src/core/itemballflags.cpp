// Flag management for the Item Ball event preset.
//
// Item ball flags are created by renaming a free 'FLAG_UNUSED_0x...' define in the project's flags file in place,
// keeping its value. The claimed line is tagged with a marker comment that records the original name, so that
// Porymap can later return the flag to the free pool once no item ball uses it anymore. Flags without the marker
// (i.e. any flag not created by Porymap) are never modified.

#include "project.h"
#include "log.h"
#include "utility.h"
#include "itemball.h"

#include <QDirIterator>
#include <QFile>
#include <QRegularExpression>

namespace {

const QString unusedComment = QStringLiteral("// Unused Flag");
const QString markerCommentFormat = QStringLiteral("// Item ball (Porymap, was %1)");
const QString hiddenMarkerCommentFormat = QStringLiteral("// Hidden item (Porymap, was %1)");

// Flags below this value are temporary flags, which are cleared whenever a map is loaded.
constexpr int minItemFlagValue = 0x20;
// Fallback for FLAG_HIDDEN_ITEMS_START. A hidden item's flag is stored as an offset from it, so hidden item flags
// must be at or above it (asm/macros/map.inc rejects anything lower).
constexpr int defaultHiddenItemsStart = 0x1F4;
// Fallback for the start of the trainer flags, if the define can't be found. Every flag from here on is a trainer,
// system, daily or special flag, which are unsafe for item balls (e.g. daily flags reset each day).
constexpr int defaultTrainerFlagsStart = 0x500;

// #define FLAG_UNUSED_0x4C5    0x4C5 // Unused Flag
const QRegularExpression unusedLineRegex(QStringLiteral(
    R"(^(\s*#define\s+)(FLAG_UNUSED_0x([0-9A-Fa-f]+))(\s+)(\S+)(\s*)//\s*Unused Flag\s*$)"));

// #define FLAG_ITEM_ROUTE102_RARE_CANDY    0x4C5 // Item ball (Porymap, was FLAG_UNUSED_0x4C5)
// #define FLAG_HIDDEN_ITEM_ROUTE102_POTION 0x264 // Hidden item (Porymap, was FLAG_UNUSED_0x264)
const QRegularExpression markerLineRegex(QStringLiteral(
    R"(^(\s*#define\s+)(\w+)(\s+)(\S+)(\s*)//\s*(?:Item ball|Hidden item) \(Porymap, was (FLAG_UNUSED_0x[0-9A-Fa-f]+)\)\s*$)"));

const QRegularExpression hiddenItemsStartRegex(QStringLiteral(
    R"(^\s*#define\s+FLAG_HIDDEN_ITEMS_START\s+(0[xX][0-9A-Fa-f]+|\d+)\b)"), QRegularExpression::MultilineOption);

const QRegularExpression trainerFlagsStartRegex(QStringLiteral(
    R"(^\s*#define\s+TRAINER_FLAGS_START\s+(0[xX][0-9A-Fa-f]+|\d+)\b)"), QRegularExpression::MultilineOption);

bool parseIntLiteral(const QString &text, int *value) {
    bool ok;
    *value = text.startsWith("0x", Qt::CaseInsensitive) ? text.mid(2).toInt(&ok, 16) : text.toInt(&ok, 10);
    return ok;
}

bool isIdentifierChar(char c) {
    return (c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_';
}

// Number of whole-word occurrences of 'word' in 'data'.
int countWord(const QByteArray &data, const QByteArray &word) {
    int count = 0;
    qsizetype pos = 0;
    while ((pos = data.indexOf(word, pos)) >= 0) {
        qsizetype end = pos + word.length();
        bool startOk = (pos == 0) || !isIdentifierChar(data.at(pos - 1));
        bool endOk = (end >= data.length()) || !isIdentifierChar(data.at(end));
        if (startOk && endOk)
            count++;
        pos = end;
    }
    return count;
}

// Rebuild a define line with a new name and comment, keeping the value in the same column where possible.
QString rebuildLine(const QString &prefix, const QString &oldName, const QString &padding, const QString &value,
                    const QString &commentPadding, const QString &newName, const QString &comment) {
    int padWidth = qMax(1, int(oldName.length() + padding.length() - newName.length()));
    return prefix + newName + QString(padWidth, ' ') + value + (commentPadding.isEmpty() ? QStringLiteral(" ") : commentPadding) + comment;
}

// Returns the column where the value starts on the nearest define line to 'index', for restoring a freed flag's
// alignment. Porymap item ball lines are skipped, and at equal distance an unused flag line wins over other defines.
// Returns -1 if there's nothing to align with.
int findValueColumn(const QStringList &lines, int index) {
    static const QRegularExpression defineRegex(QStringLiteral(R"(^(\s*#define\s+\w+\s+)\S)"));
    constexpr int maxDistance = 30;
    for (int distance = 1; distance <= maxDistance; distance++) {
        int column = -1;
        for (int i : {index - distance, index + distance}) {
            if (i < 0 || i >= lines.length())
                continue;
            QString line = lines.at(i);
            if (line.endsWith('\r')) line.chop(1);
            if (markerLineRegex.match(line).hasMatch())
                continue;
            auto match = defineRegex.match(line);
            if (!match.hasMatch())
                continue;
            if (unusedLineRegex.match(line).hasMatch())
                return match.capturedLength(1);
            if (column < 0)
                column = match.capturedLength(1);
        }
        if (column >= 0)
            return column;
    }
    return -1;
}

} // namespace

QString Project::flagsFilepath() const {
    return QString("%1/%2").arg(this->root).arg(projectConfig.getFilePath(ProjectFilePath::constants_flags));
}

// Returns the subset of 'names' that appear as whole words in the project's source files (src/, include/, data/),
// ignoring 'excludeFilepath'.
QSet<QString> Project::findReferencedNames(const QSet<QString> &names, const QString &excludeFilepath) const {
    QSet<QString> found;
    if (names.isEmpty())
        return found;

    QList<QByteArray> remaining;
    for (const auto &name : names)
        remaining.append(name.toUtf8());

    // All the names we look for share a prefix, which makes a cheap pre-filter for each file.
    QByteArray commonPrefix = remaining.first();
    for (const auto &name : remaining) {
        int i = 0;
        while (i < commonPrefix.length() && i < name.length() && commonPrefix.at(i) == name.at(i)) i++;
        commonPrefix.truncate(i);
    }

    static const QStringList nameFilters = {"*.c", "*.h", "*.inc", "*.s", "*.json", "*.pory", "*.txt"};
    for (const QString &dir : {QStringLiteral("src"), QStringLiteral("include"), QStringLiteral("data")}) {
        QDirIterator it(QString("%1/%2").arg(this->root).arg(dir), nameFilters, QDir::Files, QDirIterator::Subdirectories);
        while (it.hasNext() && !remaining.isEmpty()) {
            const QString filepath = it.next();
            if (filepath == excludeFilepath)
                continue;
            QFile file(filepath);
            if (!file.open(QIODevice::ReadOnly))
                continue;
            const QByteArray data = file.readAll();
            if (!commonPrefix.isEmpty() && !data.contains(commonPrefix))
                continue;
            for (auto nameIt = remaining.begin(); nameIt != remaining.end();) {
                if (countWord(data, *nameIt) > 0) {
                    found.insert(QString::fromUtf8(*nameIt));
                    nameIt = remaining.erase(nameIt);
                } else {
                    ++nameIt;
                }
            }
        }
    }
    return found;
}

Project::ItemFlagSlots Project::scanItemFlagSlots() {
    ItemFlagSlots flagSlots;

    const QString filepath = flagsFilepath();
    QFile file(filepath);
    if (!file.open(QIODevice::ReadOnly)) {
        flagSlots.error = QString("Could not read '%1'").arg(projectConfig.getFilePath(ProjectFilePath::constants_flags));
        return flagSlots;
    }
    const QByteArray data = file.readAll();
    const QString text = QString::fromUtf8(data);

    int trainerFlagsStart = defaultTrainerFlagsStart;
    auto trainerMatch = trainerFlagsStartRegex.match(text);
    if (trainerMatch.hasMatch())
        parseIntLiteral(trainerMatch.captured(1), &trainerFlagsStart);
    flagSlots.hiddenItemsStart = defaultHiddenItemsStart;
    auto hiddenMatch = hiddenItemsStartRegex.match(text);
    if (hiddenMatch.hasMatch())
        parseIntLiteral(hiddenMatch.captured(1), &flagSlots.hiddenItemsStart);

    QStringList candidates;
    QHash<QString, int> candidateValues;
    for (const QString &line : text.split('\n')) {
        QString trimmed = line;
        if (trimmed.endsWith('\r')) trimmed.chop(1);

        auto markerMatch = markerLineRegex.match(trimmed);
        if (markerMatch.hasMatch()) {
            flagSlots.claimed.append(markerMatch.captured(2));
            continue;
        }

        auto match = unusedLineRegex.match(trimmed);
        if (!match.hasMatch())
            continue;

        // Only accept plain literal values that agree with the name, e.g. 'FLAG_UNUSED_0x4C5 0x4C5'.
        // Values defined by expressions (system and daily flags) are skipped.
        int nameValue, value;
        if (!parseIntLiteral("0x" + match.captured(3), &nameValue) || !parseIntLiteral(match.captured(5), &value))
            continue;
        if (nameValue != value || value < minItemFlagValue || value >= trainerFlagsStart)
            continue;

        // The define itself must be the only use of this name in the flags file
        // (e.g. FLAG_UNUSED_0x91F is used to define DAILY_FLAGS_START).
        if (countWord(data, match.captured(2).toUtf8()) != 1)
            continue;

        candidates.append(match.captured(2));
        candidateValues.insert(match.captured(2), value);
    }

    // Skip names that are used anywhere else in the project (config headers can point at unused flags).
    // Scanning the project is slow, so the result is cached until the project is reloaded.
    if (!this->referencedUnusedFlagsCached) {
        this->referencedUnusedFlagsCache = findReferencedNames(QSet<QString>(candidates.begin(), candidates.end()), filepath);
        this->referencedUnusedFlagsCached = true;
    }
    for (const auto &name : candidates) {
        if (this->referencedUnusedFlagsCache.contains(name)) continue;
        flagSlots.free.append(name);
        if (candidateValues.value(name) >= flagSlots.hiddenItemsStart)
            flagSlots.freeHidden.append(name);
    }
    return flagSlots;
}

bool Project::isPorymapItemFlag(const QString &flag) {
    return scanItemFlagSlots().claimed.contains(flag);
}

QString Project::getNewItemFlagName(const Map *map, const QString &item, bool hiddenItem) const {
    if (!map) return QString();
    QString itemName = item;
    static const QString itemPrefix = QStringLiteral("ITEM_");
    if (itemName.startsWith(itemPrefix))
        itemName.remove(0, itemPrefix.length());

    const QString base = QString("%1_%2_%3").arg(hiddenItem ? "FLAG_HIDDEN_ITEM" : "FLAG_ITEM")
                                           .arg(Util::toDefineCase(map->name())).arg(itemName);
    QString name = base;
    int suffix = 2;
    while (this->flagNames.contains(name) || !isIdentifierUnique(name)) {
        name = QString("%1_%2").arg(base).arg(suffix++);
    }
    return name;
}

bool Project::isValidNewFlagName(const QString &name, QString *error) const {
    static const QRegularExpression identifierRegex(QStringLiteral("^[A-Za-z_][A-Za-z0-9_]*$"));
    if (!identifierRegex.match(name).hasMatch()) {
        if (error) *error = QString("'%1' is not a valid identifier.").arg(name);
        return false;
    }
    if (this->flagNames.contains(name) || !isIdentifierUnique(name)) {
        if (error) *error = QString("'%1' is already defined.").arg(name);
        return false;
    }
    return true;
}

bool Project::claimItemFlag(const QString &newName, QString *error, bool hiddenItem) {
    if (!isValidNewFlagName(newName, error))
        return false;

    const ItemFlagSlots flagSlots = scanItemFlagSlots();
    if (!flagSlots.error.isEmpty()) {
        if (error) *error = flagSlots.error;
        return false;
    }
    // Hidden items need a flag at or above FLAG_HIDDEN_ITEMS_START. Item balls can use any free flag, so they take
    // the ones below it first, leaving the higher ones for hidden items.
    QString slotName;
    if (hiddenItem) {
        slotName = flagSlots.freeHidden.value(0);
    } else {
        for (const auto &name : flagSlots.free) {
            if (!flagSlots.freeHidden.contains(name)) { slotName = name; break; }
        }
        if (slotName.isEmpty()) slotName = flagSlots.free.value(0);
    }
    if (slotName.isEmpty()) {
        if (error) *error = QString("There are no free FLAG_UNUSED_0x... flags%1 left in '%2'.")
                                .arg(hiddenItem ? QStringLiteral(" at or above FLAG_HIDDEN_ITEMS_START") : QString())
                                .arg(projectConfig.getFilePath(ProjectFilePath::constants_flags));
        return false;
    }

    const QString filepath = flagsFilepath();
    QFile file(filepath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) *error = QString("Could not read '%1'").arg(filepath);
        return false;
    }
    QStringList lines = QString::fromUtf8(file.readAll()).split('\n');
    file.close();

    bool replaced = false;
    for (auto &line : lines) {
        const bool hasCR = line.endsWith('\r');
        const QString trimmed = hasCR ? line.chopped(1) : line;
        auto match = unusedLineRegex.match(trimmed);
        if (!match.hasMatch() || match.captured(2) != slotName)
            continue;
        line = rebuildLine(match.captured(1), match.captured(2), match.captured(4), match.captured(5), match.captured(6),
                           newName, (hiddenItem ? hiddenMarkerCommentFormat : markerCommentFormat).arg(slotName)) + (hasCR ? "\r" : "");
        replaced = true;
        break;
    }
    if (!replaced) {
        if (error) *error = QString("Could not find '%1' in '%2'").arg(slotName).arg(filepath);
        return false;
    }

    ignoreWatchedFileTemporarily(filepath);
    if (!saveTextFile(filepath, lines.join('\n'))) {
        if (error) *error = QString("Could not write '%1'").arg(filepath);
        return false;
    }

    this->flagNames.removeOne(slotName);
    this->flagNames.append(newName);
    this->pendingItemFlagReleases.remove(newName);
    logInfo(QString("Renamed '%1' to '%2' in '%3' for a new %4.")
            .arg(slotName).arg(newName).arg(hiddenItem ? "hidden item" : "item ball").arg(projectConfig.getFilePath(ProjectFilePath::constants_flags)));
    emit itemFlagsChanged();
    return true;
}

void Project::queueItemFlagRelease(const QString &flag) {
    if (!flag.isEmpty())
        this->pendingItemFlagReleases.insert(flag);
}

// Called after a map is saved. Returns flags of deleted item balls to the free pool if nothing uses them anymore.
void Project::releaseUnusedItemFlags() {
    if (this->pendingItemFlagReleases.isEmpty())
        return;

    QSet<QString> toRelease = this->pendingItemFlagReleases;
    this->pendingItemFlagReleases.clear();

    // Still used by an event on a loaded map (including unsaved maps, or a deletion that was undone)?
    for (const auto &mapName : this->loadedMapNames) {
        Map *map = this->maps.value(mapName);
        if (!map) continue;
        for (const auto &event : map->getEvents(Event::Group::Object)) {
            if (event->getEventType() != Event::Type::Object) continue;
            const QString flag = static_cast<ObjectEvent *>(event)->getFlag();
            if (toRelease.remove(flag)) {
                logInfo(QString("Keeping item flag '%1': it is still used on map '%2'.").arg(flag).arg(mapName));
            }
        }
        for (const auto &event : map->getEvents(Event::Group::Bg)) {
            if (event->getEventType() != Event::Type::HiddenItem) continue;
            const QString flag = static_cast<HiddenItemEvent *>(event)->getFlag();
            if (toRelease.remove(flag)) {
                logInfo(QString("Keeping item flag '%1': it is still used on map '%2'.").arg(flag).arg(mapName));
            }
        }
    }
    if (toRelease.isEmpty())
        return;

    // Still referenced on disk (other maps, scripts, source)?
    const QString filepath = flagsFilepath();
    const QSet<QString> referenced = findReferencedNames(toRelease, filepath);
    for (const auto &flag : referenced) {
        logInfo(QString("Keeping item ball flag '%1': it is still referenced in the project.").arg(flag));
        toRelease.remove(flag);
    }
    if (toRelease.isEmpty())
        return;

    QFile file(filepath);
    if (!file.open(QIODevice::ReadOnly)) {
        logError(QString("Could not read '%1' to release item ball flags.").arg(filepath));
        return;
    }
    QStringList lines = QString::fromUtf8(file.readAll()).split('\n');
    file.close();

    QStringList released;
    for (int i = 0; i < lines.length(); i++) {
        QString &line = lines[i];
        const bool hasCR = line.endsWith('\r');
        const QString trimmed = hasCR ? line.chopped(1) : line;
        auto match = markerLineRegex.match(trimmed);
        if (!match.hasMatch() || !toRelease.contains(match.captured(2)))
            continue;
        const QString flag = match.captured(2);
        const QString originalName = match.captured(6);
        const QString prefix = match.captured(1);

        // The original padding isn't recorded, so align the value with the surrounding defines (as the original was).
        QString padding;
        int column = findValueColumn(lines, i);
        if (column > prefix.length() + originalName.length())
            padding = QString(column - prefix.length() - originalName.length(), ' ');
        else
            padding = QStringLiteral(" ");
        line = prefix + originalName + padding + match.captured(4) + (match.captured(5).isEmpty() ? QStringLiteral(" ") : match.captured(5))
             + unusedComment + (hasCR ? "\r" : "");
        this->flagNames.removeOne(flag);
        this->flagNames.append(originalName);
        released.append(QString("'%1' -> '%2'").arg(flag).arg(originalName));
    }
    if (released.isEmpty())
        return;

    ignoreWatchedFileTemporarily(filepath);
    if (!saveTextFile(filepath, lines.join('\n'))) {
        logError(QString("Could not write '%1' to release item ball flags.").arg(filepath));
        return;
    }
    logInfo(QString("Released unused item ball flags in '%1': %2")
            .arg(projectConfig.getFilePath(ProjectFilePath::constants_flags)).arg(released.join(", ")));
    emit itemFlagsChanged();
}

// Whether the project has the shared item ball script that pokeemerald-expansion item balls rely on.
bool Project::hasItemBallScript() const {
    const QByteArray label = ItemBall::script.toUtf8() + "::";
    QDirIterator it(QString("%1/data/scripts").arg(this->root), {"*.inc", "*.s", "*.pory"}, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile file(it.next());
        if (file.open(QIODevice::ReadOnly) && file.readAll().contains(label))
            return true;
    }
    return false;
}
