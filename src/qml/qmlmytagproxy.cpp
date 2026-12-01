#include "qml/qmlmytagproxy.h"

#include <QVariantMap>
#include <algorithm>

#include "library/dao/mytagdao.h"
#include "library/library.h"
#include "library/mytagcomments.h"
#include "library/trackcollection.h"
#include "library/trackcollectionmanager.h"
#include "moc_qmlmytagproxy.cpp"
#include "preferences/usersettings.h"
#include "qml/qmlconfigproxy.h"
#include "qml/qmllibraryproxy.h"
#include "track/trackid.h"

namespace mixxx {
namespace qml {

namespace {

MyTagDao* myTagDao() {
    Library* pLibrary = QmlLibraryProxy::get();
    if (pLibrary == nullptr) {
        return nullptr;
    }
    return &pLibrary->trackCollectionManager()->internalCollection()->getMyTagDAO();
}

QList<TrackId> toTrackIds(const QStringList& trackIds) {
    QList<TrackId> result;
    for (const QString& id : trackIds) {
        bool ok = false;
        const int value = id.toInt(&ok);
        if (ok && value > 0) {
            result.append(TrackId(QVariant(value)));
        }
    }
    return result;
}

const ConfigKey kMyTagCommentsKey("[Library]", "my_tag_comments");

bool commentsEnabled() {
    const UserSettingsPointer pConfig = QmlConfigProxy::get();
    return pConfig && pConfig->getValue(kMyTagCommentsKey, false);
}

void refreshComments(MyTagDao* pDao, const QList<TrackId>& trackIds) {
    if (pDao == nullptr || !commentsEnabled()) {
        return;
    }
    for (const TrackId& trackId : trackIds) {
        const QStringList names = pDao->tagNamesForTrack(trackId);
        pDao->setTrackComment(trackId,
                mixxx::mytagcomments::refreshed(
                        pDao->trackComment(trackId), names));
    }
}

} // namespace

QmlMyTagProxy::QmlMyTagProxy(QObject* pParent)
        : QObject(pParent) {
}

QmlMyTagProxy* QmlMyTagProxy::create(QQmlEngine*, QJSEngine*) {
    return new QmlMyTagProxy();
}

QVariantList QmlMyTagProxy::categories() const {
    QVariantList result;
    MyTagDao* pDao = myTagDao();
    if (pDao == nullptr) {
        return result;
    }
    for (const MyTagCategory& category : pDao->categories()) {
        QVariantMap categoryMap;
        categoryMap.insert(QStringLiteral("id"), category.id);
        categoryMap.insert(QStringLiteral("name"), category.name);
        QVariantList tags;
        for (const MyTag& tag : pDao->tags(category.id)) {
            QVariantMap tagMap;
            tagMap.insert(QStringLiteral("id"), tag.id);
            tagMap.insert(QStringLiteral("name"), tag.name);
            tags.append(tagMap);
        }
        categoryMap.insert(QStringLiteral("tags"), tags);
        result.append(categoryMap);
    }
    return result;
}

QVariantList QmlMyTagProxy::commonTags(const QStringList& trackIds) const {
    QVariantList result;
    MyTagDao* pDao = myTagDao();
    if (pDao == nullptr) {
        return result;
    }
    QList<int> ids = pDao->commonTagIds(toTrackIds(trackIds)).values();
    std::sort(ids.begin(), ids.end());
    for (const int id : ids) {
        result.append(id);
    }
    return result;
}

bool QmlMyTagProxy::setTag(const QStringList& trackIds, int tagId, bool on) {
    MyTagDao* pDao = myTagDao();
    if (pDao == nullptr) {
        return false;
    }
    const QList<TrackId> ids = toTrackIds(trackIds);
    const bool ok = pDao->setTagOnTracks(ids, tagId, on);
    if (ok) {
        refreshComments(pDao, ids);
        emit changed();
    }
    return ok;
}

int QmlMyTagProxy::createTag(int categoryId) {
    MyTagDao* pDao = myTagDao();
    if (pDao == nullptr) {
        return -1;
    }
    const int id = pDao->createCommentTag(categoryId);
    if (id > 0) {
        emit changed();
    }
    return id;
}

bool QmlMyTagProxy::renameTag(int tagId,
        const QString& name,
        const QStringList& trackIds) {
    MyTagDao* pDao = myTagDao();
    if (pDao == nullptr) {
        return false;
    }
    const bool ok = pDao->renameTag(tagId, name);
    if (ok) {
        refreshComments(pDao, toTrackIds(trackIds));
        emit changed();
    }
    return ok;
}

bool QmlMyTagProxy::deleteTag(int tagId, const QStringList& trackIds) {
    MyTagDao* pDao = myTagDao();
    if (pDao == nullptr) {
        return false;
    }
    const QList<TrackId> ids = toTrackIds(trackIds);
    const bool ok = pDao->deleteTag(tagId);
    if (ok) {
        refreshComments(pDao, ids);
        emit changed();
    }
    return ok;
}

bool QmlMyTagProxy::writeComments() const {
    return commentsEnabled();
}

void QmlMyTagProxy::setWriteComments(bool on) {
    const UserSettingsPointer pConfig = QmlConfigProxy::get();
    if (!pConfig) {
        return;
    }
    pConfig->setValue(kMyTagCommentsKey, on);
    MyTagDao* pDao = myTagDao();
    if (pDao != nullptr) {
        for (const TrackId& trackId : pDao->trackIdsWithTags()) {
            const QString comment = pDao->trackComment(trackId);
            if (on) {
                pDao->setTrackComment(trackId,
                        mixxx::mytagcomments::written(comment,
                                pDao->tagNamesForTrack(trackId)));
            } else {
                pDao->setTrackComment(trackId,
                        mixxx::mytagcomments::erased(comment));
            }
        }
    }
    emit changed();
    emit writeCommentsChanged();
}

} // namespace qml
} // namespace mixxx
