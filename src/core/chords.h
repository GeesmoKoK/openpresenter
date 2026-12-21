#pragma once
#include <QString>
#include "presentation.pb.h"

// Chord names: transposing and the notations of Graphics.Text.ChordPro. Keys are written "F#", "Bbm".
namespace chords {

QString keyName(const rv::data::Presentation::Music &m, bool user);         // "" when the document has none
bool setKey(rv::data::Presentation::Music *m, bool user, const QString &key); // "" clears
// `chord` is stored in key `original`; shown in `user`. Anything that is no chord name comes back unchanged.
QString display(const QString &chord, int notation, const QString &original, const QString &user);

} // namespace chords
