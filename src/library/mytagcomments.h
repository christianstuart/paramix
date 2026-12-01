#pragma once

#include <QString>
#include <QStringList>

/// The rekordbox comment block used by "Add My Tag to the Comments":
/// `comment /* Tag / Tag */`.
namespace mixxx::mytagcomments {

QString withoutBlock(const QString& comment);
QString refreshed(const QString& comment, const QStringList& names);
QString written(const QString& comment, const QStringList& names);
QString erased(const QString& comment);

} // namespace mixxx::mytagcomments
