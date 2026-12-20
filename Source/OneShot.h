#pragma once
// BAGGI DRUMS - acabado del one-shot.
// Todo el proceso es lineal y en float/double: no hay no-linealidades (=> no se genera aliasing) ni remuestreo
// (se conserva la frecuencia de muestreo original). Se exporta WAV 32-bit float, sin cuantizacion ni dither.
#include "Analyser.h"

namespace baggi
{
// startMs: recorte extra del inicio. lengthMs: duracion forzada (0 = automatica por caida a -66 dB).
struct FinishSettings { float ceilingDb = -1.0f; float fadeMs = 25.0f; float startMs = 0.0f; float lengthMs = 0.0f; };

inline juce::AudioBuffer<float> finishOneShot (const juce::AudioBuffer<float>& in, double sr, int cls, FinishSettings fs)
{
    const int n = in.getNumSamples(), nch = in.getNumChannels();
    if (n < 64) return {};

    // 1) DC exacto (acumulado en double)
    std::vector<double> dc ((size_t) nch, 0.0);
    for (int c = 0; c < nch; ++c)
    {
        double a = 0.0;
        for (int i = 0; i < n; ++i) a += in.getSample (c, i);
        dc[(size_t) c] = a / n;
    }
    std::vector<float> ms ((size_t) n, 0.0f);
    float pk = 0.0f;
    for (int i = 0; i < n; ++i)
    {
        double v = 0.0;
        for (int c = 0; c < nch; ++c)
        {
            const float s = (float) (in.getSample (c, i) - dc[(size_t) c]);
            v += s; pk = std::max (pk, std::abs (s));
        }
        ms[(size_t) i] = (float) (v / nch);
    }
    if (pk <= 1e-9f) return {};

    // 2) inicio: primer muestra a -50 dB, 0.5 ms antes, y al cruce por cero mas cercano hacia atras
    int start = 0;
    for (int i = 0; i < n; ++i)
    {
        float m = 0.0f;
        for (int c = 0; c < nch; ++c) m = std::max (m, (float) std::abs (in.getSample (c, i) - dc[(size_t) c]));
        if (m > pk * 0.00316f) { start = i; break; }
    }
    start = std::max (0, start - (int) (0.0005 * sr));
    start = std::min (n - 64, start + (int) (fs.startMs * 0.001 * sr));
    for (int j = start; j > std::max (1, start - (int) (0.002 * sr)); --j)
        if (ms[(size_t) j - 1] * ms[(size_t) j] <= 0.0f) { start = j; break; }

    // 3) final: ultimo bloque de 64 muestras por encima de -66 dB, limitado por la duracion maxima de la clase
    int end = start;
    const float thr = pk * 0.0005f;
    for (int b = start; b + 64 <= n; b += 64)
    {
        double s = 0.0;
        for (int i = 0; i < 64; ++i) s += (double) ms[(size_t) (b + i)] * ms[(size_t) (b + i)];
        if (std::sqrt (s / 64.0) > thr) end = b + 64;
    }
    if (fs.lengthMs > 0.0f) end = std::min (n, start + (int) (fs.lengthMs * 0.001 * sr));
    else                    end = std::min ({ end, n, start + (int) (clsSeconds (cls) * sr) });
    const int len = end - start;
    if (len < 32) return {};

    // 4) copia + fades (coseno elevado)
    juce::AudioBuffer<float> out (nch, len);
    const int fi = std::min (24, len / 8), fo = std::min ((int) (fs.fadeMs * 0.001 * sr), len / 3);
    for (int c = 0; c < nch; ++c)
        for (int i = 0; i < len; ++i)
        {
            double v = in.getSample (c, start + i) - dc[(size_t) c];
            if (i < fi) v *= 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * (i + 0.5) / fi);
            if (fo > 0 && i >= len - fo)
            {
                const double t = (len - i - 0.5) / fo;
                v *= 0.5 - 0.5 * std::cos (juce::MathConstants<double>::pi * t);
            }
            out.setSample (c, i, (float) v);
        }

    // 5) normaliza por TRUE PEAK al techo elegido
    const float tp = truePeak (out);
    if (tp > 1e-9f) out.applyGain ((float) (std::pow (10.0, fs.ceilingDb / 20.0) / tp));
    return out;
}

inline bool writeWav (const juce::File& f, const juce::AudioBuffer<float>& b, double sr)
{
    if (b.getNumSamples() == 0) return false;
    f.deleteFile();
    std::unique_ptr<juce::FileOutputStream> os (f.createOutputStream());
    if (os == nullptr) return false;
    juce::WavAudioFormat fmt;
    // 32 bits en JUCE = WAV float IEEE
    std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.get(), sr, (unsigned) b.getNumChannels(), 32, {}, 0));
    if (w == nullptr) return false;
    os.release();   // el writer es dueño del stream
    return w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
}

} // namespace baggi
