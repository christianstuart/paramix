#include "library/dao/mytagdao.h"

#include <QSqlQuery>
#include <QVariant>
#include <QtDebug>

#include "library/queryutil.h"

namespace {

MyTagCategory readCategory(const QSqlQuery& query) {
    MyTagCategory category;
    category.id = query.value(QStringLiteral("id")).toInt();
    category.name = query.value(QStringLiteral("name")).toString();
    category.position = query.value(QStringLiteral("position")).toInt();
    return category;
}

MyTag readTag(const QSqlQuery& query) {
    MyTag tag;
    tag.id = query.value(QStringLiteral("id")).toInt();
    tag.categoryId = query.value(QStringLiteral("category_id")).toInt();
    tag.name = query.value(QStringLiteral("name")).toString();
    tag.position = query.value(QStringLiteral("position")).toInt();
    return tag;
}

} // namespace

QList<MyTagCategory> MyTagDao::categories() const {
    QList<MyTagCategory> result;
    QSqlQuery query(m_database);
    if (!query.exec(QStringLiteral(
                "SELECT id, name, position FROM MyTagCategory "
                "ORDER BY position, id"))) {
        LOG_FAILED_QUERY(query);
        return result;
    }
    while (query.next()) {
        result.append(readCategory(query));
    }
    return result;
}

QList<MyTag> MyTagDao::tags(int categoryId) const {
    QList<MyTag> result;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT id, category_id, name, position FROM MyTag "
            "WHERE category_id = :category ORDER BY position, id"));
    query.bindValue(QStringLiteral(":category"), categoryId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return result;
    }
    while (query.next()) {
        result.append(readTag(query));
    }
    return result;
}

int MyTagDao::categoryCount() const {
    QSqlQuery query(m_database);
    if (!query.exec(QStringLiteral("SELECT COUNT(*) FROM MyTagCategory")) ||
            !query.next()) {
        return 0;
    }
    return query.value(0).toInt();
}

int MyTagDao::ensureDefaultCategory() {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT id FROM MyTagCategory ORDER BY position, id LIMIT 1"));
    if (query.exec() && query.next()) {
        return query.value(0).toInt();
    }
    query.prepare(QStringLiteral(
            "INSERT INTO MyTagCategory (name, position) VALUES ('My Tag', 0)"));
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return -1;
    }
    return query.lastInsertId().toInt();
}

int MyTagDao::nextTagPosition(int categoryId) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT COALESCE(MAX(position), -1) + 1 FROM MyTag "
            "WHERE category_id = :category"));
    query.bindValue(QStringLiteral(":category"), categoryId);
    if (!query.exec() || !query.next()) {
        return 0;
    }
    return query.value(0).toInt();
}

int MyTagDao::createTag(int categoryId, const QString& name) {
    const QString trimmed = name.trimmed();
    if (categoryId < 0 || trimmed.isEmpty()) {
        return -1;
    }
    if (tags(categoryId).size() >= kMaxTagsPerCategory) {
        return -1;
    }
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "INSERT INTO MyTag (category_id, name, position) "
            "VALUES (:category, :name, :position)"));
    query.bindValue(QStringLiteral(":category"), categoryId);
    query.bindValue(QStringLiteral(":name"), trimmed);
    query.bindValue(QStringLiteral(":position"), nextTagPosition(categoryId));
    if (!query.exec()) {
        return -1;
    }
    return query.lastInsertId().toInt();
}

QString MyTagDao::uniqueCommentName(int categoryId) const {
    QSet<QString> names;
    for (const MyTag& tag : tags(categoryId)) {
        names.insert(tag.name);
    }
    if (!names.contains(QStringLiteral("My Comment"))) {
        return QStringLiteral("My Comment");
    }
    for (int i = 2; i < 1000; ++i) {
        const QString candidate = QStringLiteral("My Comment (%1)").arg(i);
        if (!names.contains(candidate)) {
            return candidate;
        }
    }
    return QStringLiteral("My Comment");
}

int MyTagDao::createCommentTag(int categoryId) {
    return createTag(categoryId, uniqueCommentName(categoryId));
}

bool MyTagDao::renameTag(int tagId, const QString& name) {
    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        return false;
    }
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "UPDATE MyTag SET name = :name WHERE id = :id"));
    query.bindValue(QStringLiteral(":name"), trimmed);
    query.bindValue(QStringLiteral(":id"), tagId);
    if (!query.exec()) {
        return false;
    }
    return query.numRowsAffected() > 0;
}

bool MyTagDao::deleteTag(int tagId) {
    ScopedTransaction transaction(m_database);
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("DELETE FROM TrackMyTag WHERE tag_id = :id"));
    query.bindValue(QStringLiteral(":id"), tagId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    query.prepare(QStringLiteral("DELETE FROM MyTag WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), tagId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    transaction.commit();
    return true;
}

QString MyTagDao::tagName(int tagId) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("SELECT name FROM MyTag WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), tagId);
    if (!query.exec() || !query.next()) {
        return QString();
    }
    return query.value(0).toString();
}

int MyTagDao::tagCategory(int tagId) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT category_id FROM MyTag WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), tagId);
    if (!query.exec() || !query.next()) {
        return -1;
    }
    return query.value(0).toInt();
}

QSet<int> MyTagDao::trackTagIds(const TrackId& trackId) const {
    QSet<int> ids;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT tag_id FROM TrackMyTag WHERE track_id = :track"));
    query.bindValue(QStringLiteral(":track"), trackId.toVariant());
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return ids;
    }
    while (query.next()) {
        ids.insert(query.value(0).toInt());
    }
    return ids;
}

QStringList MyTagDao::tagNamesForTrack(const TrackId& trackId) const {
    QStringList names;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT MyTag.name FROM TrackMyTag "
            "JOIN MyTag ON MyTag.id = TrackMyTag.tag_id "
            "JOIN MyTagCategory ON MyTagCategory.id = MyTag.category_id "
            "WHERE TrackMyTag.track_id = :track "
            "ORDER BY MyTagCategory.position, MyTag.position, MyTag.id"));
    query.bindValue(QStringLiteral(":track"), trackId.toVariant());
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return names;
    }
    while (query.next()) {
        names.append(query.value(0).toString());
    }
    return names;
}

QString MyTagDao::trackComment(const TrackId& trackId) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT comment FROM library WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), trackId.toVariant());
    if (!query.exec() || !query.next()) {
        return QString();
    }
    return query.value(0).toString();
}

bool MyTagDao::setTrackComment(const TrackId& trackId, const QString& comment) {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "UPDATE library SET comment = :comment WHERE id = :id"));
    query.bindValue(QStringLiteral(":comment"), comment);
    query.bindValue(QStringLiteral(":id"), trackId.toVariant());
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    return query.numRowsAffected() > 0;
}

QList<TrackId> MyTagDao::trackIdsWithTags() const {
    QList<TrackId> ids;
    QSqlQuery query(m_database);
    if (!query.exec(QStringLiteral(
                "SELECT DISTINCT track_id FROM TrackMyTag ORDER BY track_id"))) {
        LOG_FAILED_QUERY(query);
        return ids;
    }
    while (query.next()) {
        ids.append(TrackId(query.value(0)));
    }
    return ids;
}

QSet<int> MyTagDao::commonTagIds(const QList<TrackId>& trackIds) const {
    QSet<int> ids;
    if (trackIds.isEmpty()) {
        return ids;
    }
    QStringList placeholders;
    for (int i = 0; i < trackIds.size(); ++i) {
        placeholders.append(QStringLiteral("?"));
    }
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT tag_id FROM TrackMyTag WHERE track_id IN (%1) "
            "GROUP BY tag_id HAVING COUNT(DISTINCT track_id) = ?")
                          .arg(placeholders.join(QLatin1Char(','))));
    for (const TrackId& trackId : trackIds) {
        query.addBindValue(trackId.toVariant());
    }
    query.addBindValue(trackIds.size());
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return ids;
    }
    while (query.next()) {
        ids.insert(query.value(0).toInt());
    }
    return ids;
}

bool MyTagDao::setTagOnTracks(const QList<TrackId>& trackIds,
        int tagId,
        bool on) {
    if (trackIds.isEmpty()) {
        return true;
    }
    ScopedTransaction transaction(m_database);
    QSqlQuery query(m_database);
    query.prepare(on
                    ? QStringLiteral(
                              "INSERT OR IGNORE INTO TrackMyTag (track_id, tag_id) "
                              "VALUES (:track, :tag)")
                    : QStringLiteral(
                              "DELETE FROM TrackMyTag "
                              "WHERE track_id = :track AND tag_id = :tag"));
    for (const TrackId& trackId : trackIds) {
        query.bindValue(QStringLiteral(":track"), trackId.toVariant());
        query.bindValue(QStringLiteral(":tag"), tagId);
        if (!query.exec()) {
            LOG_FAILED_QUERY(query);
            return false;
        }
    }
    transaction.commit();
    return true;
}
