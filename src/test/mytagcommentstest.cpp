#include <gtest/gtest.h>

#include "library/mytagcomments.h"

TEST(MyTagCommentsTest, AddsAndReplacesTheBlock) {
    using namespace mixxx::mytagcomments;
    const QStringList twoTags{QStringLiteral("Techno"), QStringLiteral("Dark")};
    const QStringList oneTag{QStringLiteral("New")};
    EXPECT_EQ(QStringLiteral("Visit bandcamp /* Techno / Dark */"),
            refreshed(QStringLiteral("Visit bandcamp"), twoTags));
    EXPECT_EQ(QStringLiteral("Keep this /* New */"),
            refreshed(QStringLiteral("Keep this /* Old / Tags */"), oneTag));
    EXPECT_EQ(QStringLiteral("Keep this"),
            refreshed(QStringLiteral("Keep this /* Old */"), QStringList()));
}

TEST(MyTagCommentsTest, BulkWriteRespectsTheLengthLimit) {
    using namespace mixxx::mytagcomments;
    const QString longComment(249, QLatin1Char('z'));
    EXPECT_EQ(longComment,
            written(longComment, {QStringLiteral("A")}));

    const QString edge(248, QLatin1Char('z'));
    EXPECT_EQ(edge + QStringLiteral(" /* A */"),
            written(edge, {QStringLiteral("A")}));
}

TEST(MyTagCommentsTest, EraseKeepsOnlyTheTextBeforeTheBlock) {
    using namespace mixxx::mytagcomments;
    EXPECT_EQ(QStringLiteral("Keep"),
            erased(QStringLiteral("Keep /* A / B */")));
    EXPECT_EQ(QStringLiteral("No block"),
            erased(QStringLiteral("No block")));
}
