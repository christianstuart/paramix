#include <gtest/gtest.h>

#include <QVariantList>

#include "library/smartplaylist/smartplaylistrule.h"
#include "library/smartplaylist/smartplaylistservice.h"

namespace {

SmartPlaylistCondition condition(const QString& property,
        const QString& op,
        const QString& left = QString(),
        const QString& right = QString()) {
    SmartPlaylistCondition result;
    result.property = property;
    result.op = op;
    result.left = left;
    result.right = right;
    return result;
}

} // namespace

TEST(SmartPlaylistRuleTest, WritesRekordboxCompatibleXml) {
    SmartPlaylistRule rule;
    rule.logic = SmartPlaylistRule::Logic::Any;
    rule.conditions.append(condition(
            QStringLiteral("genre"), QStringLiteral("8"), QStringLiteral("House")));
    rule.conditions.append(condition(
            QStringLiteral("bpm"), QStringLiteral("5"), QStringLiteral("12000"),
            QStringLiteral("12650")));

    EXPECT_EQ(
            QStringLiteral("<NODE Id=\"42\" LogicalOperator=\"2\" "
                           "AutomaticUpdate=\"0\">"
                           "<CONDITION PropertyName=\"genre\" Operator=\"8\" "
                           "ValueUnit=\"\" ValueLeft=\"House\" ValueRight=\"\"/>"
                           "<CONDITION PropertyName=\"bpm\" Operator=\"5\" "
                           "ValueUnit=\"\" ValueLeft=\"12000\" ValueRight=\"12650\"/>"
                           "</NODE>"),
            rule.toXml(42));
}

TEST(SmartPlaylistRuleTest, ParsesXmlAndEscapesAttributes) {
    const QString xml = QStringLiteral(
            "<NODE Id=\"7\" LogicalOperator=\"1\" AutomaticUpdate=\"0\">"
            "<CONDITION PropertyName=\"artist\" Operator=\"1\" "
            "ValueUnit=\"\" ValueLeft=\"A &amp; B &quot;Live&quot;\" ValueRight=\"\"/>"
            "</NODE>");
    bool ok = false;
    const SmartPlaylistRule rule = SmartPlaylistRule::parse(xml, &ok);
    ASSERT_TRUE(ok);
    ASSERT_EQ(1, rule.conditions.size());
    EXPECT_EQ(QStringLiteral("artist"), rule.conditions.at(0).property);
    EXPECT_EQ(QStringLiteral("A & B \"Live\""), rule.conditions.at(0).left);
    EXPECT_EQ(SmartPlaylistRule::Logic::All, rule.logic);
}

TEST(SmartPlaylistRuleTest, RejectsMalformedDocuments) {
    bool ok = true;
    const SmartPlaylistRule rule = SmartPlaylistRule::parse(
            QStringLiteral("<NODE Id=\"1\"><CONDITION"), &ok);
    EXPECT_FALSE(ok);
    EXPECT_TRUE(rule.conditions.isEmpty());
}

TEST(SmartPlaylistServiceTest, BuildsTextNumericAndDatePredicates) {
    SmartPlaylistRule rule;
    rule.logic = SmartPlaylistRule::Logic::All;
    rule.conditions.append(condition(
            QStringLiteral("artist"), QStringLiteral("8"), QStringLiteral("House")));
    rule.conditions.append(condition(
            QStringLiteral("bpm"), QStringLiteral("5"), QStringLiteral("12000"),
            QStringLiteral("12650")));
    rule.conditions.append(condition(
            QStringLiteral("stockDate"), QStringLiteral("6"), QStringLiteral("30")));
    rule.conditions[2].unit = QStringLiteral("day");

    QVariantList values;
    const QString where = SmartPlaylistService::whereClause(rule, &values);
    EXPECT_TRUE(where.contains(QStringLiteral("INSTR")));
    EXPECT_TRUE(where.contains(QStringLiteral("library.bpm")));
    EXPECT_TRUE(where.contains(QStringLiteral("DATE('now'")));
    // Artist, the BPM range's two bounds, and the date modifier.
    EXPECT_EQ(4, values.size());
    EXPECT_EQ(QStringLiteral("House"), values.at(0).toString());
    EXPECT_DOUBLE_EQ(120.0, values.at(1).toDouble());
    EXPECT_DOUBLE_EQ(126.5, values.at(2).toDouble());
    EXPECT_EQ(QStringLiteral("-30 day"), values.at(3).toString());
}

TEST(SmartPlaylistServiceTest, UnsupportedPropertiesDoNotMatchEverything) {
    SmartPlaylistRule rule;
    rule.conditions.append(condition(
            QStringLiteral("unknownRekordboxProperty"),
            QStringLiteral("8"),
            QStringLiteral("Warp")));
    QVariantList values;
    EXPECT_EQ(QStringLiteral("(1=0)"),
            SmartPlaylistService::whereClause(rule, &values));
    EXPECT_TRUE(values.isEmpty());
}

TEST(SmartPlaylistServiceTest, RekordboxOnlyPropertiesMapToLibraryColumns) {
    const QList<QPair<QString, QString>> expected = {
            {QStringLiteral("label"), QStringLiteral("library.label")},
            {QStringLiteral("originalArtist"), QStringLiteral("library.original_artist")},
            {QStringLiteral("remixer"), QStringLiteral("library.remixer")},
            {QStringLiteral("lyricist"), QStringLiteral("library.lyricist")},
            {QStringLiteral("mixName"), QStringLiteral("library.mix_name")},
            {QStringLiteral("discNumber"), QStringLiteral("library.disc_number")},
            {QStringLiteral("releaseDate"), QStringLiteral("library.release_date")},
            {QStringLiteral("message"), QStringLiteral("library.message")},
    };
    for (const auto& pair : expected) {
        SmartPlaylistRule rule;
        rule.conditions.append(condition(
                pair.first, QStringLiteral("8"), QStringLiteral("value")));
        QVariantList values;
        const QString where = SmartPlaylistService::whereClause(rule, &values);
        EXPECT_NE(QStringLiteral("(1=0)"), where) << pair.first.toStdString();
        EXPECT_TRUE(where.contains(pair.second)) << where.toStdString();
        EXPECT_EQ(1, values.size());
    }
}
