#pragma once
#include "prodoc.h"
#include "template.pb.h"

// Theme files (rv.data.Template.Document). In memory a theme is a Presentation with one cue per theme slide,
// so the slide editor, thumbnails and undo work on it unchanged.
namespace theme {

bool isTheme(const QString &path);   // any file under a "Themes" folder
bool load(const QString &path, rv::data::Presentation &out);
bool save(const QString &path, const rv::data::Presentation &doc);

// Restyles a slide: geometry, styling and decoration come from the theme, the words stay. Text boxes are matched
// by name, then by order. Runs that stand out from their box (bold, italic, underline, colour) keep that.
void apply(const rv::data::Slide &theme, rv::data::Slide *slide);
// The words of one text (with chords and standout runs) in the look of another.
void restyle(rv::data::Graphics::Text *look, const rv::data::Graphics::Text &words);
// What a new slide takes over from its neighbour: text boxes and theme decoration, not its own pictures and shapes.
rv::data::Slide lookOf(const rv::data::Slide &slide);

} // namespace theme
