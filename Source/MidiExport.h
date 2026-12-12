#pragma once
// BAGGI DRUMS - exporta el patron detectado a un .mid (960 PPQ, canal 10, mapa GM):
// Kick 36 (C1), Snare 38 (D1), Clap 39 (D#1), Hat 42 (F#1), Perc 37 (C#1).
#include "Analyser.h"
#include <set>

namespace baggi
{
inline bool writeMidi (const Session& s, double bpm, int stepsPerBeat, float strength, const juce::File& dst)
{
    if (s.hits.empty() || bpm < 20.0) return false;

    constexpr int ppq = 960;
    const double per = 60.0 / bpm;
    const double phase = std::fmod (s.phase, per);

    std::array<float, NumCls> maxPk {};
    for (auto& h : s.hits) maxPk[(size_t) h.cls] = std::max (maxPk[(size_t) h.cls], h.peak);
    const double b0 = std::floor ((s.hits.front().sample / s.sr - phase) / per);

    static const int sharpsMajor[12] { 0, -5, 2, -3, 4, -1, 6, 1, -4, 3, -2, 5 };
    const int sharps = sharpsMajor[s.minor ? (s.keyRoot + 3) % 12 : s.keyRoot];

    juce::MidiMessageSequence seq;
    auto add = [&] (juce::MidiMessage m, double tick) { m.setTimeStamp (tick); seq.addEvent (m); };

    add (juce::MidiMessage::textMetaEvent (3, "BAGGI DRUMS - " + s.name), 0);
    add (juce::MidiMessage::tempoMetaEvent ((int) std::round (60000000.0 / bpm)), 0);
    add (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    add (juce::MidiMessage::keySignatureMetaEvent (sharps, s.minor), 0);

    std::set<std::pair<int, int>> seen;
    const int len = std::max (30, ppq / stepsPerBeat - 2);

    for (auto& h : s.hits)
    {
        const double b  = (h.sample / s.sr - phase) / per;                 // posicion en pulsos
        const double q  = std::round (b * stepsPerBeat) / stepsPerBeat;    // rejilla
        const double bq = b + (double) strength * (q - b);                 // strength 0..1
        const int tick  = std::max (0, (int) std::round ((bq - b0) * ppq));
        const int note  = clsNote (h.cls);
        if (! seen.insert ({ tick, note }).second) continue;

        const float rel = maxPk[(size_t) h.cls] > 0.0f ? h.peak / maxPk[(size_t) h.cls] : 1.0f;
        const auto vel = (juce::uint8) juce::jlimit (35, 127, (int) std::round (40.0 + 87.0 * std::pow (rel, 0.7f)));
        add (juce::MidiMessage::noteOn (10, note, vel), tick);
        add (juce::MidiMessage::noteOff (10, note, (juce::uint8) 0), tick + len);
    }
    seq.updateMatchedPairs();

    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    mf.addTrack (seq);

    dst.deleteFile();
    if (auto os = dst.createOutputStream()) return mf.writeTo (*os);
    return false;
}

} // namespace baggi
