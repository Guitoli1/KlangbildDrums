#pragma once

#include <algorithm>
#include <cmath>
#include <complex>
#include <vector>

// Klangbild Samt: findet Resonanzen, die aus dem Klang herausstechen, und senkt nur diese ab – nur so lange sie auftreten
namespace samt
{
constexpr double pi = 3.14159265358979323846;

class Fft
{
public:
    void prepare (int order)
    {
        n = 1 << order; tw.resize ((size_t) n / 2); rev.resize ((size_t) n);
        for (int i = 0; i < n / 2; ++i) tw[(size_t) i] = std::polar (1.0f, (float) (-2.0 * pi * i / n));
        for (int i = 0; i < n; ++i) { int r = 0; for (int b = 0; b < order; ++b) if (i & (1 << b)) r |= 1 << (order - 1 - b); rev[(size_t) i] = r; }
    }
    void run (std::complex<float>* x) const
    {
        for (int i = 0; i < n; ++i) if (rev[(size_t) i] > i) std::swap (x[i], x[rev[(size_t) i]]);
        for (int len = 2; len <= n; len <<= 1)
        {
            const int half = len / 2, step = n / len;
            for (int i = 0; i < n; i += len)
                for (int k = 0; k < half; ++k)
                {
                    const auto w = tw[(size_t) (k * step)]; const auto a = x[i + k], q = x[i + k + half];
                    const std::complex<float> b (q.real() * w.real() - q.imag() * w.imag(), q.real() * w.imag() + q.imag() * w.real());
                    x[i + k] = a + b; x[i + k + half] = a - b;
                }
        }
    }
    int n = 0;
private:
    std::vector<std::complex<float>> tw; std::vector<int> rev;
};

struct Settings
{
    float amount = 0.5f;      // 0…1
    float sharp = 0.5f;       // 0 = breite Absenkungen, 1 = schmale Kerben
    float lo = 1000, hi = 12000;
    float maxDb = 12;
    float speed = 0.5f;       // 0 = träge, 1 = schnell
};

class Smoother
{
public:
    static constexpr int displayPoints = 200;
    static double displayHz (int i) { return 60.0 * std::pow (18000.0 / 60.0, (double) i / (displayPoints - 1)); }

    void prepare (double sampleRate)
    {
        sr = sampleRate;
        const int order = sr > 130000 ? 13 : (sr > 65000 ? 12 : 11);
        fft.prepare (order); n = fft.n; hop = n / 4; half = n / 2;
        win.resize ((size_t) n);
        for (int i = 0; i < n; ++i) win[(size_t) i] = (float) std::sqrt (0.5 - 0.5 * std::cos (2.0 * pi * i / n));
        for (int c = 0; c < 2; ++c) { in[c].assign ((size_t) n, 0.0f); ola[c].assign ((size_t) n, 0.0f); }
        work.assign ((size_t) n, {});
        for (auto* v : { &db, &peak, &fine, &red, &want }) v->assign ((size_t) half + 1, 0.0f);
        sum.assign ((size_t) half + 2, 0.0);
        pos = 0; count = 0; frames = 0;
        for (auto& v : shownIn) v = -120; for (auto& v : shownRed) v = 0;
    }
    int latency() const { return n; }

    // l/r: hinein trocken, heraus bearbeitet (um latency() verzögert); dryL/dryR: trocken, gleich verzögert
    void process (float& l, float& r, float& dryL, float& dryR, const Settings& s)
    {
        dryL = in[0][(size_t) pos]; dryR = in[1][(size_t) pos];
        in[0][(size_t) pos] = l; in[1][(size_t) pos] = r;
        l = ola[0][(size_t) pos]; r = ola[1][(size_t) pos];
        ola[0][(size_t) pos] = ola[1][(size_t) pos] = 0;
        if (++pos >= n) pos = 0;
        if (++count >= hop) { count = 0; frame (s); }
    }

    float shownIn[displayPoints] {}, shownRed[displayPoints] {};
    float maxReduction = 0;

private:
    // Mittelwert eines Verlaufs über ± Oktavbruchteil (Präfixsummen)
    void smoothInto (const std::vector<float>& src, std::vector<float>& dst, double octaves)
    {
        sum[0] = 0; for (int k = 0; k <= half; ++k) sum[(size_t) k + 1] = sum[(size_t) k] + src[(size_t) k];
        const double f = std::pow (2.0, octaves);
        for (int k = 0; k <= half; ++k)
        {
            const int a = std::max (0, (int) std::floor (k / f)), b = std::min (half, (int) std::ceil (k * f));
            dst[(size_t) k] = (float) ((sum[(size_t) b + 1] - sum[(size_t) a]) / (b - a + 1));
        }
    }

    void frame (const Settings& s)
    {
        int j = pos;
        for (int i = 0; i < n; ++i)
        {
            work[(size_t) i] = { in[0][(size_t) j] * win[(size_t) i], in[1][(size_t) j] * win[(size_t) i] };
            if (++j >= n) j = 0;
        }
        fft.run (work.data());

        // Pegel beider Kanäle zusammen, damit das Stereobild stehen bleibt
        const float ref = 8.0f / ((float) n * (float) n);
        for (int k = 0; k <= half; ++k)
        {
            const float p = 0.25f * (std::norm (work[(size_t) k]) + std::norm (work[(size_t) ((n - k) & (n - 1))])) * ref;
            db[(size_t) k] = 10.0f * std::log10 (p + 1.0e-13f);
        }
        // Hüllkurve über die Obertöne legen: so zählt nicht jeder Oberton als Resonanz,
        // sondern nur, was aus der Reihe seiner Nachbarn herausragt
        const double hz = sr / n;
        for (int k = 0; k <= half; ++k)
        {
            const int w = std::max (1, (int) std::lround (std::min (200.0, 0.14 * k * hz) / hz * (1.15 - 0.55 * s.sharp)));
            float m = -200; for (int q = std::max (0, k - w); q <= std::min (half, k + w); ++q) m = std::max (m, db[(size_t) q]);
            peak[(size_t) k] = m;
        }
        smoothInto (peak, fine, 0.16 - 0.11 * s.sharp);
        smoothInto (peak, want, 0.75);                  // Umgebung: was hier „normal“ wäre

        const float thr = 5.5f - 4.0f * s.amount, ratio = 1.35f * std::min (1.0f, s.amount * 1.35f);
        const double hopT = hop / sr;
        const float atk = (float) (1.0 - std::exp (-hopT / (0.060 * std::pow (0.10, s.speed))));
        const float rel = (float) (1.0 - std::exp (-hopT / (0.350 * std::pow (0.12, s.speed))));
        maxReduction = 0;
        for (int k = 0; k <= half; ++k)
        {
            const double f = std::max (1.0, k * hz);
            const float edge = (float) (std::clamp (std::log2 (f / s.lo) * 3.0 + 0.5, 0.0, 1.0) * std::clamp (std::log2 (s.hi / f) * 3.0 + 0.5, 0.0, 1.0));
            float w = 0;
            if (edge > 0 && fine[(size_t) k] > -88.0f)
            {
                const float over = std::max (0.0f, fine[(size_t) k] - want[(size_t) k] - thr) * ratio;
                w = edge * s.maxDb * (float) std::tanh (over / s.maxDb);
            }
            auto& rd = red[(size_t) k];
            rd += (w - rd) * (w > rd ? atk : rel);
            maxReduction = std::max (maxReduction, rd);
        }
        for (int k = 0; k <= half; ++k)
        {
            const float g = std::pow (10.0f, -0.05f * red[(size_t) k]);
            work[(size_t) k] *= g;
            if (k > 0 && k < half) work[(size_t) (n - k)] *= g;
        }
        for (auto& c : work) c = std::conj (c);
        fft.run (work.data());
        const float sc = 1.0f / (2.0f * (float) n);
        j = pos;
        for (int i = 0; i < n; ++i)
        {
            const float g = sc * win[(size_t) i];
            ola[0][(size_t) j] += g * work[(size_t) i].real();
            ola[1][(size_t) j] -= g * work[(size_t) i].imag();
            if (++j >= n) j = 0;
        }
        for (int i = 0; i < displayPoints; ++i)
        {
            const int k = std::min (half, (int) std::lround (displayHz (i) / hz));
            shownIn[i] = fine[(size_t) k]; shownRed[i] = red[(size_t) k];
        }
        ++frames;
    }

    Fft fft; double sr = 48000; int n = 2048, hop = 512, half = 1024, pos = 0, count = 0, frames = 0;
    std::vector<float> win, in[2], ola[2], db, peak, fine, red, want; std::vector<double> sum; std::vector<std::complex<float>> work;
};
} // namespace samt
