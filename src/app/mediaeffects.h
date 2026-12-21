#pragma once
#include <QVariantList>
#include "effects.pb.h"

// Media effects (SPEC §4.18). A cue's stack is drawn by src/shaders/mediafx.frag (first 8 enabled effects).
// QML form: {id, name, enabled, amount (0..1), color}. `mode` is the shader's switch value.
namespace mediafx {

using Effects = google::protobuf::RepeatedPtrField<rv::data::Effect>;

QVariantList types();                              // [{id, name, mode, amount (default), hasColor}]
QVariantList toList(const Effects &e);             // unknown effects are listed with mode 0 (kept, not drawn)
void fromList(const QVariantList &l, Effects *out);

} // namespace mediafx
