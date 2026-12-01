#include "library/smartplaylist/smartplaylistservice.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QStringList>
#include <QVariant>
#include <QtDebug>
#include <utility>

#include "library/dao/playlistdao.h"
#include "library/queryutil.h"
#include "library/trackcollection.h"

namespace {

int colorId(const QString& value) {
    bool ok = false;
    const int id = value.toInt(&ok);
    if (ok) {
        return id;
    }
    const QString folded = value.trimmed().toLower();
    if (folded.isEmpty() || folded == QLatin1String("no color")) {
        return 0;
    }
    static const QStringList names = {
            QStringLiteral("pink"),
            QStringLiteral("red"),
            QStringLiteral("orange"),
            QStringLiteral("yellow"),
            QStringLiteral("green"),
            QStringLiteral("aqua"),
            QStringLiteral("blue"),
            QStringLiteral("purple"),
    };
    return names.indexOf(folded) + 1;
}

} // namespace

SmartPlaylistService::SmartPlaylistService(TrackCollection* pTrackCollection)
        : m_pTrackCollection(pTrackCollection) {
}

QString SmartPlaylistService::columnFor(const QString& property) {
    if (property == QLatin1String("name")) {
        return QStringLiteral("library.title");
    }
    if (property == QLatin1String("artist")) {
        return QStringLiteral("library.artist");
    }
    if (property == QLatin1String("album")) {
        return QStringLiteral("library.album");
    }
    if (property == QLatin1String("albumArtist")) {
        return QStringLiteral("library.album_artist");
    }
    if (property == QLatin1String("producer")) {
        return QStringLiteral("library.composer");
    }
    if (property == QLatin1String("genre")) {
        return QStringLiteral("library.genre");
    }
    if (property == QLatin1String("key")) {
        return QStringLiteral("library.key");
    }
    if (property == QLatin1String("comments")) {
        return QStringLiteral("library.comment");
    }
    if (property == QLatin1String("label")) {
        return QStringLiteral("library.label");
    }
    if (property == QLatin1String("originalArtist")) {
        return QStringLiteral("library.original_artist");
    }
    if (property == QLatin1String("remixer")) {
        return QStringLiteral("library.remixer");
    }
    if (property == QLatin1String("lyricist")) {
        return QStringLiteral("library.lyricist");
    }
    if (property == QLatin1String("mixName")) {
        return QStringLiteral("library.mix_name");
    }
    if (property == QLatin1String("discNumber")) {
        return QStringLiteral("library.disc_number");
    }
    if (property == QLatin1String("releaseDate")) {
        return QStringLiteral("library.release_date");
    }
    if (property == QLatin1String("message")) {
        return QStringLiteral("library.message");
    }
    if (property == QLatin1String("fileName")) {
        return QStringLiteral("track_locations.filename");
    }
    if (property == QLatin1String("bpm")) {
        return QStringLiteral("library.bpm");
    }
    if (property == QLatin1String("rating")) {
        return QStringLiteral("library.rating");
    }
    if (property == QLatin1String("grouping")) {
        return QStringLiteral("library.color");
    }
    if (property == QLatin1String("counter")) {
        return QStringLiteral("library.timesplayed");
    }
    if (property == QLatin1String("duration")) {
        return QStringLiteral("library.duration");
    }
    if (property == QLatin1String("year")) {
        return QStringLiteral("library.year");
    }
    if (property == QLatin1String("stockDate")) {
        return QStringLiteral("library.datetime_added");
    }
    // label, originalArtist, remixedBy, mixName, dateCreated, dateReleased and
    // myTag arrive with the metadata/tag work. Until then a rule using one is
    // an empty playlist rather than a rule that silently matches everything.
    return QString();
}

bool SmartPlaylistService::isNumericProperty(const QString& property) {
    return property == QLatin1String("bpm") ||
            property == QLatin1String("rating") ||
            property == QLatin1String("grouping") ||
            property == QLatin1String("counter") ||
            property == QLatin1String("duration") ||
            property == QLatin1String("year");
}

bool SmartPlaylistService::isDateProperty(const QString& property) {
    return property == QLatin1String("stockDate");
}

bool SmartPlaylistService::isBpmProperty(const QString& property) {
    return property == QLatin1String("bpm");
}

QString SmartPlaylistService::whereClause(const SmartPlaylistRule& rule,
        QVariantList* pValues) {
    if (rule.conditions.isEmpty()) {
        return QStringLiteral("1=0");
    }

    const auto bind = [pValues](const QVariant& value) {
        pValues->append(value);
        return QStringLiteral("?");
    };

    QStringList parts;
    for (const SmartPlaylistCondition& condition : rule.conditions) {
        if (condition.property == QLatin1String("myTag")) {
            bool tagOk = false;
            const int tagId = condition.left.toInt(&tagOk);
            if (!tagOk || (condition.op != QLatin1String("8") && condition.op != QLatin1String("9"))) {
                parts.append(QStringLiteral("1=0"));
                continue;
            }
            const QString exists = QStringLiteral(
                    "EXISTS (SELECT 1 FROM TrackMyTag "
                    "WHERE TrackMyTag.track_id = library.id "
                    "AND TrackMyTag.tag_id = %1)")
                                           .arg(bind(tagId));
            parts.append(condition.op == QLatin1String("8")
                            ? exists
                            : QStringLiteral("NOT %1").arg(exists));
            continue;
        }

        const QString column = columnFor(condition.property);
        if (column.isEmpty()) {
            parts.append(QStringLiteral("1=0"));
            continue;
        }

        if (isDateProperty(condition.property)) {
            const QString dateColumn = QStringLiteral("DATE(%1)").arg(column);
            if (condition.op == QLatin1String("6") ||
                    condition.op == QLatin1String("7")) {
                bool ok = false;
                const int count = condition.left.toInt(&ok);
                if (!ok || count <= 0) {
                    parts.append(QStringLiteral("1=0"));
                    continue;
                }
                const QString unit = condition.unit.toLower() ==
                                QLatin1String("month")
                        ? QStringLiteral("month")
                        : QStringLiteral("day");
                const QString modifier = QStringLiteral("-%1 %2")
                                                 .arg(QString::number(count), unit);
                parts.append(QStringLiteral("%1 %2 DATE('now', %3)")
                                .arg(dateColumn,
                                        condition.op == QLatin1String("6")
                                                ? QStringLiteral(">=")
                                                : QStringLiteral("<"),
                                        bind(modifier)));
                continue;
            }
            if (condition.op == QLatin1String("5")) {
                const QString leftPlaceholder = bind(condition.left);
                const QString rightPlaceholder = bind(condition.right);
                parts.append(QStringLiteral(
                        "(%1 >= DATE(%2) AND %3 <= DATE(%4))")
                                .arg(dateColumn,
                                        leftPlaceholder,
                                        dateColumn,
                                        rightPlaceholder));
                continue;
            }
            QString comparator;
            if (condition.op == QLatin1String("1")) {
                comparator = QStringLiteral("=");
            } else if (condition.op == QLatin1String("2")) {
                comparator = QStringLiteral("<>");
            } else if (condition.op == QLatin1String("3")) {
                comparator = QStringLiteral(">");
            } else if (condition.op == QLatin1String("4")) {
                comparator = QStringLiteral("<");
            }
            if (comparator.isEmpty()) {
                parts.append(QStringLiteral("1=0"));
            } else {
                parts.append(QStringLiteral("%1 %2 DATE(%3)")
                                .arg(dateColumn, comparator, bind(condition.left)));
            }
            continue;
        }

        if (isNumericProperty(condition.property)) {
            bool leftOk = false;
            bool rightOk = false;
            double left = condition.left.toDouble(&leftOk);
            double right = condition.right.toDouble(&rightOk);
            if (isBpmProperty(condition.property)) {
                left /= 100.0;
                right /= 100.0;
            }
            if (condition.property == QLatin1String("grouping")) {
                left = colorId(condition.left);
                right = colorId(condition.right);
                leftOk = true;
                rightOk = true;
            }
            if (!leftOk) {
                parts.append(QStringLiteral("1=0"));
                continue;
            }
            const QString expression = condition.property == QLatin1String("grouping")
                    ? QStringLiteral("COALESCE(%1, 0)").arg(column)
                    : column;
            if (condition.op == QLatin1String("1")) {
                parts.append(QStringLiteral("%1 = %2")
                                .arg(expression, bind(left)));
            } else if (condition.op == QLatin1String("2")) {
                parts.append(QStringLiteral("COALESCE(%1, 0) <> %2")
                                .arg(expression, bind(left)));
            } else if (condition.op == QLatin1String("3")) {
                parts.append(QStringLiteral("%1 > %2")
                                .arg(expression, bind(left)));
            } else if (condition.op == QLatin1String("4")) {
                parts.append(QStringLiteral("%1 < %2")
                                .arg(expression, bind(left)));
            } else if (condition.op == QLatin1String("5") && rightOk) {
                const QString leftPlaceholder = bind(left);
                const QString rightPlaceholder = bind(right);
                parts.append(QStringLiteral("(%1 >= %2 AND %3 <= %4)")
                                .arg(expression,
                                        leftPlaceholder,
                                        expression,
                                        rightPlaceholder));
            } else {
                parts.append(QStringLiteral("1=0"));
            }
            continue;
        }

        const QString expression =
                QStringLiteral("LOWER(COALESCE(%1, ''))").arg(column);
        if (condition.op == QLatin1String("1")) {
            parts.append(QStringLiteral("%1 = LOWER(%2)")
                            .arg(expression, bind(condition.left)));
        } else if (condition.op == QLatin1String("2")) {
            parts.append(QStringLiteral("%1 <> LOWER(%2)")
                            .arg(expression, bind(condition.left)));
        } else if (condition.op == QLatin1String("8")) {
            parts.append(QStringLiteral("INSTR(%1, LOWER(%2)) > 0")
                            .arg(expression, bind(condition.left)));
        } else if (condition.op == QLatin1String("9")) {
            parts.append(QStringLiteral("INSTR(%1, LOWER(%2)) = 0")
                            .arg(expression, bind(condition.left)));
        } else if (condition.op == QLatin1String("10")) {
            const QString placeholder = bind(condition.left);
            parts.append(QStringLiteral(
                    "SUBSTR(%1, 1, LENGTH(%2)) = LOWER(%3)")
                            .arg(expression,
                                    placeholder,
                                    placeholder));
        } else if (condition.op == QLatin1String("11")) {
            if (condition.left.isEmpty()) {
                parts.append(QStringLiteral("%1 = ''").arg(expression));
            } else {
                const QString placeholder = bind(condition.left);
                parts.append(QStringLiteral(
                        "SUBSTR(%1, -LENGTH(%2)) = LOWER(%3)")
                                .arg(expression,
                                        placeholder,
                                        placeholder));
            }
        } else {
            parts.append(QStringLiteral("1=0"));
        }
    }

    const QString join = rule.logic == SmartPlaylistRule::Logic::Any
            ? QStringLiteral(" OR ")
            : QStringLiteral(" AND ");
    return QStringLiteral("(%1)").arg(parts.join(join));
}

bool SmartPlaylistService::refresh(int playlistId) const {
    if (m_pTrackCollection == nullptr || playlistId == kInvalidPlaylistId) {
        return false;
    }
    PlaylistDAO& playlistDao = m_pTrackCollection->getPlaylistDAO();
    const QString xml = playlistDao.getSmartRule(playlistId);

    QSqlDatabase database = m_pTrackCollection->database();
    const auto clearRows = [&database, playlistId]() {
        QSqlQuery clear(database);
        clear.prepare(QStringLiteral(
                "DELETE FROM PlaylistTracks WHERE playlist_id = :id"));
        clear.bindValue(QStringLiteral(":id"), playlistId);
        return clear.exec();
    };

    if (xml.trimmed().isEmpty()) {
        return clearRows();
    }
    bool ok = false;
    const SmartPlaylistRule rule = SmartPlaylistRule::parse(xml, &ok);
    if (!ok) {
        qWarning() << "Ignoring malformed smart playlist rule for" << playlistId;
        return false;
    }
    if (rule.isEmpty()) {
        return clearRows();
    }

    QVariantList values;
    const QString where = whereClause(rule, &values);
    QSqlQuery select(database);
    select.prepare(QStringLiteral(
            "SELECT library.id FROM library "
            "LEFT JOIN track_locations "
            "ON library.location = track_locations.id "
            "WHERE COALESCE(library.mixxx_deleted, 0) = 0 AND %1 "
            "ORDER BY library.artist COLLATE NOCASE, "
            "library.album COLLATE NOCASE, library.tracknumber, "
            "library.title COLLATE NOCASE")
                    .arg(where));
    for (const QVariant& value : std::as_const(values)) {
        select.addBindValue(value);
    }
    if (!select.exec()) {
        LOG_FAILED_QUERY(select);
        return false;
    }

    QList<int> trackIds;
    while (select.next()) {
        trackIds.append(select.value(0).toInt());
    }

    if (!database.transaction()) {
        qWarning() << "Could not start smart playlist transaction";
        return false;
    }
    QSqlQuery clear(database);
    clear.prepare(QStringLiteral(
            "DELETE FROM PlaylistTracks WHERE playlist_id = :id"));
    clear.bindValue(QStringLiteral(":id"), playlistId);
    if (!clear.exec()) {
        LOG_FAILED_QUERY(clear);
        database.rollback();
        return false;
    }
    QSqlQuery insert(database);
    insert.prepare(QStringLiteral(
            "INSERT INTO PlaylistTracks "
            "(playlist_id, track_id, position, pl_datetime_added) "
            "VALUES (:playlist_id, :track_id, :position, CURRENT_TIMESTAMP)"));
    int position = 0;
    for (const int trackId : std::as_const(trackIds)) {
        insert.bindValue(QStringLiteral(":playlist_id"), playlistId);
        insert.bindValue(QStringLiteral(":track_id"), trackId);
        insert.bindValue(QStringLiteral(":position"), position++);
        if (!insert.exec()) {
            LOG_FAILED_QUERY(insert);
            database.rollback();
            return false;
        }
    }
    if (!database.commit()) {
        database.rollback();
        return false;
    }
    return true;
}

int SmartPlaylistService::refreshAll() const {
    if (m_pTrackCollection == nullptr) {
        return 0;
    }
    int refreshed = 0;
    for (const int playlistId : m_pTrackCollection->getPlaylistDAO()
                    .getSmartPlaylistIds()) {
        if (refresh(playlistId)) {
            ++refreshed;
        }
    }
    return refreshed;
}
