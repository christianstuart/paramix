#include "library/dao/playlistfolderdao.h"

#include <QSqlQuery>
#include <QVariant>
#include <QtDebug>

#include "library/queryutil.h"

namespace {

QString parentClause(const QString& column, int parentId) {
    return parentId == kInvalidPlaylistId
            ? QStringLiteral("%1 IS NULL").arg(column)
            : QStringLiteral("%1 = %2").arg(column, QString::number(parentId));
}

bool readFolder(const QSqlQuery& query, PlaylistFolder* pFolder) {
    if (!query.isValid()) {
        return false;
    }
    pFolder->id = query.value(QStringLiteral("id")).toInt();
    pFolder->name = query.value(QStringLiteral("name")).toString();
    const QVariant parent = query.value(QStringLiteral("parent_id"));
    pFolder->parentId = parent.isNull() ? kInvalidPlaylistId : parent.toInt();
    pFolder->position = query.value(QStringLiteral("position")).toInt();
    pFolder->locked = query.value(QStringLiteral("locked")).toInt() != 0;
    return true;
}

} // namespace

int PlaylistFolderDao::createFolder(const QString& name, int parentId) {
    ScopedTransaction transaction(m_database);

    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "INSERT INTO PlaylistFolders "
            "(name, parent_id, position, locked, date_created, date_modified) "
            "VALUES (:name, :parent_id, :position, 0, "
            "CURRENT_TIMESTAMP, CURRENT_TIMESTAMP)"));
    query.bindValue(QStringLiteral(":name"), name);
    query.bindValue(QStringLiteral(":parent_id"),
            parentId == kInvalidPlaylistId ? QVariant() : QVariant(parentId));
    query.bindValue(QStringLiteral(":position"), nextPosition(parentId));
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return kInvalidPlaylistId;
    }
    const int id = query.lastInsertId().toInt();
    transaction.commit();
    return id;
}

bool PlaylistFolderDao::renameFolder(int folderId, const QString& name) {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "UPDATE PlaylistFolders "
            "SET name = :name, date_modified = CURRENT_TIMESTAMP "
            "WHERE id = :id"));
    query.bindValue(QStringLiteral(":name"), name);
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    return query.numRowsAffected() > 0;
}

bool PlaylistFolderDao::deleteFolder(int folderId) {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral("DELETE FROM PlaylistFolders WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    return query.numRowsAffected() > 0;
}

bool PlaylistFolderDao::setFolderParent(int folderId, int parentId) {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "UPDATE PlaylistFolders "
            "SET parent_id = :parent_id, position = :position, "
            "date_modified = CURRENT_TIMESTAMP "
            "WHERE id = :id"));
    query.bindValue(QStringLiteral(":parent_id"),
            parentId == kInvalidPlaylistId ? QVariant() : QVariant(parentId));
    query.bindValue(QStringLiteral(":position"), nextPosition(parentId));
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    return query.numRowsAffected() > 0;
}

bool PlaylistFolderDao::setFolderLocked(int folderId, bool locked) {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "UPDATE PlaylistFolders "
            "SET locked = :locked, date_modified = CURRENT_TIMESTAMP "
            "WHERE id = :id"));
    query.bindValue(QStringLiteral(":locked"), locked ? 1 : 0);
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    return query.numRowsAffected() > 0;
}

bool PlaylistFolderDao::isFolderLocked(int folderId) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT locked FROM PlaylistFolders WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    return query.next() && query.value(0).toInt() != 0;
}

bool PlaylistFolderDao::folderExists(int folderId) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT 1 FROM PlaylistFolders WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    return query.next();
}

QString PlaylistFolderDao::folderName(int folderId) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT name FROM PlaylistFolders WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return QString();
    }
    return query.next() ? query.value(0).toString() : QString();
}

int PlaylistFolderDao::folderParentId(int folderId) const {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT parent_id FROM PlaylistFolders WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return kInvalidPlaylistId;
    }
    if (!query.next()) {
        return kInvalidPlaylistId;
    }
    const QVariant parent = query.value(0);
    return parent.isNull() ? kInvalidPlaylistId : parent.toInt();
}

PlaylistFolder PlaylistFolderDao::folder(int folderId) const {
    PlaylistFolder result;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT id, name, parent_id, position, locked "
            "FROM PlaylistFolders WHERE id = :id"));
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return result;
    }
    if (query.next()) {
        readFolder(query, &result);
    }
    return result;
}

QList<PlaylistFolder> PlaylistFolderDao::foldersInParent(int parentId) const {
    QList<PlaylistFolder> folders;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT id, name, parent_id, position, locked "
            "FROM PlaylistFolders WHERE %1 "
            "ORDER BY position, id")
                          .arg(parentClause(QStringLiteral("parent_id"), parentId)));
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return folders;
    }
    while (query.next()) {
        PlaylistFolder folder;
        readFolder(query, &folder);
        folders.append(folder);
    }
    return folders;
}

QList<PlaylistFolder> PlaylistFolderDao::allFolders() const {
    QList<PlaylistFolder> folders;
    QSqlQuery query(m_database);
    if (!query.exec(QStringLiteral(
                "SELECT id, name, parent_id, position, locked "
                "FROM PlaylistFolders ORDER BY position, id"))) {
        LOG_FAILED_QUERY(query);
        return folders;
    }
    while (query.next()) {
        PlaylistFolder folder;
        readFolder(query, &folder);
        folders.append(folder);
    }
    return folders;
}

QList<int> PlaylistFolderDao::descendantFolderIds(int folderId) const {
    QList<int> ids;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "WITH RECURSIVE descendants(id) AS ("
            "  SELECT id FROM PlaylistFolders WHERE id = :id "
            "  UNION ALL "
            "  SELECT f.id FROM PlaylistFolders f "
            "    JOIN descendants d ON f.parent_id = d.id"
            ") SELECT id FROM descendants"));
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return ids;
    }
    while (query.next()) {
        ids.append(query.value(0).toInt());
    }
    return ids;
}

bool PlaylistFolderDao::isDescendant(int folderId, int ancestorId) const {
    if (folderId == ancestorId) {
        return true;
    }
    return descendantFolderIds(ancestorId).contains(folderId);
}

int PlaylistFolderDao::nextPosition(int parentId) const {
    int position = 0;
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "SELECT MAX(position) FROM PlaylistFolders WHERE %1")
                          .arg(parentClause(QStringLiteral("parent_id"), parentId)));
    if (query.exec() && query.next() && !query.value(0).isNull()) {
        position = qMax(position, query.value(0).toInt() + 1);
    } else if (query.lastError().isValid()) {
        LOG_FAILED_QUERY(query);
    }

    query.prepare(QStringLiteral(
            "SELECT MAX(position) FROM Playlists WHERE %1")
                          .arg(parentClause(QStringLiteral("folder_id"), parentId)));
    if (query.exec() && query.next() && !query.value(0).isNull()) {
        position = qMax(position, query.value(0).toInt() + 1);
    } else if (query.lastError().isValid()) {
        LOG_FAILED_QUERY(query);
    }
    return position;
}

bool PlaylistFolderDao::setFolderPosition(int folderId, int position) {
    QSqlQuery query(m_database);
    query.prepare(QStringLiteral(
            "UPDATE PlaylistFolders "
            "SET position = :position, date_modified = CURRENT_TIMESTAMP "
            "WHERE id = :id"));
    query.bindValue(QStringLiteral(":position"), position);
    query.bindValue(QStringLiteral(":id"), folderId);
    if (!query.exec()) {
        LOG_FAILED_QUERY(query);
        return false;
    }
    return query.numRowsAffected() > 0;
}
