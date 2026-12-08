#include "audio/AudioMixer.hpp"
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
namespace starta {
namespace {
constexpr double speedOfSound = 343.0;

inline float hermite(float y0, float y1, float y2, float y3, float t) {
    float c0 = y1;
    float c1 = 0.5f * (y2 - y0);
    float c2 = y0 - 2.5f * y1 + 2.f * y2 - 0.5f * y3;
    float c3 = 0.5f * (y3 - y0) + 1.5f * (y1 - y2);
    return ((c3 * t + c2) * t + c1) * t + c0;
}

inline void sampleClipHermite(const AudioClip &clip, double phase, bool loop, float &outL,
                              float &outR) {
    const std::size_t n = clip.frameCount();
    if (n == 0) {
        outL = outR = 0.f;
        return;
    }
    const std::int64_t i1 = static_cast<std::int64_t>(std::floor(phase));
    const float frac = float(phase - double(i1));

    auto idx = [&](std::int64_t k) -> std::size_t {
        if (loop) {
            std::int64_t m = k % std::int64_t(n);
            if (m < 0)
                m += std::int64_t(n);
            return std::size_t(m);
        }
        return std::size_t(std::clamp<std::int64_t>(k, 0, std::int64_t(n) - 1));
    };

    const std::size_t k0 = idx(i1 - 1);
    const std::size_t k1 = idx(i1);
    const std::size_t k2 = idx(i1 + 1);
    const std::size_t k3 = idx(i1 + 2);

    if (clip.channels == 1) {
        float s = hermite(clip.samples[k0], clip.samples[k1], clip.samples[k2], clip.samples[k3],
                          frac);
        outL = outR = s;
    } else {
        outL = hermite(clip.samples[k0 * 2], clip.samples[k1 * 2], clip.samples[k2 * 2],
                       clip.samples[k3 * 2], frac);
        outR = hermite(clip.samples[k0 * 2 + 1], clip.samples[k1 * 2 + 1],
                       clip.samples[k2 * 2 + 1], clip.samples[k3 * 2 + 1], frac);
    }
}
} // namespace

AudioMixer::AudioMixer(std::uint32_t sampleRate)
    : sampleRate_(std::max(8000u, sampleRate)), reverb_(float(sampleRate_)),
      limiter_(float(sampleRate_)) {}

AudioMixer::~AudioMixer() {
    for (auto &v : voices_)
        v.clip.reset();
    collectRetired();
}

void AudioMixer::retireClip(AudioClipPtr &clip) {
    if (!clip)
        return;
    // Push to lock-free retirement queue so ~AudioClip() executes on the main thread.
    if (!retiredClips_.push(std::move(clip)))
        clip.reset();
}

void AudioMixer::collectRetired() {
    AudioClipPtr dead;
    while (retiredClips_.pop(dead))
        dead.reset();
}

std::uint64_t AudioMixer::play(AudioClipPtr clip, const VoiceParams &params) {
    if (!clip || !clip->valid())
        return 0;
    std::uint64_t handle = nextHandle_++;
    Command cmd;
    cmd.kind = CmdKind::Play;
    cmd.handle = handle;
    cmd.clip = std::move(clip);
    cmd.params = params;
    if (!commands_.push(std::move(cmd)))
        return 0;
    return handle;
}

void AudioMixer::updateVoice(std::uint64_t handle, const VoiceParams &params) {
    if (!handle)
        return;
    Command cmd;
    cmd.kind = CmdKind::UpdateVoice;
    cmd.handle = handle;
    cmd.params = params;
    commands_.push(std::move(cmd));
}

void AudioMixer::stopVoice(std::uint64_t handle, float fadeOutSec) {
    if (!handle)
        return;
    Command cmd;
    cmd.kind = CmdKind::StopVoice;
    cmd.handle = handle;
    cmd.scalar = std::max(0.002f, fadeOutSec);
    commands_.push(std::move(cmd));
}

void AudioMixer::setVoicePaused(std::uint64_t handle, bool paused) {
    if (!handle)
        return;
    Command cmd;
    cmd.kind = CmdKind::SetPaused;
    cmd.handle = handle;
    cmd.flag = paused;
    commands_.push(std::move(cmd));
}

void AudioMixer::stopAll(float fadeOutSec, bool includeUi) {
    Command cmd;
    cmd.kind = CmdKind::StopAll;
    cmd.scalar = std::max(0.002f, fadeOutSec);
    cmd.flag = includeUi;
    commands_.push(std::move(cmd));
}

void AudioMixer::setListener(const AudioListenerState &state) {
    Command cmd;
    cmd.kind = CmdKind::SetListener;
    cmd.listener = state;
    commands_.push(std::move(cmd));
}

void AudioMixer::setBusVolume(AudioBus bus, float volume) {
    Command cmd;
    cmd.kind = CmdKind::SetBus;
    cmd.bus = bus;
    cmd.scalar = std::clamp(volume, 0.f, 2.f);
    cmd.flag = false; // false = set volume
    commands_.push(std::move(cmd));
}

void AudioMixer::setBusMuted(AudioBus bus, bool muted) {
    Command cmd;
    cmd.kind = CmdKind::SetBus;
    cmd.bus = bus;
    cmd.scalar = muted ? 1.f : 0.f;
    cmd.flag = true; // true = set mute
    commands_.push(std::move(cmd));
}

void AudioMixer::setReverb(ReverbPreset preset) {
    Command cmd;
    cmd.kind = CmdKind::SetReverb;
    cmd.reverb = preset;
    commands_.push(std::move(cmd));
}

AudioMixer::Voice *AudioMixer::findVoice(std::uint64_t handle) {
    for (auto &v : voices_)
        if (v.active && v.handle == handle)
            return &v;
    return nullptr;
}

AudioMixer::Voice *AudioMixer::allocateVoice(bool isMusic) {
    for (auto &v : voices_)
        if (!v.active)
            return &v;
    // All 64 voices busy: steal the quietest (or oldest) non-music voice, preferring stopping ones.
    Voice *victim = nullptr;
    float bestScore = 1e9f;
    for (auto &v : voices_) {
        if (v.params.isMusic && !isMusic)
            continue;
        float loudness = (v.smoothGainL + v.smoothGainR) * 0.5f * v.envGain;
        float score = v.stopping ? (loudness - 10.f) : loudness;
        if (!victim || score < bestScore ||
            (std::abs(score - bestScore) < 1e-4f && v.startOrder < victim->startOrder)) {
            victim = &v;
            bestScore = score;
        }
    }
    if (victim)
        retireClip(victim->clip);
    return victim ? victim : &voices_[0];
}

void AudioMixer::startVoice(Voice &v, std::uint64_t handle, AudioClipPtr clip,
                            const VoiceParams &params) {
    retireClip(v.clip);
    v.handle = handle;
    v.clip = std::move(clip);
    v.params = params;
    v.phase = 0.;
    v.paused = false;
    v.stopping = false;
    v.active = true;
    v.startOrder = voiceOrder_++;
    v.airFilter.reset();
    v.voiceFilter.reset();
    v.lastAppliedCutoff = -1.f;
    v.smoothDoppler = 1.f;

    float fadeSamples = std::max(1.f, std::max(0.003f, params.fadeInSec) * float(sampleRate_));
    v.envGain = 0.f;
    v.envStep = 1.f / fadeSamples;

    float gL = 1.f, gR = 1.f, dop = 1.f, airCut = 22000.f;
    computeSpatial(v, gL, gR, dop, airCut);
    v.smoothGainL = gL;
    v.smoothGainR = gR;
    v.smoothDoppler = dop;
    v.airFilter.setCutoff(airCut, float(sampleRate_));
    if (params.lowPassCutoff > 0.f) {
        v.voiceFilter.setLowPass(params.lowPassCutoff, 0.707f, float(sampleRate_));
        v.lastAppliedCutoff = params.lowPassCutoff;
    } else {
        v.voiceFilter.bypass();
    }
}

void AudioMixer::drainCommands() {
    Command cmd;
    while (commands_.pop(cmd)) {
        switch (cmd.kind) {
        case CmdKind::Play:
            if (cmd.clip && cmd.clip->valid()) {
                if (Voice *v = allocateVoice(cmd.params.isMusic))
                    startVoice(*v, cmd.handle, std::move(cmd.clip), cmd.params);
                else
                    retireClip(cmd.clip);
            }
            break;
        case CmdKind::UpdateVoice:
            if (Voice *v = findVoice(cmd.handle)) {
                v->params.volume = cmd.params.volume;
                v->params.pitch = cmd.params.pitch;
                v->params.loop = cmd.params.loop;
                v->params.spatial = cmd.params.spatial;
                v->params.position = cmd.params.position;
                v->params.velocity = cmd.params.velocity;
                v->params.minDistance = cmd.params.minDistance;
                v->params.maxDistance = cmd.params.maxDistance;
                v->params.rolloff = cmd.params.rolloff;
                v->params.attenuation = cmd.params.attenuation;
                v->params.dopplerFactor = cmd.params.dopplerFactor;
                v->params.reverbSend = cmd.params.reverbSend;
                v->params.lowPassCutoff = cmd.params.lowPassCutoff;
            }
            break;
        case CmdKind::StopVoice:
            if (Voice *v = findVoice(cmd.handle)) {
                v->stopping = true;
                float fadeSamples = std::max(1.f, cmd.scalar * float(sampleRate_));
                v->envStep = -std::max(v->envGain, 0.01f) / fadeSamples;
            }
            break;
        case CmdKind::SetPaused:
            if (Voice *v = findVoice(cmd.handle))
                v->paused = cmd.flag;
            break;
        case CmdKind::StopAll: {
            float fadeSamples = std::max(1.f, cmd.scalar * float(sampleRate_));
            for (auto &v : voices_) {
                if (!v.active)
                    continue;
                if (!cmd.flag && v.params.bus == AudioBus::Ui)
                    continue;
                v.stopping = true;
                v.envStep = -std::max(v.envGain, 0.01f) / fadeSamples;
            }
            break;
        }
        case CmdKind::SetListener:
            listener_ = cmd.listener;
            break;
        case CmdKind::SetBus: {
            auto idx = std::size_t(cmd.bus);
            if (idx < audioBusCount) {
                if (cmd.flag)
                    buses_[idx].muted = cmd.scalar > 0.5f;
                else
                    buses_[idx].volume = cmd.scalar;
            }
            break;
        }
        case CmdKind::SetReverb:
            reverb_.setPreset(cmd.reverb);
            break;
        }
    }
}

void AudioMixer::computeSpatial(const Voice &v, float &gainL, float &gainR, float &doppler,
                                float &airCutoff) const {
    const float vol = std::max(0.f, v.params.volume);
    if (!v.params.spatial) {
        gainL = gainR = vol;
        doppler = 1.f;
        airCutoff = 22000.f;
        return;
    }

    Vec3 delta = v.params.position - listener_.position;
    double dist = length(delta);
    const double minD = std::max(0.1, double(v.params.minDistance));
    const double maxD = std::max(minD + 0.1, double(v.params.maxDistance));
    const double roll = std::max(0.01, double(v.params.rolloff));

    double atten = 1.;
    if (dist >= maxD) {
        atten = 0.;
    } else if (dist > minD) {
        switch (v.params.attenuation) {
        case AttenuationModel::InverseClamped: {
            double raw = minD / (minD + roll * (dist - minD));
            // Smoothly taper to 0 over the final 10% of maxDistance so there's no hard drop-off.
            double edge = smooth(maxD, maxD * 0.9, dist);
            atten = raw * edge;
            break;
        }
        case AttenuationModel::Linear:
            atten = std::clamp(1. - (dist - minD) / (maxD - minD), 0., 1.);
            break;
        case AttenuationModel::Exponential:
            atten = std::pow(dist / minD, -roll) * smooth(maxD, maxD * 0.9, dist);
            break;
        }
    }

    Vec3 dir = dist > 1e-6 ? delta * (1. / dist) : listener_.forward;
    // Constant-power panning: pan in [-1, 1], gently narrowed inside minDistance so close sources
    // passing right through the listener's head don't hard-snap left/right.
    double panScale = std::clamp(dist / minD, 0., 1.);
    double pan = std::clamp(dot(dir, listener_.right) * panScale, -1., 1.);
    double angle = (pan + 1.) * (pi * 0.25); // 0 = full left, pi/2 = full right
    // Multiply by sqrt(2) at center (pan=0 -> cos=sin=0.7071) so center unity equals ~1.0
    float panL = float(std::cos(angle) * 1.41421356);
    float panR = float(std::sin(angle) * 1.41421356);

    float total = float(atten) * vol;
    gainL = total * panL;
    gainR = total * panR;

    // Distance + rear-hemisphere air absorption low-pass:
    double distFrac = std::clamp((dist - minD) / (maxD - minD), 0., 1.);
    double frontness = dot(dir, listener_.forward); // +1 front, -1 directly behind
    double rearDip = frontness < 0. ? (-frontness) * panScale : 0.;
    double cutoff = 18500. - distFrac * 14500. - rearDip * 7500.;
    airCutoff = float(std::clamp(cutoff, 2400., 22000.));

    // Radial Doppler shift (positive relative velocity = receding = lower pitch):
    if (v.params.dopplerFactor > 1e-4f && dist > 1e-4) {
        double vRel = dot(v.params.velocity - listener_.velocity, dir);
        double denom = std::max(45.0, speedOfSound + vRel * double(v.params.dopplerFactor));
        doppler = float(std::clamp(speedOfSound / denom, 0.5, 2.0));
    } else {
        doppler = 1.f;
    }
}

void AudioMixer::renderFrames(float *interleavedStereo, std::size_t frameCount) {
    auto t0 = std::chrono::steady_clock::now();
    std::memset(interleavedStereo, 0, frameCount * 2 * sizeof(float));
    drainCommands();

    const bool masterMuted = buses_[std::size_t(AudioBus::Master)].muted;
    const float masterVol = masterMuted ? 0.f : buses_[std::size_t(AudioBus::Master)].volume;

    // Process in small 64-frame DSP sub-blocks for crisp parameter smoothing with zero heap allocs.
    constexpr std::size_t blockMax = 64;
    float dryL[blockMax], dryR[blockMax];
    float revInL[blockMax], revInR[blockMax];

    std::uint32_t activeCount = 0;
    float blockPeak = 0.f;

    std::size_t done = 0;
    while (done < frameCount) {
        const std::size_t n = std::min(blockMax, frameCount - done);
        std::memset(dryL, 0, n * sizeof(float));
        std::memset(dryR, 0, n * sizeof(float));
        std::memset(revInL, 0, n * sizeof(float));
        std::memset(revInR, 0, n * sizeof(float));

        activeCount = 0;
        for (auto &v : voices_) {
            if (!v.active)
                continue;
            if (!v.clip || !v.clip->valid()) {
                v.active = false;
                retireClip(v.clip);
                continue;
            }
            ++activeCount;
            if (v.paused)
                continue;

            const auto busIdx = std::size_t(v.params.bus);
            const float busGain =
                (busIdx < audioBusCount && !buses_[busIdx].muted) ? buses_[busIdx].volume : 0.f;

            float targetGL = 0.f, targetGR = 0.f, targetDop = 1.f, airCut = 22000.f;
            computeSpatial(v, targetGL, targetGR, targetDop, airCut);
            targetGL *= busGain;
            targetGR *= busGain;

            v.airFilter.setCutoff(airCut, float(sampleRate_));
            if (std::abs(v.params.lowPassCutoff - v.lastAppliedCutoff) > 1.f) {
                v.lastAppliedCutoff = v.params.lowPassCutoff;
                if (v.params.lowPassCutoff > 0.f)
                    v.voiceFilter.setLowPass(v.params.lowPassCutoff, 0.707f, float(sampleRate_));
                else
                    v.voiceFilter.bypass();
            }

            // Smooth Doppler, gainL & gainR across this 64-sample block (~1.3 ms) to avoid zippering.
            const float invN = 1.f / float(n);
            const float stepGL = (targetGL - v.smoothGainL) * invN;
            const float stepGR = (targetGR - v.smoothGainR) * invN;
            v.smoothDoppler += (targetDop - v.smoothDoppler) * 0.25f;

            const double pitchClamped = std::clamp(double(v.params.pitch), 0.125, 4.0);
            const double phaseInc =
                (double(v.clip->sampleRate) / double(sampleRate_)) * pitchClamped *
                double(v.smoothDoppler);
            const double totalFrames = double(v.clip->frameCount());
            const float revSend =
                (v.params.bus == AudioBus::Ui || v.params.bus == AudioBus::Music)
                    ? 0.f
                    : std::clamp(v.params.reverbSend, 0.f, 1.f);

            for (std::size_t i = 0; i < n; ++i) {
                v.smoothGainL += stepGL;
                v.smoothGainR += stepGR;

                if (v.envStep > 0.f) {
                    v.envGain += v.envStep;
                    if (v.envGain >= 1.f) {
                        v.envGain = 1.f;
                        v.envStep = 0.f;
                    }
                } else if (v.envStep < 0.f) {
                    v.envGain += v.envStep;
                    if (v.envGain <= 0.f) {
                        v.envGain = 0.f;
                        v.active = false;
                        retireClip(v.clip);
                        break;
                    }
                }

                float sL = 0.f, sR = 0.f;
                sampleClipHermite(*v.clip, v.phase, v.params.loop, sL, sR);
                v.airFilter.process(sL, sR);
                v.voiceFilter.process(sL, sR);

                const float outL = sL * v.smoothGainL * v.envGain;
                const float outR = sR * v.smoothGainR * v.envGain;
                dryL[i] += outL;
                dryR[i] += outR;
                if (revSend > 0.001f) {
                    revInL[i] += outL * revSend;
                    revInR[i] += outR * revSend;
                }

                v.phase += phaseInc;
                if (v.phase >= totalFrames) {
                    if (v.params.loop) {
                        v.phase = std::fmod(v.phase, totalFrames);
                    } else {
                        v.active = false;
                        retireClip(v.clip);
                        break;
                    }
                }
            }
        }

        const bool useRev = reverb_.active();
        for (std::size_t i = 0; i < n; ++i) {
            float wetL = 0.f, wetR = 0.f;
            if (useRev)
                reverb_.process(revInL[i], revInR[i], wetL, wetR);
            float l = (dryL[i] + wetL) * masterVol;
            float r = (dryR[i] + wetR) * masterVol;
            limiter_.process(l, r);
            interleavedStereo[(done + i) * 2 + 0] = l;
            interleavedStereo[(done + i) * 2 + 1] = r;
            blockPeak = std::max(blockPeak, std::max(std::abs(l), std::abs(r)));
        }
        done += n;
    }

    auto t1 = std::chrono::steady_clock::now();
    float us = std::chrono::duration<float, std::micro>(t1 - t0).count();
    statVoices_.store(activeCount, std::memory_order_relaxed);
    statPeak_.store(blockPeak, std::memory_order_relaxed);
    statDspUs_.store(us, std::memory_order_relaxed);
}

AudioTelemetry AudioMixer::telemetry() const {
    return {statVoices_.load(std::memory_order_relaxed),
            statPeak_.load(std::memory_order_relaxed),
            statDspUs_.load(std::memory_order_relaxed)};
}
} // namespace starta
