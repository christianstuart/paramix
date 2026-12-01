#include <gtest/gtest.h>

#include <QVariant>

#include "library/dao/mytagdao.h"
#include "test/librarytest.h"

class MyTagTest : public LibraryTest {};

TEST_F(MyTagTest, DefaultCategoryAndTagCrud) {
    MyTagDao& dao = internalCollection()->getMyTagDAO();
    const int category = dao.ensureDefaultCategory();
    ASSERT_GE(category, 0);

    const int tag = dao.createTag(category, QStringLiteral("Peak time"));
    ASSERT_GE(tag, 0);
    EXPECT_EQ(QStringLiteral("Peak time"), dao.tagName(tag));
    EXPECT_EQ(category, dao.tagCategory(tag));

    // A duplicate name in the same category is refused.
    EXPECT_EQ(-1, dao.createTag(category, QStringLiteral("Peak time")));

    ASSERT_TRUE(dao.renameTag(tag, QStringLiteral("Warm up")));
    EXPECT_EQ(QStringLiteral("Warm up"), dao.tagName(tag));
    ASSERT_TRUE(dao.deleteTag(tag));
    EXPECT_TRUE(dao.tagName(tag).isEmpty());
}

TEST_F(MyTagTest, CommentTagsGetUniqueNames) {
    MyTagDao& dao = internalCollection()->getMyTagDAO();
    const int category = dao.ensureDefaultCategory();
    const int first = dao.createCommentTag(category);
    const int second = dao.createCommentTag(category);
    ASSERT_GE(first, 0);
    ASSERT_GE(second, 0);
    EXPECT_EQ(QStringLiteral("My Comment"), dao.tagName(first));
    EXPECT_EQ(QStringLiteral("My Comment (2)"), dao.tagName(second));
}

TEST_F(MyTagTest, MembershipIntersectionAndToggle) {
    MyTagDao& dao = internalCollection()->getMyTagDAO();
    const int category = dao.ensureDefaultCategory();
    const int firstTag = dao.createTag(category, QStringLiteral("First"));
    const int secondTag = dao.createTag(category, QStringLiteral("Second"));
    ASSERT_GE(firstTag, 0);
    ASSERT_GE(secondTag, 0);

    const TrackId trackA(QVariant(1001));
    const TrackId trackB(QVariant(1002));
    const QList<TrackId> both{trackA, trackB};
    const QList<TrackId> onlyA{trackA};

    ASSERT_TRUE(dao.setTagOnTracks(both, firstTag, true));
    ASSERT_TRUE(dao.setTagOnTracks(onlyA, secondTag, true));

    const QSet<int> firstOnly{firstTag};
    const QSet<int> firstAndSecond{firstTag, secondTag};
    EXPECT_EQ(firstAndSecond, dao.trackTagIds(trackA));
    EXPECT_EQ(firstOnly, dao.commonTagIds(both));

    ASSERT_TRUE(dao.setTagOnTracks(onlyA, firstTag, false));
    EXPECT_TRUE(dao.trackTagIds(trackA).contains(secondTag));
    EXPECT_FALSE(dao.trackTagIds(trackA).contains(firstTag));
    EXPECT_TRUE(dao.commonTagIds(both).isEmpty());
}
