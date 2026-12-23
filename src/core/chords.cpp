#include "chords.h"
#include <QRegularExpression>

namespace chords {

// index = rv.data.MusicKeyScale.MusicKey
static const char *const kKeys[] = {"Ab", "A", "A#", "Bb", "B", "B#", "Cb", "C", "C#", "Db", "D", "D#", "Eb", "E", "E#", "Fb", "F", "F#", "Gb", "G", "G#"};
static const int kPitch[7] = {0, 2, 4, 5, 7, 9, 11};   // C D E F G A B; also the steps of a major scale

struct Note { int letter = -1, pitch = 0; };            // letter 0 = C

static Note note(QStringView s)
{
    Note n;
    if (s.isEmpty()) return n;
    n.letter = int(QStringLiteral("CDEFGAB").indexOf(s[0]));
    if (n.letter < 0) return n;
    n.pitch = kPitch[n.letter] + (s.size() > 1 ? s[1] == u'#' ? 1 : s[1] == u'b' ? -1 : 0 : 0);
    return n;
}

static int accidental(int pitch, int natural) { return (pitch - natural + 18) % 12 - 6; }  // -6..5
static QString sign(int a) { return QString(std::abs(a), a < 0 ? 'b' : '#'); }

QString keyName(const rv::data::Presentation::Music &m, bool user)
{
    if (user ? m.has_user() : m.has_original()) {
        const auto &k = user ? m.user() : m.original();
        const int i = k.music_key();
        if (i >= 0 && i < int(std::size(kKeys))) return QString(kKeys[i]) + (k.music_scale() == rv::data::MusicKeyScale::MUSIC_SCALE_MINOR ? "m" : "");
    }
    return QString::fromStdString(user ? m.user_music_key() : m.original_music_key());
}

bool setKey(rv::data::Presentation::Music *m, bool user, const QString &key)
{
    if (key.isEmpty()) {
        if (user) { m->clear_user(); m->clear_user_music_key(); } else { m->clear_original(); m->clear_original_music_key(); }
        return true;
    }
    const bool minor = key.endsWith('m');
    const QByteArray root = (minor ? key.chopped(1) : key).toLatin1();
    for (int i = 0; i < int(std::size(kKeys)); ++i)
        if (root == kKeys[i]) {
            auto *k = user ? m->mutable_user() : m->mutable_original();
            k->set_music_key(rv::data::MusicKeyScale::MusicKey(i));
            k->set_music_scale(minor ? rv::data::MusicKeyScale::MUSIC_SCALE_MINOR : rv::data::MusicKeyScale::MUSIC_SCALE_MAJOR);
            // the text form only where the document already uses it
            if (user && !m->user_music_key().empty()) m->set_user_music_key(key.toStdString());
            if (!user && !m->original_music_key().empty()) m->set_original_music_key(key.toStdString());
            return true;
        }
    return false;
}

QString display(const QString &chord, int notation, const QString &original, const QString &user)
{
    static const QRegularExpression re("^(\\(?)([A-G][#b]?)((?:[^/]|/(?![A-G]))*)(?:/([A-G][#b]?)(\\)?))?$");   // (D), C6/9, G/B
    const auto m = re.match(chord.trimmed());
    if (!m.hasMatch()) return chord;
    const Note from = note(original), to = note(user.isEmpty() ? original : user);
    const bool shift = from.letter >= 0 && to.letter >= 0 && (from.letter != to.letter || from.pitch != to.pitch);
    const QString tail = m.captured(3);
    const bool minor = tail.startsWith('m') && !tail.startsWith("maj");
    using C = rv::data::Graphics::Text::ChordPro;
    auto name = [&](const QString &s, bool root) -> QString {
        Note n = note(s);
        if ((notation == C::NOTATION_NUMBERS || notation == C::NOTATION_NUMERALS) && from.letter >= 0) {   // degrees do not change when transposing
            const int step = (n.letter - from.letter + 7) % 7;
            static const char *const roman[] = {"I", "II", "III", "IV", "V", "VI", "VII"};
            QString d = notation == C::NOTATION_NUMBERS ? QString::number(step + 1) : QString(roman[step]);
            if (root && minor) d = d.toLower();
            return sign(accidental(n.pitch - from.pitch, kPitch[step])) + d;
        }
        if (shift) {   // same distance in letters and in semitones keeps the spelling right for the new key
            n.letter = (n.letter + to.letter - from.letter + 7) % 7;
            n.pitch += to.pitch - from.pitch;
            if (std::abs(accidental(n.pitch, kPitch[n.letter])) > 1) {
                const int p = ((n.pitch % 12) + 12) % 12;
                n = note(QString(QStringList{"C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"}[p]));
            }
        }
        static const char *const solfa[] = {"Do", "Re", "Mi", "Fa", "Sol", "La", "Si"};
        const QString base = notation == C::NOTATION_DO_RE_MI ? QString(solfa[n.letter]) : QString(QChar("CDEFGAB"[n.letter]));
        return base + sign(accidental(n.pitch, kPitch[n.letter]));
    };
    const bool numeral = notation == C::NOTATION_NUMERALS && from.letter >= 0;
    return m.captured(1) + name(m.captured(2), true) + (numeral && minor ? tail.mid(1) : tail) + (m.captured(4).isEmpty() ? QString() : "/" + name(m.captured(4), false) + m.captured(5));
}

} // namespace chords
