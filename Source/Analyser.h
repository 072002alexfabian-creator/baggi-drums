#pragma once
// BAGGI DRUMS - analisis de cancion completa:
//   tempo + fase de rejilla, tonalidad (Krumhansl-Schmuckler), deteccion de golpes (flujo espectral percusivo),
//   clasificacion kick/snare/clap/hat/perc, seleccion del mejor golpe y "clonado" por promedio recortado
//   de golpes alineados (la musica de fondo no es coherente entre golpes y se cancela).
#include "Dsp.h"
#include <atomic>
#include <functional>
#include <memory>

namespace baggi
{
enum Cls { Kick = 0, Snare, Clap, Hat, Perc, NumCls };

inline const char* clsName (int c)  { static const char* n[] { "KICK", "SNARE", "CLAP", "HAT", "PERC" }; return n[c]; }
inline int    clsNote (int c)       { static const int n[]    { 36, 38, 39, 42, 37 };                      return n[c]; }
inline double clsSeconds (int c)    { static const double t[] { 0.60, 0.45, 0.35, 0.30, 0.40 };           return t[c]; }
inline float  clsDepth (int c)      { static const float d[]  { 0.0f, 0.7f, 0.85f, 1.0f, 0.85f };         return d[c]; }
// El kick NO pasa por HPSS: su cola senoidal sostenida se confundiria con "tonal" y perderia cuerpo.

struct Hit
{
    int sample = 0, cls = Perc;
    float peak = 0, clean = 0, typ = 1, iso = 1;
    std::array<float, 8> f {};   // 5 bandas, log2(centroide/1k), planitud, decaimiento(s)
};

// Un golpe candidato: version cruda (tal cual esta en la mezcla) y version limpia (clon promediado + HPSS).
struct Shot
{
    juce::AudioBuffer<float> raw, clean;
    int sample = 0;
};

struct Session
{
    juce::String name, keyName = "--";
    double sr = 44100.0, bpm = 120.0, phase = 0.0;   // phase: segundos del primer pulso de la rejilla
    int keyRoot = 0;
    bool minor = false;
    std::vector<Hit> hits;
    std::array<std::vector<Shot>, NumCls> shots;   // mejores golpes por instrumento, ordenados de mejor a peor
    std::array<int, NumCls> used {}, total {};
};

inline juce::AudioBuffer<float> grab (const juce::AudioBuffer<float>& src, int start, int len)
{
    juce::AudioBuffer<float> out (src.getNumChannels(), len);
    out.clear();
    const int s0 = std::max (0, start), s1 = std::min (src.getNumSamples(), start + len);
    if (s1 > s0)
        for (int c = 0; c < src.getNumChannels(); ++c)
            out.copyFrom (c, s0 - start, src, c, s0, s1 - s0);
    return out;
}

//==============================================================================
class Analyser
{
public:
    struct Settings { float sensitivity = 1.0f; int averageHits = 4; };
    using Progress = std::function<void (float, const juce::String&)>;

    // Gancho opcional: aqui se puede enchufar un separador de stems (p.ej. Demucs htdemucs "drums" via ONNX Runtime).
    // Si se asigna, el resultado reemplaza a la cancion antes del analisis y la calidad sube mucho.
    std::function<juce::AudioBuffer<float> (const juce::AudioBuffer<float>&, double)> stemSeparator;

    std::shared_ptr<Session> run (const juce::AudioBuffer<float>& songIn, double sr, const juce::String& name,
                                  Settings cfg, const Progress& prog, const std::atomic<bool>& cancel)
    {
        auto s = std::make_shared<Session>();
        s->sr = sr;
        s->name = name;

        const int n = songIn.getNumSamples();
        std::vector<float> mono ((size_t) n);
        for (int i = 0; i < n; ++i) mono[(size_t) i] = 0.5f * (songIn.getSample (0, i) + songIn.getSample (1, i));

        // 1) ritmo + armonia en una sola pasada (por bloques: memoria constante)
        std::vector<float> flux;
        std::array<double, 12> chroma {};
        globalPass (mono, sr, flux, chroma, prog, cancel);
        if (cancel) return nullptr;
        estimateKey (chroma, *s);

        // 2) tempo
        prog (0.27f, "Calculando tempo");
        const double fps = sr / kHop;
        double phaseFlux = 0.0;
        estimateTempo (flux, fps, s->bpm, phaseFlux);

        // 3) golpes
        std::vector<Hit> hits;
        for (int f : pickOnsets (flux, cfg.sensitivity))
        {
            Hit h;
            h.sample = refineOnset (mono, f * kHop);
            hits.push_back (h);
        }
        std::sort (hits.begin(), hits.end(), [] (const Hit& a, const Hit& b) { return a.sample < b.sample; });
        {
            std::vector<Hit> uniq;
            for (auto& h : hits)
                if (uniq.empty() || h.sample - uniq.back().sample > (int) (0.02 * sr)) uniq.push_back (h);
            hits.swap (uniq);
        }

        // 4) describir + clasificar
        for (size_t i = 0; i < hits.size(); ++i)
        {
            if (cancel) return nullptr;
            describe (mono, sr, hits[i]);
            const int next = i + 1 < hits.size() ? hits[i + 1].sample : n;
            hits[i].iso = juce::jlimit (0.15f, 1.0f, (float) (next - hits[i].sample) / (float) (0.5 * clsSeconds (hits[i].cls) * sr));
            prog (0.30f + 0.50f * (float) i / (float) hits.size(), "Clasificando golpes (" + juce::String ((int) i) + "/" + juce::String ((int) hits.size()) + ")");
        }
        typicality (hits);

        // 5) elegir y clonar
        for (int c = 0; c < NumCls; ++c)
        {
            if (cancel) return nullptr;
            prog (0.82f + 0.03f * (float) c, juce::String ("Clonando ") + clsName (c));

            std::vector<const Hit*> cand;
            for (auto& h : hits) if (h.cls == c) cand.push_back (&h);
            s->total[(size_t) c] = (int) cand.size();
            if (cand.empty()) continue;

            std::vector<float> pk;
            for (auto* h : cand) pk.push_back (h->peak);
            const float med = medianOf (pk, (int) pk.size());

            std::vector<const Hit*> good;
            for (auto* h : cand) if (h->peak >= 0.4f * med) good.push_back (h);
            if (good.empty()) continue;

            std::sort (good.begin(), good.end(), [] (const Hit* a, const Hit* b)
                       { return a->clean * a->iso * a->typ > b->clean * b->iso * b->typ; });
            if ((int) good.size() > cfg.averageHits) good.resize ((size_t) cfg.averageHits);

            for (size_t i = 0; i < good.size(); ++i)
            {
                // el golpe i es la referencia; los demas se alinean a el y se promedian
                std::vector<const Hit*> order { good[i] };
                for (size_t j = 0; j < good.size(); ++j) if (j != i) order.push_back (good[j]);

                Shot sh;
                sh.sample = good[i]->sample;
                sh.raw    = grab (songIn, good[i]->sample - 256, 256 + (int) (clsSeconds (c) * sr));
                sh.clean  = cloneAverage (songIn, order, sr, c);

                if (clsDepth (c) > 0.0f)
                {
                    auto p = percussivePart (stft, { sh.clean.getReadPointer (0), sh.clean.getReadPointer (1) }, sh.clean.getNumSamples(), clsDepth (c));
                    for (int ch = 0; ch < 2; ++ch)
                        std::copy (p[(size_t) ch].begin(), p[(size_t) ch].end(), sh.clean.getWritePointer (ch));
                }
                s->shots[(size_t) c].push_back (std::move (sh));
            }
            s->used[(size_t) c] = (int) good.size();
        }

        // 6) afinar la fase de rejilla con los golpes reales (el flujo espectral tiene un sesgo de unos ms)
        refinePhase (hits, sr, s->bpm, phaseFlux, s->phase);
        s->hits = std::move (hits);
        prog (1.0f, "Listo");
        return s;
    }

private:
    Stft stft;
    juce::dsp::FFT fft12 { 12 };

    //--------------------------------------------------------------------------
    void globalPass (const std::vector<float>& x, double sr, std::vector<float>& flux,
                     std::array<double, 12>& chroma, const Progress& prog, const std::atomic<bool>& cancel)
    {
        const int n = (int) x.size();
        const int total = n / kHop + 1;
        const int chunk = (int) (16.0 * sr / kHop), ctx = (int) (1.0 * sr / kHop) + 9;
        flux.assign ((size_t) total, 0.0f);
        chroma.fill (0.0);
        std::vector<cpx> spec;

        const int kLo = (int) std::floor (130.0 * kN / sr), kHi = std::min (kBins - 2, (int) std::ceil (3000.0 * kN / sr));

        for (int s = 0; s < total; s += chunk)
        {
            if (cancel) return;
            const int e = std::min (total, s + chunk), a = std::max (0, s - ctx), b = std::min (total, e + ctx), nf = b - a;
            std::vector<float> mag ((size_t) nf * (size_t) kBins), H, P;
            for (int f = 0; f < nf; ++f)
            {
                stft.forward (x.data(), n, (a + f) * kHop, spec);
                for (int k = 0; k < kBins; ++k) mag[(size_t) f * (size_t) kBins + (size_t) k] = std::abs (spec[(size_t) k]);
            }
            hpss (mag, nf, H, P, 17, 17);

            auto at = [&] (int f, int k) { return (size_t) f * (size_t) kBins + (size_t) k; };

            for (int f = s; f < e; ++f)
            {
                const int lf = f - a;
                if (f > 0)
                {
                    double sum = 0.0;
                    for (int k = 1; k < kBins; ++k)
                    {
                        const float cur  = mag[at (lf, k)]     * percMask (P[at (lf, k)],     H[at (lf, k)]);
                        const float prev = mag[at (lf - 1, k)] * percMask (P[at (lf - 1, k)], H[at (lf - 1, k)]);
                        const float d = std::log1p (100.0f * cur) - std::log1p (100.0f * prev);
                        if (d > 0.0f) sum += d;
                    }
                    flux[(size_t) f] = (float) sum;
                }
                // croma: picos espectrales de la parte ARMONICA, frecuencia por interpolacion parabolica
                for (int k = kLo; k <= kHi; ++k)
                {
                    auto hm = [&] (int kk) { return mag[at (lf, kk)] * (1.0f - percMask (P[at (lf, kk)], H[at (lf, kk)])); };
                    const float m0 = hm (k - 1), m1 = hm (k), m2 = hm (k + 1);
                    if (m1 > m0 && m1 >= m2 && m1 > 1e-4f)
                    {
                        const float den = m0 - 2.0f * m1 + m2;
                        const float delta = std::abs (den) > 1e-12f ? 0.5f * (m0 - m2) / den : 0.0f;
                        const double freq = ((double) k + delta) * sr / kN;
                        const int midi = (int) std::lround (69.0 + 12.0 * std::log2 (freq / 440.0));
                        chroma[(size_t) (((midi % 12) + 12) % 12)] += m1;
                    }
                }
            }
            prog (0.02f + 0.23f * (float) e / (float) total, "Analizando ritmo y armonia");
        }
    }

    //--------------------------------------------------------------------------
    static void estimateKey (const std::array<double, 12>& ch, Session& s)
    {
        static const double maj[12] { 6.35, 2.23, 3.48, 2.33, 4.38, 4.09, 2.52, 5.19, 2.39, 3.66, 2.29, 2.88 };
        static const double min[12] { 6.33, 2.68, 3.52, 5.38, 2.60, 3.53, 2.54, 4.75, 3.98, 2.69, 3.34, 3.17 };
        static const char* names[12] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };

        double best = -2.0;
        for (int mode = 0; mode < 2; ++mode)
            for (int r = 0; r < 12; ++r)
            {
                const double* p = mode == 0 ? maj : min;
                double mx = 0, mp = 0;
                for (int i = 0; i < 12; ++i) { mx += ch[(size_t) ((r + i) % 12)]; mp += p[i]; }
                mx /= 12; mp /= 12;
                double sxy = 0, sxx = 0, syy = 0;
                for (int i = 0; i < 12; ++i)
                {
                    const double dx = ch[(size_t) ((r + i) % 12)] - mx, dy = p[i] - mp;
                    sxy += dx * dy; sxx += dx * dx; syy += dy * dy;
                }
                const double c = sxy / std::sqrt (sxx * syy + 1e-12);
                if (c > best) { best = c; s.keyRoot = r; s.minor = (mode == 1); }
            }
        s.keyName = juce::String (names[s.keyRoot]) + (s.minor ? " minor" : " mayor");
    }

    //--------------------------------------------------------------------------
    static std::vector<int> pickOnsets (const std::vector<float>& flux, float sens)
    {
        const int n = (int) flux.size();
        std::vector<int> out;
        if (n < 8) return out;
        std::vector<double> c1 ((size_t) n + 1, 0.0), c2 ((size_t) n + 1, 0.0);
        for (int i = 0; i < n; ++i) { c1[(size_t) i + 1] = c1[(size_t) i] + flux[(size_t) i]; c2[(size_t) i + 1] = c2[(size_t) i] + (double) flux[(size_t) i] * flux[(size_t) i]; }
        const float gmax = *std::max_element (flux.begin(), flux.end());
        const int w = 43;

        for (int i = 2; i < n - 2; ++i)
        {
            const float v = flux[(size_t) i];
            if (v < flux[(size_t) i - 1] || v < flux[(size_t) i + 1] || v <= flux[(size_t) i - 2] || v < flux[(size_t) i + 2]) continue;
            const int lo = std::max (0, i - w), hi = std::min (n, i + w + 1);
            const double cnt = hi - lo, mean = (c1[(size_t) hi] - c1[(size_t) lo]) / cnt;
            const double var = std::max (0.0, (c2[(size_t) hi] - c2[(size_t) lo]) / cnt - mean * mean);
            if (v > mean + (1.1 / (double) sens) * std::sqrt (var) && v > 0.06f * gmax)
            {
                if (out.empty() || i - out.back() >= 3) out.push_back (i);
                else if (v > flux[(size_t) out.back()]) out.back() = i;
            }
        }
        return out;
    }

    // Ajusta el onset al inicio real del transitorio (primer cruce del 12 % de la envolvente local).
    static int refineOnset (const std::vector<float>& x, int centre)
    {
        const int n = (int) x.size(), a = std::max (0, centre - 768), b = std::min (n, centre + 1792);
        if (b - a < 128) return centre;
        std::vector<float> e ((size_t) (b - a), 0.0f);
        double run = 0.0;
        for (int i = 0; i < b - a; ++i)
        {
            run += std::abs (x[(size_t) (a + i)]);
            if (i >= 32) run -= std::abs (x[(size_t) (a + i - 32)]);
            e[(size_t) i] = (float) (run / 32.0);
        }
        int p = (int) (std::max_element (e.begin(), e.end()) - e.begin());
        const float thr = 0.12f * e[(size_t) p];
        int i = p;
        while (i > 0 && e[(size_t) i] > thr) --i;
        return a + i;
    }

    //--------------------------------------------------------------------------
    static void estimateTempo (const std::vector<float>& flux, double fps, double& bpm, double& phaseSec)
    {
        const int n = (int) flux.size();
        bpm = 120.0; phaseSec = 0.0;
        if (n < (int) (fps * 4.0)) return;

        std::vector<float> env ((size_t) n);
        {
            const int w = (int) (fps * 0.5);
            std::vector<double> cs ((size_t) n + 1, 0.0);
            for (int i = 0; i < n; ++i) cs[(size_t) i + 1] = cs[(size_t) i] + flux[(size_t) i];
            for (int i = 0; i < n; ++i)
            {
                const int lo = std::max (0, i - w), hi = std::min (n, i + w + 1);
                const double mean = (cs[(size_t) hi] - cs[(size_t) lo]) / (hi - lo);
                env[(size_t) i] = (float) std::max (0.0, flux[(size_t) i] - mean);
            }
        }

        const int lagMin = (int) std::floor (60.0 * fps / 215.0), lagMax = (int) std::ceil (60.0 * fps / 55.0);
        std::vector<double> ac ((size_t) (lagMax * 4 + 1), 0.0);
        for (int lag = lagMin; lag <= lagMax * 4 && lag < n; ++lag)
        {
            double sum = 0.0;
            for (int i = 0; i + lag < n; ++i) sum += (double) env[(size_t) i] * env[(size_t) (i + lag)];
            ac[(size_t) lag] = sum / (n - lag);
        }
        int bestLag = lagMin;
        double bestScore = -1.0;
        for (int lag = lagMin; lag <= lagMax; ++lag)
        {
            const double b = 60.0 * fps / lag;
            const double prior = std::exp (-0.5 * std::pow (std::log2 (b / 120.0) / 0.9, 2.0));
            const double sc = (ac[(size_t) lag] + 0.5 * ac[(size_t) (lag * 2)] + 0.25 * ac[(size_t) (lag * 4)]) * prior;
            if (sc > bestScore) { bestScore = sc; bestLag = lag; }
        }
        const double bpm0 = 60.0 * fps / bestLag;

        // busqueda fina (paso 0.02 BPM) de tempo + fase sobre un peine de pulsos y corcheas
        auto at = [&] (double t) { if (t < 0.0 || t >= n - 1) return 0.0f; const int i = (int) t; const float fr = (float) (t - i); return env[(size_t) i] * (1 - fr) + env[(size_t) i + 1] * fr; };
        double best = -1.0;
        for (double b = bpm0 * 0.97; b <= bpm0 * 1.03; b += 0.02)
        {
            const double per = 60.0 * fps / b;
            for (double ph = 0.0; ph < per; ph += 0.5)
            {
                double sc = 0.0;
                for (double t = ph; t < n - 1; t += per) sc += at (t) + 0.5 * at (t + per * 0.5);
                if (sc > best) { best = sc; bpm = b; phaseSec = ph / fps; }
            }
        }
    }

    static void refinePhase (const std::vector<Hit>& hits, double sr, double bpm, double phaseFlux, double& phaseOut)
    {
        const double per = 60.0 / bpm, q = per / 4.0;
        double re = 0.0, im = 0.0;
        for (auto& h : hits)
        {
            const double a = juce::MathConstants<double>::twoPi * (h.sample / sr) / q;
            re += std::cos (a); im += std::sin (a);
        }
        if (hits.empty()) { phaseOut = phaseFlux; return; }
        double p0 = std::atan2 (im, re) / juce::MathConstants<double>::twoPi * q;   // fase dentro de un 1/16
        p0 = std::fmod (p0 + q, q);
        double bestP = p0, bestD = 1e9;
        for (int k = 0; k < 4; ++k)
        {
            const double cand = p0 + k * q;
            const double d = std::abs (cand - std::fmod (phaseFlux, per));
            if (d < bestD) { bestD = d; bestP = cand; }
        }
        phaseOut = bestP;
    }

    //--------------------------------------------------------------------------
    void describe (const std::vector<float>& x, double sr, Hit& h)
    {
        const int n = (int) x.size(), pre = 4096, len = pre + (int) (0.5 * sr);
        std::vector<float> seg ((size_t) len, 0.0f);
        for (int i = 0; i < len; ++i) { const int idx = h.sample - pre + i; if (idx >= 0 && idx < n) seg[(size_t) i] = x[(size_t) idx]; }
        auto perc = percussivePart (stft, { seg.data() }, len, 1.0f)[0];

        double eo = 1e-12, ep = 0.0;
        const int w100 = (int) (0.1 * sr), w20 = (int) (0.02 * sr);
        float pk = 0.0f;
        for (int i = 0; i < w100; ++i)
        {
            const float o = seg[(size_t) (pre + i)], p = perc[(size_t) (pre + i)];
            eo += (double) o * o; ep += (double) p * p;
            if (i < w20) pk = std::max (pk, std::abs (o));
        }
        h.peak = pk;
        h.clean = (float) std::min (1.0, ep / eo);

        constexpr int N = 4096;
        std::vector<float> buf ((size_t) N * 2, 0.0f);
        for (int i = 0; i < N; ++i)
            buf[(size_t) i] = perc[(size_t) (pre - 64 + i)] * (0.5f + 0.5f * std::cos (juce::MathConstants<float>::pi * (float) i / (float) N));
        fft12.performFrequencyOnlyForwardTransform (buf.data());

        double tot = 1e-12, cen = 0.0, band[5] {}, logSum = 0.0, arith = 0.0;
        int cnt = 0;
        for (int k = 1; k < N / 2; ++k)
        {
            const double f = (double) k * sr / N, p = (double) buf[(size_t) k] * buf[(size_t) k];
            if (f < 30.0) continue;
            tot += p; cen += f * p;
            band[f < 150 ? 0 : f < 400 ? 1 : f < 2000 ? 2 : f < 6000 ? 3 : 4] += p;
            if (f >= 100.0) { logSum += std::log (p + 1e-12); arith += p; ++cnt; }
        }
        for (int b = 0; b < 5; ++b) h.f[(size_t) b] = (float) (band[b] / tot);
        h.f[5] = (float) std::log2 (std::max (1.0, cen / tot) / 1000.0);
        h.f[6] = (float) (std::exp (logSum / std::max (1, cnt)) / (arith / std::max (1, cnt) + 1e-12));

        // decaimiento: tiempo hasta caer 30 dB bajo el maximo de la envolvente RMS
        const int blk = 256, nb = (int) (0.5 * sr) / blk;
        std::vector<float> env ((size_t) nb);
        float ep2 = 1e-9f;
        for (int b = 0; b < nb; ++b)
        {
            double s = 0.0;
            for (int i = 0; i < blk; ++i) { const float v = perc[(size_t) (pre + b * blk + i)]; s += (double) v * v; }
            env[(size_t) b] = (float) std::sqrt (s / blk);
            ep2 = std::max (ep2, env[(size_t) b]);
        }
        int b = (int) (std::max_element (env.begin(), env.end()) - env.begin());
        while (b < nb && env[(size_t) b] > ep2 * 0.0316f) ++b;
        h.f[7] = (float) (b * blk / sr);

        h.cls = classify (h.f);
    }

    // Reglas de partida (espectrales). Son el punto de calibracion principal si se quiere afinar por genero.
    static int classify (const std::array<float, 8>& f)
    {
        const float low = f[0], body = f[1], mid = f[2], pres = f[3], air = f[4];
        const float cen = 1000.0f * std::exp2 (f[5]);
        if (low > 0.50f && cen < 600.0f)                             return Kick;
        if (pres + air > 0.70f && cen > 5000.0f)                     return Hat;
        if (low + body > 0.15f && cen > 1200.0f && cen < 6000.0f)    return Snare;
        if (low + body < 0.15f && mid > 0.40f && cen > 900.0f && cen < 4500.0f) return Clap;
        return Perc;
    }

    static void typicality (std::vector<Hit>& hits)
    {
        static const float floorSd[8] { 0.05f, 0.05f, 0.05f, 0.05f, 0.05f, 0.2f, 0.05f, 0.05f };
        for (int c = 0; c < NumCls; ++c)
        {
            std::vector<Hit*> v;
            for (auto& h : hits) if (h.cls == c) v.push_back (&h);
            if (v.size() < 3) { for (auto* h : v) h->typ = 1.0f; continue; }
            float mean[8] {}, sd[8] {};
            for (auto* h : v) for (int d = 0; d < 8; ++d) mean[d] += h->f[(size_t) d] / (float) v.size();
            for (auto* h : v) for (int d = 0; d < 8; ++d) sd[d] += std::pow (h->f[(size_t) d] - mean[d], 2.0f) / (float) v.size();
            for (auto* h : v)
            {
                float z2 = 0.0f;
                for (int d = 0; d < 8; ++d) z2 += std::pow ((h->f[(size_t) d] - mean[d]) / std::max (std::sqrt (sd[d]), floorSd[d]), 2.0f) / 8.0f;
                h->typ = std::exp (-0.5f * z2);
            }
        }
    }

    //--------------------------------------------------------------------------
    // Alinea (correlacion cruzada +-2 ms), iguala nivel (minimos cuadrados) y promedia recortado.
    static juce::AudioBuffer<float> cloneAverage (const juce::AudioBuffer<float>& song, const std::vector<const Hit*>& picks, double sr, int cls)
    {
        const int pre = 256, len = pre + (int) (clsSeconds (cls) * sr), maxLag = 96, win = (int) (0.03 * sr);
        auto ref = grab (song, picks[0]->sample - pre, len);
        std::vector<juce::AudioBuffer<float>> stack;
        stack.push_back (ref);

        auto monoAt = [] (const juce::AudioBuffer<float>& b, int i) { return 0.5f * (b.getSample (0, i) + b.getSample (1, i)); };

        for (size_t k = 1; k < picks.size(); ++k)
        {
            auto wide = grab (song, picks[k]->sample - pre - maxLag, len + 2 * maxLag);
            int bestLag = 0; double bestC = -1e30;
            for (int lag = -maxLag; lag <= maxLag; ++lag)
            {
                double c = 0.0;
                for (int i = pre; i < pre + win; ++i) c += (double) monoAt (ref, i) * monoAt (wide, i + maxLag + lag);
                if (c > bestC) { bestC = c; bestLag = lag; }
            }
            juce::AudioBuffer<float> x (2, len);
            for (int ch = 0; ch < 2; ++ch) x.copyFrom (ch, 0, wide, ch, maxLag + bestLag, len);

            double sxy = 0.0, sxx = 1e-12;
            for (int i = pre; i < pre + win; ++i) { const double r = monoAt (ref, i), v = monoAt (x, i); sxy += r * v; sxx += v * v; }
            x.applyGain ((float) juce::jlimit (0.25, 4.0, sxy / sxx));
            stack.push_back (std::move (x));
        }

        juce::AudioBuffer<float> out (2, len);
        const int K = (int) stack.size(), trim = K >= 3 ? std::max (1, K / 4) : 0;
        std::vector<float> v ((size_t) K);
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < len; ++i)
            {
                for (int k = 0; k < K; ++k) v[(size_t) k] = stack[(size_t) k].getSample (ch, i);
                std::sort (v.begin(), v.end());
                double acc = 0.0;
                for (int k = trim; k < K - trim; ++k) acc += v[(size_t) k];
                out.setSample (ch, i, (float) (acc / (K - 2 * trim)));
            }
        return out;
    }
};

} // namespace baggi
