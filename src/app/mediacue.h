#pragma once
#include <QVariantMap>
#include "action.pb.h"

// Media cue = an rv.data.Action holding a MediaType (media and audio bin items, slide media actions). The Media Inspector and
// the engine see it as a flat map; the protobuf stays the storage, so unknown fields survive (SPEC §3.6).
// Keys: uuid, name, file, url, missing, video, foreground, delay, naturalW, naturalH,
//   scaling (fit fill stretch custom), blur, align (0 centre, then clockwise from top left), flipH, flipV, rotation,
//   crop, cropL cropT cropR cropB (px of the natural size), boundsX boundsY boundsW boundsH customRotation (custom scaling, 1920x1080 units),
//   behavior (0 stop 1 loop 2 count 3 time), loopCount, loopTime, softLoop, softLoopDuration, retrigger (1 always 2 never 3 automatic),
//   end (0 stop 1 stop on black 2 stop on clear 3 fade to black 4 fade to clear), in, out, rate, volume,
//   fadeIn, fadeInDuration, fadeOut, fadeOutDuration, transition ({} = global media transition), effects ([{id, name, enabled, amount, color}]),
//   audio, sound (audio cues; sound = Sound Effect; of the keys above they have delay, behavior, loops, in, out, rate, volume and fades),
//   markers ([{uuid, time, name, color, actions (Actions::toMap)}], sorted by time)
namespace mediacue {

rv::data::Action plain(const QString &file, bool foreground = false);   // without the user's settings; for any thread
rv::data::Action make(const QString &file, bool foreground = false);
QVariantMap toMap(const rv::data::Action &a);
bool set(rv::data::Action *a, const QString &key, const QVariant &value); // false = unknown key or not applicable
void initAudio(rv::data::Action *a);   // the element of an audio cue, with its defaults if it has none yet
void setNaturalSize(rv::data::Action *a, double w, double h);

// Does triggering the cue that is already live start it again? (SPEC §3.6 Re-Trigger)
bool retriggers(const QVariantMap &cue);

} // namespace mediacue
