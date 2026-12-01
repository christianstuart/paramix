#pragma once

#include <QString>
#include <QVector>

/// One condition of a rekordbox intelligent playlist.
struct SmartPlaylistCondition {
    QString property;
    QString op;
    QString left;
    QString right;
    QString unit;

    bool operator==(const SmartPlaylistCondition& other) const {
        return property == other.property && op == other.op &&
                left == other.left && right == other.right &&
                unit == other.unit;
    }
};

/// The rule stored in `Playlists.smart_rule`.
///
/// The serialized form is rekordbox's `SmartList` XML: one line, a `NODE`
/// with `Id`, `LogicalOperator` and `AutomaticUpdate`, then one `CONDITION`
/// per row. Paramix writes flat all/any rules; the parser also accepts nested
/// groups and flattens their conditions so a rule written by another tool
/// still opens.
class SmartPlaylistRule {
  public:
    enum class Logic {
        All,
        Any,
    };

    Logic logic = Logic::All;
    QVector<SmartPlaylistCondition> conditions;

    bool isEmpty() const {
        return conditions.isEmpty();
    }

    /// `ok` is false when the text is not a `NODE` document. A rule with no
    /// conditions parses successfully and is empty.
    static SmartPlaylistRule parse(const QString& xml, bool* ok = nullptr);

    /// rekordbox-compatible serialization. `playlistId` is the row id.
    QString toXml(qint64 playlistId) const;

    static QString escapeAttribute(const QString& text);
};
