#include "track/rekordboxtrackmetadata.h"

namespace mixxx {

bool RekordboxTrackMetadata::compareEq(
        const RekordboxTrackMetadata& other) const {
    return m_discNumber == other.m_discNumber &&
            m_fileCreated == other.m_fileCreated &&
            m_hotcueAutoload == other.m_hotcueAutoload &&
            m_label == other.m_label &&
            m_lyricist == other.m_lyricist &&
            m_message == other.m_message &&
            m_mixName == other.m_mixName &&
            m_originalArtist == other.m_originalArtist &&
            m_publish == other.m_publish &&
            m_releaseDate == other.m_releaseDate &&
            m_remixer == other.m_remixer;
}

QDebug operator<<(QDebug dbg, const RekordboxTrackMetadata& arg) {
    dbg = arg.dbgDiscNumber(dbg);
    dbg = arg.dbgFileCreated(dbg);
    dbg = arg.dbgHotcueAutoload(dbg);
    dbg = arg.dbgLabel(dbg);
    dbg = arg.dbgLyricist(dbg);
    dbg = arg.dbgMessage(dbg);
    dbg = arg.dbgMixName(dbg);
    dbg = arg.dbgOriginalArtist(dbg);
    dbg = arg.dbgPublish(dbg);
    dbg = arg.dbgReleaseDate(dbg);
    dbg = arg.dbgRemixer(dbg);
    return dbg;
}

} // namespace mixxx
