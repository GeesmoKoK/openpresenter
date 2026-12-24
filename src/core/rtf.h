#pragma once
#include <QByteArray>
#include <QString>
#include "graphicsData.pb.h"

class QTextDocument;

// Cocoa/Win RTF as stored by ProPresenter in Graphics.Text.rtf_data.
// Font sizes map 1pt -> 1 slide unit (pixel in a 1920x1080 slide).
namespace rtf {
// Replaces doc contents with the parsed RTF. Original PostScript font names are kept
// in the char format (property PsFontName) so a round trip writes them back unchanged.
void toDocument(const QByteArray &rtf, QTextDocument *doc);
QString toPlainText(const QByteArray &rtf);
QByteArray fromDocument(const QTextDocument *doc);
// Replaces the text of an existing RTF keeping the style of its first run.
QByteArray replaceText(const QByteArray &rtf, const QString &text);
// Whole text of an element: the RTF plus the per-range attributes it can't carry (capitalization, chords).
void load(const rv::data::Graphics::Text &t, QTextDocument *doc);
void store(const QTextDocument *doc, rv::data::Graphics::Text *t);
// Changes only the characters that differ, so formats and chords of the rest stay where they are.
void setPlainText(rv::data::Graphics::Text *t, const QString &text);

// Format properties for what QTextFormat has no name for (QTextFormat::UserProperty + n).
enum Property {
    PsFontName = 0x100001,
    Caps,                       // char: Graphics.Text.Attributes.Capitalization
    UnderlineLook,              // char: style | pattern << 4 | by word << 8 (Graphics.Text.Attributes.Underline)
    StrikeLook,                 // char: same
    StrikeColor,                // char: QColor
    Chord, ChordId,             // char: chord name; the id tells two equal neighbours apart
    LineLead, LineMin, LineMax, // block: extra spacing / limits of the line height, slide units
    TabInterval,                // block: default tab stop distance
    ListMark,                   // block: marker text of a list paragraph
};
QStringList missingFonts(const rv::data::Graphics::Text &t);   // families it asks for that are not installed
// A paint device with 72 dpi so that point sizes equal slide units.
void setSlideMetrics(QTextDocument *doc);
}
