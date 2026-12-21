#pragma once
#include <QByteArray>
#include <QVariantList>

// MIDI output for Communication actions. ponytail: raw ALSA ports, Linux only; WinMM / CoreMIDI when those builds are tested.
namespace midi {
QVariantList devices();                                                 // [{uuid: port file, name}]
QByteArray note(bool on, int channel, int note, int velocity);          // channel 1-16
bool send(const QString &device, const QByteArray &bytes);              // by port file or name; false if it is not there
}
