#pragma once
// BAGGI DRUMS - nucleo DSP: STFT, HPSS (Fitzgerald 2010) y estimador de true-peak.
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_dsp/juce_dsp.h>
#include <algorithm>
#include <array>
#include <cmath>
#include <complex>
#include <vector>

namespace baggi
{
using cpx = std::complex<float>;

constexpr int kOrder = 11;
constexpr int kN     = 1 << kOrder;   // 2048
constexpr int kHop   = kN / 4;        // 75 % overlap -> suma de Hann^2 = 1.5
constexpr int kBins  = kN / 2 + 1;

//==============================================================================
class Stft
{
public:
    Stft() : fft (kOrder), win ((size_t) kN), buf ((size_t) kN)
    {
        for (int i = 0; i < kN; ++i)
            win[(size_t) i] = 0.5f - 0.5f * std::cos (juce::MathConstants<float>::twoPi * (float) i / (float) kN);

        // Calibra la escala que aplique el backend de FFT a la inversa (JUCE normaliza, pero no lo asumimos).
        std::vector<cpx> a ((size_t) kN), b ((size_t) kN), c ((size_t) kN);
        a[0] = 1.0f;
        fft.perform (a.data(), b.data(), false);
        fft.perform (b.data(), c.data(), true);
        invGain = 1.0f / std::real (c[0]);
    }

    // Frame centrado en `centre`; fuera de [0,n) se rellena con ceros.
    void forward (const float* x, int n, int centre, std::vector<cpx>& out)
    {
        for (int i = 0; i < kN; ++i)
        {
            const int idx = centre - kN / 2 + i;
            buf[(size_t) i] = (idx >= 0 && idx < n) ? cpx (x[idx] * win[(size_t) i], 0.0f) : cpx();
        }
        out.resize ((size_t) kN);
        fft.perform (buf.data(), out.data(), false);
    }

    // Overlap-add con ventana de sintesis; la normalizacion (1/1.5) va incluida.
    void inverseAdd (const std::vector<cpx>& in, int centre, float* y, int n)
    {
        fft.perform (in.data(), buf.data(), true);
        for (int i = 0; i < kN; ++i)
        {
            const int idx = centre - kN / 2 + i;
            if (idx >= 0 && idx < n)
                y[idx] += std::real (buf[(size_t) i]) * invGain * win[(size_t) i] / 1.5f;
        }
    }

private:
    juce::dsp::FFT fft;
    std::vector<float> win;
    std::vector<cpx> buf;
    float invGain = 1.0f;
};

//==============================================================================
inline float medianOf (std::vector<float>& v, int count)
{
    auto mid = v.begin() + count / 2;
    std::nth_element (v.begin(), mid, v.begin() + count);
    return *mid;
}

// HPSS por filtros de mediana: H = mediana en el tiempo (tonal), P = mediana en frecuencia (percusivo).
inline void hpss (const std::vector<float>& mag, int nF, std::vector<float>& H, std::vector<float>& P,
                  int timeKernel, int freqKernel)
{
    H.assign (mag.size(), 0.0f);
    P.assign (mag.size(), 0.0f);
    std::vector<float> tmp ((size_t) std::max (timeKernel, freqKernel));
    const int ht = timeKernel / 2, hf = freqKernel / 2;

    for (int f = 0; f < nF; ++f)
    {
        const size_t base = (size_t) f * (size_t) kBins;
        for (int k = 0; k < kBins; ++k)
        {
            int c = 0;
            for (int j = std::max (0, f - ht); j <= std::min (nF - 1, f + ht); ++j)
                tmp[(size_t) c++] = mag[(size_t) j * (size_t) kBins + (size_t) k];
            H[base + (size_t) k] = medianOf (tmp, c);

            c = 0;
            for (int j = std::max (0, k - hf); j <= std::min (kBins - 1, k + hf); ++j)
                tmp[(size_t) c++] = mag[base + (size_t) j];
            P[base + (size_t) k] = medianOf (tmp, c);
        }
    }
}

// Mascara de Wiener (potencia 2). margin < 1 favorece lo percusivo.
inline float percMask (float p, float h, float margin = 1.0f)
{
    const float p2 = p * p, hh = h * margin, h2 = hh * hh;
    return p2 / (p2 + h2 + 1e-12f);
}

// Parte percusiva de uno o varios canales con UNA sola mascara (calculada sobre el mid) -> imagen estereo intacta.
// depth 0 = sin cambios, 1 = percusivo puro.
inline std::vector<std::vector<float>> percussivePart (Stft& st, const std::vector<const float*>& ch, int n, float depth)
{
    const int pad = kN, total = n + 2 * pad, nF = total / kHop + 1, nc = (int) ch.size();
    std::vector<std::vector<float>> xp ((size_t) nc, std::vector<float> ((size_t) total, 0.0f));
    std::vector<std::vector<float>> y  ((size_t) nc, std::vector<float> ((size_t) total, 0.0f));
    std::vector<float> mid ((size_t) total, 0.0f);

    for (int c = 0; c < nc; ++c)
        for (int i = 0; i < n; ++i)
        {
            xp[(size_t) c][(size_t) (pad + i)] = ch[(size_t) c][i];
            mid[(size_t) (pad + i)] += ch[(size_t) c][i] / (float) nc;
        }

    std::vector<std::vector<std::vector<cpx>>> spec ((size_t) nc, std::vector<std::vector<cpx>> ((size_t) nF));
    std::vector<float> mag ((size_t) nF * (size_t) kBins), H, P;
    std::vector<cpx> tmp;

    for (int f = 0; f < nF; ++f)
    {
        st.forward (mid.data(), total, f * kHop, tmp);
        for (int k = 0; k < kBins; ++k) mag[(size_t) f * (size_t) kBins + (size_t) k] = std::abs (tmp[(size_t) k]);
        for (int c = 0; c < nc; ++c) st.forward (xp[(size_t) c].data(), total, f * kHop, spec[(size_t) c][(size_t) f]);
    }

    hpss (mag, nF, H, P, 9, 31);

    for (int f = 0; f < nF; ++f)
        for (int k = 0; k < kBins; ++k)
        {
            const size_t i = (size_t) f * (size_t) kBins + (size_t) k;
            const float m = 1.0f - depth * (1.0f - percMask (P[i], H[i], 0.5f));
            for (int c = 0; c < nc; ++c)
            {
                auto& s = spec[(size_t) c][(size_t) f];
                s[(size_t) k] *= m;
                if (k > 0 && k < kN / 2) s[(size_t) (kN - k)] *= m;   // mantiene simetria hermitica
            }
        }

    std::vector<std::vector<float>> out ((size_t) nc);
    for (int c = 0; c < nc; ++c)
    {
        for (int f = 0; f < nF; ++f) st.inverseAdd (spec[(size_t) c][(size_t) f], f * kHop, y[(size_t) c].data(), total);
        out[(size_t) c].assign (y[(size_t) c].begin() + pad, y[(size_t) c].begin() + pad + n);
    }
    return out;
}

//==============================================================================
// True-peak (sobremuestreo 4x, sinc de 48 taps con ventana Hann) estilo ITU-R BS.1770.
inline float truePeak (const juce::AudioBuffer<float>& b)
{
    static const auto taps = []
    {
        std::array<std::array<float, 48>, 3> t {};
        for (int p = 1; p <= 3; ++p)
            for (int j = -23; j <= 24; ++j)
            {
                const double x = (double) j - p / 4.0;
                const double sinc = std::abs (x) < 1e-9 ? 1.0 : std::sin (juce::MathConstants<double>::pi * x) / (juce::MathConstants<double>::pi * x);
                const double w = std::abs (x) < 24.0 ? 0.5 + 0.5 * std::cos (juce::MathConstants<double>::pi * x / 24.0) : 0.0;
                t[(size_t) (p - 1)][(size_t) (j + 23)] = (float) (sinc * w);
            }
        return t;
    }();

    float peak = 0.0f;
    const int n = b.getNumSamples();
    for (int ch = 0; ch < b.getNumChannels(); ++ch)
    {
        const float* x = b.getReadPointer (ch);
        for (int i = 0; i < n; ++i)
        {
            peak = std::max (peak, std::abs (x[i]));
            for (int p = 0; p < 3; ++p)
            {
                double acc = 0.0;
                for (int j = -23; j <= 24; ++j)
                {
                    const int idx = i + j;
                    if (idx >= 0 && idx < n) acc += (double) x[idx] * taps[(size_t) p][(size_t) (j + 23)];
                }
                peak = std::max (peak, (float) std::abs (acc));
            }
        }
    }
    return peak;
}

} // namespace baggi
