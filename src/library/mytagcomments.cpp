#include "library/mytagcomments.h"

namespace mixxx::mytagcomments {

namespace {

const QString kOpen = QStringLiteral(" /* ");
const QString kSeparator = QStringLiteral(" / ");
const QString kClose = QStringLiteral(" */");
constexpr int kEditLimit = 253;
constexpr int kBulkLimit = 248;

QString append(const QString& base, const QStringList& names) {
    QString out = base;
    for (const QString& name : names) {
        if (name.isEmpty()) {
            continue;
        }
        const QString joint = out.contains(kOpen) ? kSeparator : kOpen;
        const QString piece = joint + name;
        if (out.size() + piece.size() <= kEditLimit) {
            out += piece;
        }
    }
    if (out.contains(kOpen)) {
        out += kClose;
    }
    return out;
}

} // namespace

QString withoutBlock(const QString& comment) {
    const int at = comment.indexOf(kOpen);
    return at < 0 ? comment : comment.left(at);
}

QString refreshed(const QString& comment, const QStringList& names) {
    return append(withoutBlock(comment), names);
}

QString written(const QString& comment, const QStringList& names) {
    const QString base = withoutBlock(comment);
    if (base.size() > kBulkLimit) {
        return base;
    }
    return append(base, names);
}

QString erased(const QString& comment) {
    return withoutBlock(comment);
}

} // namespace mixxx::mytagcomments
