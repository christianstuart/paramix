#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QString>
#include <QStringList>
#include <QVariantList>

namespace mixxx {
namespace qml {

/// QML access to rekordbox-style My Tags.
class QmlMyTagProxy : public QObject {
    Q_OBJECT
    QML_NAMED_ELEMENT(MyTags)
    QML_SINGLETON

    /// "Add My Tag to the Comments".
    Q_PROPERTY(bool writeComments READ writeComments WRITE setWriteComments NOTIFY
                    writeCommentsChanged)

  public:
    explicit QmlMyTagProxy(QObject* pParent = nullptr);
    ~QmlMyTagProxy() override = default;

    static QmlMyTagProxy* create(QQmlEngine* pQmlEngine, QJSEngine* pJsEngine);

    /// `[{ id, name, tags: [{ id, name }] }]`, in panel order.
    Q_INVOKABLE QVariantList categories() const;
    /// The ids of the tags every named track carries.
    Q_INVOKABLE QVariantList commonTags(const QStringList& trackIds) const;

    Q_INVOKABLE bool setTag(const QStringList& trackIds, int tagId, bool on);
    /// Adds "My Comment" or the next free "My Comment (n)".
    Q_INVOKABLE int createTag(int categoryId);
    Q_INVOKABLE bool renameTag(int tagId,
            const QString& name,
            const QStringList& trackIds = QStringList());
    Q_INVOKABLE bool deleteTag(int tagId,
            const QStringList& trackIds = QStringList());

    bool writeComments() const;
    void setWriteComments(bool on);

  signals:
    void changed();
    void writeCommentsChanged();
};

} // namespace qml
} // namespace mixxx
