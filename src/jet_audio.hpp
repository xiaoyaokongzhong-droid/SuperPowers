#pragma once
#include <xaudio2.h>
#include <wrl/client.h>
#include <array>
#include <cmath>
#include <algorithm>
#pragma comment(lib, "xaudio2.lib")

namespace sp {
// A seamless bed of turbulent low-frequency exhaust and turbine whine.
struct JetAudio {
    static constexpr int rate = 24000;
    static constexpr int length = 2 * rate;
    std::array<float, length> samples{};
    Microsoft::WRL::ComPtr<IXAudio2> engine;
    IXAudio2MasteringVoice* output{};
    IXAudio2SourceVoice* voices[2]{};
    float gain = .65f;
    bool attempted = false;
    void synthesize() {
        uint32_t seed = 93717;
        float bass = 0, mid = 0, rumble = 0;
        for (int i = 0; i < length; ++i) {
            seed = seed * 1664525u + 1013904223u;
            const float noise = float(seed >> 8) / 8388608.f - 1.f;
            bass += .045f * (noise - bass);
            mid += .32f * (noise - mid);
            rumble += .008f * (bass - rumble);
            const float t = 6.2831853f * i / rate;
            const float turbine = std::sin(718.f * t + 1.4f * std::sin(5.f * t));
            samples[i] = std::tanh(2.1f * (bass - rumble) + .44f * mid + .09f * noise +
                                   .058f * turbine + .08f * std::sin(93.f * t));
        }
        for (int i = 0; i < 240; ++i) {
            const float fade = float(i) / 240.f;
            samples[i] *= fade;
            samples[length - 1 - i] *= fade;
        }
    }
    bool start() {
        attempted = true;
        if (FAILED(XAudio2Create(engine.GetAddressOf())) || FAILED(engine->CreateMasteringVoice(&output)))
            return false;
        synthesize();
        WAVEFORMATEX format{WAVE_FORMAT_IEEE_FLOAT, 1, rate, rate * 4, 4, 32, 0};
        XAUDIO2_BUFFER buffer{};
        buffer.AudioBytes = sizeof(samples);
        buffer.pAudioData = reinterpret_cast<const BYTE*>(samples.data());
        buffer.LoopCount = XAUDIO2_LOOP_INFINITE;
        for (auto& voice : voices) {
            if (FAILED(engine->CreateSourceVoice(&voice, &format)) ||
                FAILED(voice->SetVolume(0)) || FAILED(voice->SubmitSourceBuffer(&buffer)) ||
                FAILED(voice->Start())) {
                close();
                return false;
            }
        }
        return true;
    }
    void close() {
        for (auto& voice : voices) {
            if (voice)
                voice->DestroyVoice();
            voice = nullptr;
        }
        if (output)
            output->DestroyVoice();
        output = nullptr;
        engine.Reset();
    }
    ~JetAudio() { close(); }
    void mix(int index, const Game::Flyby& jet, V listener, bool focused) {
        auto* voice = voices[index];
        if (!voice)
            return;
        if (!focused || jet.phase != Game::Flyby::Flying) {
            voice->SetVolume(0);
            return;
        }
        const V delta = add(jet.path(jet.along), listener, -1.f);
        const float distance = std::max(1.f, dist3(delta, {}));
        const float radial = (delta.x * jet.direction.x + delta.y * jet.direction.y) / distance;
        const float attenuation = std::clamp(65.f / distance - .13f, 0.f, 1.f);
        voice->SetFrequencyRatio((index ? .96f : 1.f) / (1.f + .28f * radial));
        voice->SetVolume(gain * attenuation * (.42f + .10f * radial));
    }
};
}
