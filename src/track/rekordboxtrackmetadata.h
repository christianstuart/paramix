#pragma once

#include <QDateTime>
#include <QDebug>
#include <QString>

#include "util/macros.h"

namespace mixxx {

/// Metadata that rekordbox stores in its own library and exports, but that the
/// original Mixxx track schema did not carry. It lives in the library database
/// first; exporting it to audio-file tags is opt-in and per-format.
class RekordboxTrackMetadata final {
    // Properties in alphabetical order
    MIXXX_DECL_PROPERTY(QString, discNumber, DiscNumber)
    MIXXX_DECL_PROPERTY(QDateTime, fileCreated, FileCreated)
    MIXXX_DECL_PROPERTY(bool, hotcueAutoload, HotcueAutoload)
    MIXXX_DECL_PROPERTY(QString, label, Label)
    MIXXX_DECL_PROPERTY(QString, lyricist, Lyricist)
    MIXXX_DECL_PROPERTY(QString, message, Message)
    MIXXX_DECL_PROPERTY(QString, mixName, MixName)
    MIXXX_DECL_PROPERTY(QString, originalArtist, OriginalArtist)
    MIXXX_DECL_PROPERTY(bool, publish, Publish)
    MIXXX_DECL_PROPERTY(QString, releaseDate, ReleaseDate)
    MIXXX_DECL_PROPERTY(QString, remixer, Remixer)

  public:
    RekordboxTrackMetadata()
            : m_hotcueAutoload(true),
              m_publish(false) {
    }
    RekordboxTrackMetadata(RekordboxTrackMetadata&&) = default;
    RekordboxTrackMetadata(const RekordboxTrackMetadata&) = default;
    /*non-virtual*/ ~RekordboxTrackMetadata() = default;

    RekordboxTrackMetadata& operator=(RekordboxTrackMetadata&&) = default;
    RekordboxTrackMetadata& operator=(const RekordboxTrackMetadata&) = default;

    bool compareEq(const RekordboxTrackMetadata& other) const;
};

inline bool operator==(const RekordboxTrackMetadata& lhs,
        const RekordboxTrackMetadata& rhs) {
    return lhs.compareEq(rhs);
}

inline bool operator!=(const RekordboxTrackMetadata& lhs,
        const RekordboxTrackMetadata& rhs) {
    return !(lhs == rhs);
}

QDebug operator<<(QDebug dbg, const RekordboxTrackMetadata& arg);

} // namespace mixxx
