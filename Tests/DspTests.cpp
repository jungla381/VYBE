// Pruebas automatizadas del motor VYBE (sin JUCE).
#include "../Source/dsp/VybeEngine.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>
#include <string>
#include <vector>

using namespace vybe;

// Cuenta reservas de memoria para comprobar que process() no hace ninguna.
static long allocations = 0;
void* operator new (std::size_t n) { ++allocations; if (void* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new[] (std::size_t n) { return operator new (n); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete[] (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }
void operator delete[] (void* p, std::size_t) noexcept { std::free (p); }

static int failures = 0, checks = 0;
static void check (bool ok, const std::string& name, double value)
{
    ++checks;
    if (! ok) ++failures;
    std::printf ("[%s] %-62s %.3f\n", ok ? " OK " : "FALLO", name.c_str(), value);
}

// Voz sintética: tren de armónicos filtrado por tres formantes (vocal "a").
static std::vector<float> voice (double sr, double seconds, double (*f0) (double), float gain = 0.3f)
{
    std::vector<float> x ((size_t) (sr * seconds));
    double phase = 0.0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double f = f0 ((double) i / sr);
        phase += f / sr; phase -= std::floor (phase);
        double s = 0.0;
        if (f > 0.0)
            for (int h = 1; h * f < 4500.0; ++h)
            {
                const double hf = h * f;
                auto res = [hf] (double c, double bw) { return 1.0 / (1.0 + std::pow ((hf - c) / bw, 2.0)); };
                const double a = res (700, 130) + 0.5 * res (1220, 150) + 0.2 * res (2600, 200) + 0.02;
                s += a * std::sin (2.0 * kPi * h * phase) / std::sqrt ((double) h);
            }
        x[i] = gain * (float) s;
    }
    return x;
}

static std::vector<float> run (double sr, std::vector<float> x, const EngineParams& p,
                               Mode mode = Mode::natural, int block = 256, std::vector<float>* right = nullptr)
{
    VybeEngine e;
    e.prepare (sr, mode);
    for (size_t pos = 0; pos < x.size(); pos += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, x.size() - pos);
        e.process (x.data() + pos, right ? right->data() + pos : nullptr, n, p);
    }
    return x;
}

// Frecuencia media (Hz) de un tramo, medida con el detector sobre la salida.
static float measure (const std::vector<float>& x, double sr, double from, double to)
{
    PitchDetector d;
    d.prepare (sr, 40.0f, 2000.0f);
    std::vector<float> v;
    const size_t hop = (size_t) (sr * 0.01);
    for (size_t i = 0; i < x.size() && i < (size_t) (to * sr); ++i)
    {
        d.push (x[i]);
        if (i > (size_t) (from * sr) && i % hop == 0)
        {
            const auto est = d.analyse (0.8f);
            if (est.voiced()) v.push_back (est.hz);
        }
    }
    if (v.empty()) return 0.0f;
    std::sort (v.begin(), v.end());
    return v[v.size() / 2];
}
static double cents (double a, double b) { return a > 0 && b > 0 ? 1200.0 * std::log2 (a / b) : 1.0e9; }

static double gFreq = 220.0;
static double constantF (double) { return gFreq; }
static double offA (double) { return 220.0 * std::pow (2.0, 35.0 / 1200.0); }      // La3 +35 cents
static double steps (double t) { return (t < 0.7 ? 225.0 : t < 1.4 ? 250.0 : 326.0); }
static double gaps (double t) { return (t > 0.6 && t < 1.0) ? 0.0 : 233.0; }
static double vib (double t) { return 220.0 * std::pow (2.0, 0.5 * std::sin (2 * kPi * 5.5 * t) / 12.0); }

static EngineParams hard()
{
    EngineParams p;
    p.correction.retuneMs = 0.0f;
    return p;
}

int main()
{
    const double rates[] = { 44100, 48000, 88200, 96000, 192000 };

    std::puts ("== Fase 1: deteccion");
    for (double sr : rates)
    {
        double worst = 0.0;
        for (double f : { 82.4, 130.8, 220.0, 440.0, 880.0 })
        {
            gFreq = f;
            worst = std::max (worst, std::abs (cents (measure (voice (sr, 0.6, constantF), sr, 0.2, 0.6), f)));
        }
        check (worst < 5.0, "peor error de deteccion (cents) a " + std::to_string ((int) sr), worst);
    }
    {
        std::vector<float> noise (48000);
        std::srand (1);
        for (auto& v : noise) v = 0.2f * ((float) std::rand() / (float) RAND_MAX * 2.0f - 1.0f);
        check (measure (noise, 48000, 0.2, 1.0) == 0.0f, "ruido blanco no se detecta como nota", 0);
        check (measure (std::vector<float> (48000, 0.0f), 48000, 0.2, 1.0) == 0.0f, "silencio sin nota", 0);
    }

    std::puts ("== Fase 2: correccion");
    for (double sr : rates)
    {
        const auto y = run (sr, voice (sr, 1.2, offA), hard());
        const double err = cents (measure (y, sr, 0.4, 1.2), 220.0);
        check (std::abs (err) < 8.0, "La +35c -> La (cents) a " + std::to_string ((int) sr), err);
    }
    for (Mode m : { Mode::natural, Mode::creative, Mode::lowLatency })
    {
        const auto y = run (48000, voice (48000, 1.2, offA), hard(), m);
        const double err = cents (measure (y, 48000, 0.4, 1.2), 220.0);
        check (std::abs (err) < 8.0, "correccion en modo " + std::to_string ((int) m), err);
    }
    {
        auto p = hard();
        p.correction.scaleMask = ScaleEngine::maskFor (0, 0);   // Do mayor
        const auto y = run (48000, voice (48000, 2.1, steps), p);
        const double want[] = { 220.0, 246.94, 329.63 };
        for (int k = 0; k < 3; ++k)
        {
            const double err = cents (measure (y, 48000, 0.7 * k + 0.25, 0.7 * k + 0.65), want[k]);
            check (std::abs (err) < 10.0, "cambios de nota, nota " + std::to_string (k + 1), err);
        }
    }
    {
        auto p = hard();
        p.correction.midiMask = 1 << 0;     // solo Do
        const auto y = run (48000, voice (48000, 1.2, offA), p);
        const double err = cents (measure (y, 48000, 0.4, 1.2), 261.63);
        check (std::abs (err) < 12.0, "nota objetivo por MIDI (Do)", err);
    }
    for (int st : { -24, -12, -5, 7, 12, 24 })
    {
        gFreq = 220.0;
        auto p = hard(); p.correction.transpose = (float) st;
        const auto y = run (48000, voice (48000, 1.2, constantF), p);
        const double err = cents (measure (y, 48000, 0.4, 1.2), 220.0 * std::pow (2.0, st / 12.0));
        check (std::abs (err) < 15.0, "transposicion " + std::to_string (st) + " st (cents)", err);
    }
    {
        gFreq = 220.0;
        auto in = voice (48000, 1.0, constantF);
        EngineParams p; p.correction.amount = 0.0f; p.formant = 0.0f;
        const auto y = run (48000, in, p);
        const int lat = VybeEngine::latencyFor (48000, Mode::natural);
        double e = 0, s = 0;
        for (size_t i = 12000; i < in.size() - (size_t) lat; ++i)
        {
            e += std::pow (y[i + (size_t) lat] - in[i], 2.0);
            s += std::pow (in[i], 2.0);
        }
        const double snr = 10.0 * std::log10 (s / (e + 1e-20));
        check (snr > 30.0, "amount 0: salida = entrada retrasada la latencia (dB)", snr);
        p.mix = 0.0f;
        const auto z = run (48000, in, p);
        double m = 0; for (size_t i = 0; i < in.size() - (size_t) lat; ++i) m = std::max (m, (double) std::abs (z[i + (size_t) lat] - in[i]));
        check (m < 1e-6, "mix 0: copia exacta compensada en latencia", m);
    }
    {
        const auto in = voice (48000, 1.6, gaps);
        const auto y = run (48000, in, hard());
        const int lat = VybeEngine::latencyFor (48000, Mode::natural);
        double peak = 0, jump = 0, inJump = 0, silent = 0;
        for (size_t i = 1; i < y.size(); ++i)
        {
            peak = std::max (peak, (double) std::abs (y[i]));
            jump = std::max (jump, (double) std::abs (y[i] - y[i - 1]));
            inJump = std::max (inJump, (double) std::abs (in[i] - in[i - 1]));
            const double t = (double) (i - (size_t) std::min ((size_t) lat, i)) / 48000.0;
            if (t > 0.68 && t < 0.95) silent = std::max (silent, (double) std::abs (y[i]));
        }
        check (std::isfinite (peak) && peak < 1.0, "sin NaN ni saturacion (pico)", peak);
        check (jump < inJump * 1.6, "sin clics: salto maximo salida/entrada", jump / inJump);
        check (silent < 1e-4, "silencio se mantiene en silencio", silent);
    }
    {
        // Consonante/ruido: debe pasar sin alterar.
        std::vector<float> noise (48000);
        std::srand (7);
        for (auto& v : noise) v = 0.1f * ((float) std::rand() / (float) RAND_MAX * 2.0f - 1.0f);
        const auto y = run (48000, noise, hard());
        const int lat = VybeEngine::latencyFor (48000, Mode::natural);
        double e = 0, s = 0;
        for (size_t i = 12000; i + (size_t) lat < noise.size(); ++i)
        { e += std::pow (y[i + (size_t) lat] - noise[i], 2.0); s += std::pow (noise[i], 2.0); }
        const double snr = 10 * std::log10 (s / (e + 1e-20));
        check (snr > 40.0, "ruido/respiracion pasa intacto (dB)", snr);
    }
    {
        // Formantes: tras subir 7 st, el centroide espectral apenas cambia si se preservan.
        gFreq = 150.0;
        const auto in = voice (48000, 1.0, constantF);
        auto centroid = [] (const std::vector<float>& x)
        {
            double num = 0, den = 0;
            for (double f = 100; f < 4000; f += 12.5)
            {
                double re = 0, im = 0;
                for (int n = 0; n < 9600; ++n)
                {
                    const double w = 0.5 - 0.5 * std::cos (2 * kPi * n / 9600.0);
                    re += w * x[(size_t) (24000 + n)] * std::cos (2 * kPi * f * n / 48000.0);
                    im += w * x[(size_t) (24000 + n)] * std::sin (2 * kPi * f * n / 48000.0);
                }
                const double p = re * re + im * im;
                num += f * p; den += p;
            }
            return num / den;
        };
        auto p = hard(); p.correction.transpose = 7.0f;
        const double c0 = centroid (in), c1 = centroid (run (48000, in, p));
        p.preserveFormants = false;
        const double c2 = centroid (run (48000, in, p));
        check (std::abs (c1 / c0 - 1.0) < 0.15, "formantes preservados (centroide relativo)", c1 / c0);
        check (c2 > c1 * 1.15, "sin preservar, los formantes suben", c2 / c0);
        p.preserveFormants = true; p.correction.transpose = 0; p.formant = 5.0f;
        const double c3 = centroid (run (48000, in, p));
        check (c3 > c0 * 1.1, "control Formant desplaza el timbre", c3 / c0);
    }
    {
        // Vibrato natural: retune lento lo conserva, retune 0 lo elimina.
        auto spread = [] (const std::vector<float>& x)
        {
            PitchDetector d; d.prepare (48000, 70, 1000);
            double lo = 1e9, hi = 0;
            for (size_t i = 0; i < x.size(); ++i)
            {
                d.push (x[i]);
                if (i > 48000 && i % 480 == 0)
                { const auto e = d.analyse (0.8f); if (e.voiced()) { lo = std::min (lo, (double) e.hz); hi = std::max (hi, (double) e.hz); } }
            }
            return cents (hi, lo);
        };
        const auto in = voice (48000, 2.0, vib);
        const double a = spread (run (48000, in, hard()));
        EngineParams p; p.correction.retuneMs = 300.0f;
        const double b = spread (run (48000, in, p));
        check (a < 30.0, "retune 0 aplana el vibrato (cents pico a pico)", a);
        check (b > 50.0, "retune 300 ms conserva el vibrato", b);
    }
    {
        gFreq = 220.0;
        auto p = hard();
        p.correction.scaleMask = ScaleEngine::maskFor (9, 1);     // La menor
        p.harmony[0] = { true, 2, 0.0f, 1.0f, -1.0f };            // tercera a la izquierda
        p.harmony[1] = { true, 4, 0.0f, 1.0f, 1.0f };             // quinta a la derecha
        auto in = voice (48000, 1.2, constantF, 0.15f);
        std::vector<float> L = in, R = in;
        VybeEngine e; e.prepare (48000, Mode::natural);
        e.process (L.data(), R.data(), (int) L.size(), p);
        std::vector<float> hl (L.size()), hr (L.size());
        p.harmony[0].on = p.harmony[1].on = false;
        const auto lead = run (48000, in, p);
        for (size_t i = 0; i < L.size(); ++i) { hl[i] = L[i] - lead[i]; hr[i] = R[i] - lead[i]; }
        check (std::abs (cents (measure (hl, 48000, 0.5, 1.2), 261.63)) < 15, "armonia 3a (Do) canal izquierdo", cents (measure (hl, 48000, 0.5, 1.2), 261.63));
        check (std::abs (cents (measure (hr, 48000, 0.5, 1.2), 329.63)) < 15, "armonia 5a (Mi) canal derecho", cents (measure (hr, 48000, 0.5, 1.2), 329.63));
    }
    {
        KeyDetector k;
        for (int n : { 67, 69, 71, 72, 74, 76, 78, 79, 74, 71, 67, 67, 74, 67 }) k.add ((float) n, 0.6f);
        const auto r = k.estimate();
        check (r.key == 7 && ! r.minor, "deteccion de tonalidad: Sol mayor (confianza)", r.confidence);
        check (ScaleEngine::maskFor (2, 0) == ((1<<2)|(1<<4)|(1<<6)|(1<<7)|(1<<9)|(1<<11)|(1<<1)), "mascara Re mayor", 0);
    }
    {
        // Bloques de tamaño variable producen el mismo resultado.
        const auto in = voice (48000, 0.8, offA);
        const auto a = run (48000, in, hard(), Mode::natural, 1);
        const auto b = run (48000, in, hard(), Mode::natural, 2048);
        double m = 0; for (size_t i = 0; i < a.size(); ++i) m = std::max (m, (double) std::abs (a[i] - b[i]));
        check (m < 1e-6, "independiente del tamano de bloque", m);
    }

    {
        auto p = hard();
        for (int i = 0; i < 4; ++i) p.harmony[(size_t) i] = { true, i + 1, 0, 0.3f, i % 2 ? 1.0f : -1.0f };
        auto x = voice (48000, 1.0, offA);
        VybeEngine e; e.prepare (48000, Mode::natural);
        const long before = allocations;
        for (size_t pos = 0; pos + 256 <= x.size(); pos += 256) e.process (x.data() + pos, nullptr, 256, p);
        const long made = allocations - before;
        check (made == 0, "process() no reserva memoria", (double) made);

        p.harmony = {}; p.harmony[0] = { true, 2, 0, 1.0f, 1.0f };
        const auto with = run (48000, voice (48000, 1.0, offA), p);
        p.harmony = {};
        const auto without = run (48000, voice (48000, 1.0, offA), p);
        double energy = 0; for (size_t i = 24000; i < with.size(); ++i) energy += std::pow (with[i] - without[i], 2.0);
        check (std::sqrt (energy / 24000) > 0.02, "mono: armonia a la derecha audible", std::sqrt (energy / 24000));
    }

    // Regression: a continuous-phase phrase through rapid note transitions.
    // The old engine produced isolated discontinuities >10x the input derivative.
    for(double sr: {48000.0,96000.0}) {
        const double notes[]={107.3,146.8,130.3,195.1,164.5,223.1,182.5,112.2};
        std::vector<float> phrase((size_t)(sr*4));
        double phase=0;
        for(size_t i=0;i<phrase.size();++i) {
            double t=i/sr,u=t/.5, f=u-std::floor(u),a=std::min(1.0,f/.026/.5); a=a*a*(3-2*a);
            int k=std::min(7,int(u));
            double hz=notes[k]*a+(k?notes[k-1]:notes[k])*(1-a);
            hz*=std::pow(2.,.20*std::sin(2*kPi*5.2*t)/12);phase+=hz/sr;
            phrase[i]=.3f*(float)std::sin(2*kPi*phase);
        }
        for(float ret:{0.f,12.f,35.f}){
            auto p=hard();p.correction.retuneMs=ret;p.correction.scaleMask=ScaleEngine::maskFor(0,0);
            auto y=run(sr,phrase,p);
            const int lat=VybeEngine::latencyFor(sr,Mode::natural);
            double inStep=0,outStep=0;
            for(size_t i=(size_t)lat+1;i<y.size();++i){
                inStep=std::max(inStep,(double)std::abs(phrase[i-lat]-phrase[i-lat-1]));
                outStep=std::max(outStep,(double)std::abs(y[i]-y[i-1]));
            }
            check(outStep < 2*inStep,"transiciones continuas, "+std::to_string((int)sr)+" Hz, retune "+std::to_string((int)ret),outStep/inStep);
        }
    }

    std::puts ("== CPU (porcentaje de tiempo real, un nucleo)");
    for (double sr : { 48000.0, 192000.0 })
        for (int voices : { 0, 4 })
        {
            auto p = hard();
            for (int i = 0; i < voices; ++i) p.harmony[(size_t) i] = { true, i + 1, 0, 0.3f, 0 };
            const auto in = voice (sr, 3.0, offA);
            const auto t0 = std::chrono::steady_clock::now();
            run (sr, in, p);
            const double s = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
            check (s / 3.0 < 0.5, std::to_string ((int) sr) + " Hz, voces extra " + std::to_string (voices), 100.0 * s / 3.0);
        }

    std::printf ("\n%d comprobaciones, %d fallos\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
