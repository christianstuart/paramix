#pragma once

#include <QIcon>
#include <QList>
#include <QString>
#include <QVariant>
#include <memory>

#include "util/assert.h"

class LibraryFeature;

class TreeItem final {
    struct PrivateRootTag {};

  public:
    static constexpr int kInvalidRow = -1;

    /// What a sidebar node represents. Most features use Generic; the
    /// playlist tree uses the typed kinds to tell a folder from a playlist
    /// without guessing from the node's payload.
    enum class NodeKind {
        Generic,
        Playlist,
        Folder,
        SmartPlaylist,
        HistoryGroup,
        TagList,
    };

    static QString kindName(NodeKind kind) {
        switch (kind) {
        case NodeKind::Playlist:
            return QStringLiteral("playlist");
        case NodeKind::Folder:
            return QStringLiteral("folder");
        case NodeKind::SmartPlaylist:
            return QStringLiteral("smartPlaylist");
        case NodeKind::HistoryGroup:
            return QStringLiteral("historyGroup");
        case NodeKind::TagList:
            return QStringLiteral("tagList");
        case NodeKind::Generic:
        default:
            return QStringLiteral("generic");
        }
    }

    static std::unique_ptr<TreeItem> newRoot(
            LibraryFeature* pFeature) {
        DEBUG_ASSERT(pFeature);
        return std::make_unique<TreeItem>(pFeature, PrivateRootTag{});
    }

    explicit TreeItem(
            QString label = QString(),
            QVariant data = QVariant())
            : TreeItem(nullptr, std::move(label), std::move(data)) {
    }
    // This constructor should actually be private. But that wouldn't
    // work for std::make_unique(). The private, nested tag essentially
    // makes this constructor unavailable for everyone else.
    TreeItem(
            LibraryFeature* pFeature,
            PrivateRootTag)
            : TreeItem(pFeature) {
    }

    ~TreeItem();


    /////////////////////////////////////////////////////////////////////////
    // Feature
    /////////////////////////////////////////////////////////////////////////

    LibraryFeature* feature() const {
        DEBUG_ASSERT(
                !m_pParent ||
                m_pParent->m_pFeature == m_pFeature);
        return m_pFeature;
    }


    /////////////////////////////////////////////////////////////////////////
    // Parent
    /////////////////////////////////////////////////////////////////////////

    TreeItem* parent() const {
        return m_pParent;
    }
    bool hasParent() const {
        return m_pParent != nullptr;
    }
    bool isRoot() const {
        return !hasParent();
    }
    // Returns the position of this object within its parent
    // or kInvalidRow if this is a root item without a parent.
    int parentRow() const;


    /////////////////////////////////////////////////////////////////////////
    // Children
    /////////////////////////////////////////////////////////////////////////

    bool hasChildren() const {
        return !m_children.empty();
    }
    int childRows() const {
        return m_children.size();
    }
    TreeItem* child(int row) const;
    const QList<TreeItem*>& children() const {
        return m_children;
    }

    TreeItem* appendChild(
            QString label,
            QVariant data = QVariant());

    // multiple child items
    // take ownership of children items
    void insertChildren(int row, std::vector<std::unique_ptr<TreeItem>>&& children);
    void removeChildren(int row, int count);
    void insertChild(int row, std::unique_ptr<TreeItem> pChild);
    /// Removes and returns a child, leaving it detached from the tree.
    std::unique_ptr<TreeItem> takeChild(int row);

    /////////////////////////////////////////////////////////////////////////
    // Payload
    /////////////////////////////////////////////////////////////////////////

    void setLabel(const QString& label) {
        m_label = label;
    }
    const QString& getLabel() const {
        return m_label;
    }

    void setData(const QVariant& data) {
        m_data = data;
    }
    const QVariant& getData() const {
        return m_data;
    }

    void setIcon(const QIcon& icon) {
        m_icon = icon;
    }
    const QIcon& getIcon() {
        return m_icon;
    }

    void setBold(bool bold) {
        m_bold = bold;
    }
    bool isBold() const {
        return m_bold;
    }

    void setKind(NodeKind kind) {
        m_kind = kind;
    }
    NodeKind kind() const {
        return m_kind;
    }
    bool isFolder() const {
        return m_kind == NodeKind::Folder;
    }
    QString kindName() const {
        return kindName(m_kind);
    }

  private:
    explicit TreeItem(
            LibraryFeature* pFeature,
            QString label = QString(),
            QVariant data = QVariant());

    void initFeatureRecursively(LibraryFeature* pFeature);

    // The library feature is inherited from the parent.
    // For all child items this is just a shortcut to the
    // library feature of the root item!
    LibraryFeature* m_pFeature;

    TreeItem* m_pParent;

    QList<TreeItem*> m_children; // owned child items

    QString m_label;
    QVariant m_data;
    QIcon m_icon;
    bool m_bold;
    NodeKind m_kind;
};
