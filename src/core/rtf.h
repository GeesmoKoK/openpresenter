#pragma once
#include <QByteArray>
#include <QString>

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
constexpr int PsFontName = 0x100001; // QTextFormat::UserProperty + 1
// A paint device with 72 dpi so that point sizes equal slide units.
void setSlideMetrics(QTextDocument *doc);
}
