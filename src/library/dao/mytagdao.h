#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

#include "library/dao/dao.h"
#include "track/trackid.h"

struct MyTagCategory {
    int id = -1;
    QString name;
    int position = 0;
};

struct MyTag {
    int id = -1;
    int categoryId = -1;
    QString name;
    int position = 0;
};

/// My Tags: rekordbox's user-defined tag categories and their tags.
class MyTagDao final : public DAO {
  public:
    static constexpr int kMaxTagsPerCategory = 50;

    QList<MyTagCategory> categories() const;
    QList<MyTag> tags(int categoryId) const;
    int categoryCount() const;
    int ensureDefaultCategory();

    /// Adds a tag at the end of the category. Returns -1 when the name exists
    /// or the category already holds the maximum.
    int createTag(int categoryId, const QString& name);
    /// Adds "My Comment" or the next free "My Comment (n)".
    int createCommentTag(int categoryId);
    bool renameTag(int tagId, const QString& name);
    bool deleteTag(int tagId);

    QString tagName(int tagId) const;
    int tagCategory(int tagId) const;

    QSet<int> trackTagIds(const TrackId& trackId) const;
    /// Tag names in panel order, for the comment block.
    QStringList tagNamesForTrack(const TrackId& trackId) const;
    QString trackComment(const TrackId& trackId) const;
    bool setTrackComment(const TrackId& trackId, const QString& comment);
    QList<TrackId> trackIdsWithTags() const;

    /// Tags every one of `trackIds` carries.
    QSet<int> commonTagIds(const QList<TrackId>& trackIds) const;
    bool setTagOnTracks(const QList<TrackId>& trackIds, int tagId, bool on);

  private:
    int nextTagPosition(int categoryId) const;
    QString uniqueCommentName(int categoryId) const;
};
