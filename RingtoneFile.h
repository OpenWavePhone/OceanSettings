#pragma once

#include <QByteArray>
#include <QString>

/*
 * Turns an MP3, Ogg or M4A file into the 16-bit WAV that audiod plays.
 *
 * A ringtone can come from anywhere, so it is taken apart here, in the sandbox of the
 * Settings app. The sound service runs as root and only ever gets plain samples.
 */
namespace RingtoneFile {

inline constexpr int Rate = 48000;
inline constexpr int LongestSeconds = 60;

struct Result {
    QByteArray wav;
    double seconds = 0;
    bool shortened = false;
    QString error;
};

/* Reads from the descriptor and leaves it open. It has to be a regular file. */
Result read(int descriptor);

/* "My song (final).mp3" becomes "My song final": what audiod accepts as the name of a sound. */
QString nameFor(const QString &fileName);

}
