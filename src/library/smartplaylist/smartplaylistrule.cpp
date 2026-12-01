#include "library/smartplaylist/smartplaylistrule.h"

#include <QXmlStreamReader>

namespace {

QString attribute(const QXmlStreamAttributes& attributes, const QString& name) {
    return attributes.value(name).toString();
}

} // namespace

SmartPlaylistRule SmartPlaylistRule::parse(const QString& xml, bool* ok) {
    SmartPlaylistRule rule;
    if (ok) {
        *ok = false;
    }
    if (xml.trimmed().isEmpty()) {
        return rule;
    }

    QXmlStreamReader reader(xml);
    bool sawRoot = false;
    while (!reader.atEnd()) {
        reader.readNext();
        if (!reader.isStartElement()) {
            continue;
        }
        if (reader.name() == QLatin1String("NODE")) {
            if (!sawRoot) {
                sawRoot = true;
                rule.logic = attribute(reader.attributes(),
                                     QStringLiteral("LogicalOperator")) ==
                                QLatin1String("2")
                        ? Logic::Any
                        : Logic::All;
            }
            continue;
        }
        if (!sawRoot || reader.name() != QLatin1String("CONDITION")) {
            continue;
        }
        SmartPlaylistCondition condition;
        const QXmlStreamAttributes attributes = reader.attributes();
        condition.property = attribute(attributes, QStringLiteral("PropertyName"));
        condition.op = attribute(attributes, QStringLiteral("Operator"));
        condition.unit = attribute(attributes, QStringLiteral("ValueUnit"));
        condition.left = attribute(attributes, QStringLiteral("ValueLeft"));
        condition.right = attribute(attributes, QStringLiteral("ValueRight"));
        if (!condition.property.isEmpty() && !condition.op.isEmpty()) {
            rule.conditions.append(condition);
        }
    }

    if (!reader.hasError() && sawRoot) {
        if (ok) {
            *ok = true;
        }
    }
    return rule;
}

QString SmartPlaylistRule::escapeAttribute(const QString& text) {
    QString escaped;
    escaped.reserve(text.size());
    for (const QChar ch : text) {
        switch (ch.unicode()) {
        case '&':
            escaped += QStringLiteral("&amp;");
            break;
        case '<':
            escaped += QStringLiteral("&lt;");
            break;
        case '>':
            escaped += QStringLiteral("&gt;");
            break;
        case '"':
            escaped += QStringLiteral("&quot;");
            break;
        default:
            escaped += ch;
            break;
        }
    }
    return escaped;
}

QString SmartPlaylistRule::toXml(qint64 playlistId) const {
    const QString logic = this->logic == Logic::Any
            ? QStringLiteral("2")
            : QStringLiteral("1");
    QString xml = QStringLiteral(
            "<NODE Id=\"%1\" LogicalOperator=\"%2\" AutomaticUpdate=\"0\"")
                          .arg(QString::number(playlistId), logic);
    if (conditions.isEmpty()) {
        xml += QStringLiteral("/>");
        return xml;
    }
    xml += QLatin1Char('>');
    for (const SmartPlaylistCondition& condition : conditions) {
        xml += QStringLiteral(
                "<CONDITION PropertyName=\"%1\" Operator=\"%2\" "
                "ValueUnit=\"%3\" ValueLeft=\"%4\" ValueRight=\"%5\"/>")
                       .arg(escapeAttribute(condition.property),
                               escapeAttribute(condition.op),
                               escapeAttribute(condition.unit),
                               escapeAttribute(condition.left),
                               escapeAttribute(condition.right));
    }
    xml += QStringLiteral("</NODE>");
    return xml;
}
