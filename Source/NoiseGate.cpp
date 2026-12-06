#include "NoiseGate.h"

using namespace juce;

void NoiseGate::prepare (double sr)
{
    sampleRate = sr;
    floorGain.reset (sr, 0.05);
    const int maxDelay = lookaheadSamples (maxLookaheadMs, sr) + 1;
    for (auto& d : delayLine)
        d.assign ((size_t) maxDelay, 0.0f);
    reset();
}

void NoiseGate::reset() noexcept
{
    open = false;
    belowCount = 0;
    firstBlock = true;
    expLevel = 0.0f;
    expHold = 0;
    for (auto& ch : svf)
        for (auto& v : ch)
            v = 0.0f;
    for (auto& d : delayLine)
        std::fill (d.begin(), d.end(), 0.0f);
    delayPos = 0;
}

void NoiseGate::process (float* const* channels, int numChannels, int numSamples, const Settings& s) noexcept
{
    if (numChannels <= 0 || numSamples <= 0)
        return;

    const float targetFloor = rangeGain (s.rangeDb);
    if (firstBlock)
    {
        floorGain.setCurrentAndTargetValue (targetFloor);
        gain = targetFloor;   // startet geschlossen
        firstBlock = false;
    }
    else
    {
        floorGain.setTargetValue (targetFloor);
    }

    const float openLevel = Decibels::decibelsToGain (s.thresholdDb, -1000.0f);
    const float closeLevel = Decibels::decibelsToGain (s.thresholdDb - jmax (0.0f, s.hysteresisDb), -1000.0f);
    const int holdSamples = jmax (1, (int) std::lround (jmax (minHoldMs, s.holdMs) * 0.001 * sampleRate));
    const double attackSamples = jmax (1.0, s.attackMs * 0.001 * sampleRate);

    // Schließen: gleichmäßig in dB von 0 dB auf die Range (bei -inf auf -80 dB, danach ganz zu)
    const double closeEndDb = jmax (minRangeDb, s.rangeDb);
    const double releaseSamples = jmax (1.0, s.releaseMs * 0.001 * sampleRate);
    const double closeFactor = std::pow (10.0, closeEndDb / 20.0 / releaseSamples);
    const double closeEnd = std::pow (10.0, closeEndDb / 20.0) * (1.0 + 1.0e-9);   // kleine Reserve gegen Rundung

    // Sidechain-Filter (nur Erkennung): Butterworth 2. Ordnung als TPT-SVF; an den Bereichsenden aus
    const bool useHp = s.scHpHz > minScHpHz + 0.01f;
    const bool useLp = s.scLpHz < maxScLpHz - 0.5f;
    const auto warp = [this] (float hz)
    {
        return (float) std::tan (MathConstants<double>::pi * jlimit (10.0, sampleRate * 0.45, (double) hz) / sampleRate);
    };
    const float k = MathConstants<float>::sqrt2;
    const float gH = warp (s.scHpHz), gL = warp (s.scLpHz);
    const float hH = 1.0f / (1.0f + gH * (gH + k)), hL = 1.0f / (1.0f + gL * (gL + k));
    const auto svfStep = [k] (float x, float g, float h, float* st, bool highpass) noexcept
    {
        const float hp = (x - (k + g) * st[0] - st[1]) * h;
        const float bp = g * hp + st[0];
        st[0] = g * hp + bp;
        const float lp = g * bp + st[1];
        st[1] = g * bp + lp;
        return highpass ? hp : lp;
    };
    const auto sidechain = [&] (float x, float* st) noexcept
    {
        const float a = svfStep (x, gH, hH, st, true);        // laufen immer mit: Umschalten springt nicht
        const float b = svfStep (useHp ? a : x, gL, hL, st + 2, false);
        return useLp ? b : (useHp ? a : x);
    };

    // Vorlauf
    const int cap = (int) delayLine[0].size();
    const int delaySamples = cap > 0 ? jmin (lookaheadSamples (s.lookaheadMs, sampleRate), cap - 1) : 0;

    // Expander: Spitzenwert Hold lang halten, danach schnell (5 ms) fallen lassen; die Absenkung selbst folgt
    // mit Attack/Release wie beim Gate
    const float ratio = jlimit (minExpanderRatio, maxExpanderRatio, s.expanderRatio);
    const auto levelDecay = (float) std::exp (-1.0 / (0.005 * sampleRate));

    float* left = channels[0];
    float* right = numChannels > 1 ? channels[1] : nullptr;

    float inMax = 0.0f, outMax = 0.0f, minGain = 1.0f;
    bool anyOpen = false;

    for (int i = 0; i < numSamples; ++i)
    {
        const float l = left[i];
        const float r = right != nullptr ? right[i] : l;
        const float peak = jmax (std::abs (l), std::abs (r));
        inMax = jmax (inMax, peak);

        float detect = peak;
        if (useHp || useLp)
        {
            const float fl = sidechain (l, svf[0]);
            const float fr = right != nullptr ? sidechain (r, svf[1]) : fl;
            detect = jmax (std::abs (fl), std::abs (fr));
        }

        const double floor = floorGain.getNextValue();

        if (! s.expander)
        {
            if (detect >= openLevel)
            {
                open = true;
                belowCount = 0;
            }
            else if (detect >= closeLevel)
            {
                belowCount = 0;   // zwischen den Schwellen: offen bleibt offen, zu bleibt zu
            }
            else if (open && ++belowCount > holdSamples)   // Hold lang bleibt es voll offen
            {
                open = false;
            }

            if (open)
            {
                if (gain < 1.0)
                    gain = jmin (1.0, gain + (1.0 - floor) / attackSamples);
            }
            else
            {
                const double next = gain * closeFactor;
                gain = next <= jmax (floor, closeEnd) ? floor : next;
            }
        }
        else
        {
            if (detect >= expLevel)
            {
                expLevel = detect;
                expHold = 0;
            }
            else if (++expHold > holdSamples)
            {
                expLevel *= levelDecay;
            }

            open = expLevel >= openLevel;

            // Soll-Verstärkung: über dem Threshold 1, darunter (Ratio - 1) dB je dB, höchstens bis zur Range
            double target = 1.0;
            if (! open)
            {
                const double levelDb = expLevel > 1.0e-9f ? 20.0 * std::log10 ((double) expLevel) : -200.0;
                const double targetDb = -(s.thresholdDb - levelDb) * (ratio - 1.0);
                target = targetDb <= closeEndDb ? floor : jmax (floor, std::pow (10.0, targetDb / 20.0));
            }

            if (target > gain)
            {
                gain = jmin (target, gain + (1.0 - floor) / attackSamples);
            }
            else if (target < gain)
            {
                const double next = gain * closeFactor;
                gain = (next <= target || (target <= floor && next <= closeEnd)) ? target : next;
            }
        }

        // Vorlauf: Klang verzögert, Erkennung nicht
        float xl = l, xr = r;
        if (delaySamples > 0)
        {
            const int readPos = (delayPos - delaySamples + cap) % cap;
            delayLine[0][(size_t) delayPos] = l;
            xl = delayLine[0][(size_t) readPos];
            if (right != nullptr)
            {
                delayLine[1][(size_t) delayPos] = r;
                xr = delayLine[1][(size_t) readPos];
            }
            delayPos = (delayPos + 1) % cap;
        }

        const float g = (float) gain;
        anyOpen = anyOpen || open;
        minGain = jmin (minGain, g);

        const float yl = xl * g;
        left[i] = yl;
        float yr = 0.0f;
        if (right != nullptr)
            right[i] = yr = xr * g;
        outMax = jmax (outMax, jmax (std::abs (yl), std::abs (yr)));
    }

    const float attenuation = minGain <= 1.0e-4f ? -minRangeDb : -20.0f * std::log10 (minGain);

    if (inMax > inputPeak.load())               inputPeak.store (inMax);
    if (outMax > outputPeak.load())             outputPeak.store (outMax);
    if (attenuation > maxAttenuationDb.load())  maxAttenuationDb.store (attenuation);
    if (anyOpen)                                wasOpen.store (true);
}
