#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <memory>
#include <numbers>
#include <utility>
#include <vector>

#include "AudioEffects.h"
#include "EqualizerEffect.h"
#include "ResampleEffect.h"

namespace {

constexpr AudioFormat INPUT_FORMAT{AudioDataFormat::PCM_U8, 1, CHANNEL_FRONT_CENTER, 8000, 8, 1};
constexpr AudioFormat OUTPUT_FORMAT{AudioDataFormat::PCM_U8, 1, CHANNEL_FRONT_CENTER, 16000, 8, 1};
constexpr AudioFormat EQUALIZER_FORMAT{AudioDataFormat::Float32, 2,
    CHANNEL_FRONT_LEFT | CHANNEL_FRONT_RIGHT, 32000, 32, 8};

struct EffectState
{
    int initCount = 0;
    int releaseCount = 0;
    int processCount = 0;
    int destroyCount = 0;
    AudioFormat inFmt{};
    AudioFormat requestedFmt{};
};

class CTestEffect final : public AudioEffect
{
public:
    CTestEffect(std::string name, EffectState& state) : m_name(std::move(name)), m_state(state) {}
    ~CTestEffect() override { ++m_state.destroyCount; }

    std::string GetName() override { return m_name; }

    bool Init(const AudioFormat& inFmt, AudioFormat& outFmt) override
    {
        ++m_state.initCount;
        m_state.inFmt = inFmt;
        m_state.requestedFmt = outFmt;
        if (forceFormat) {
            outFmt = OUTPUT_FORMAT;
        }
        m_outputFmt = outFmt;
        return !failInit;
    }

    bool Process(CPcmDataBuf* inBuf, CPcmDataBuf*& outBuf, bool bFlush) override
    {
        ++m_state.processCount;
        if (failProcess) {
            return false;
        }
        if (bufferUntilFlush && !bFlush) {
            m_savedSample = inBuf->DataBuf()[0];
            return true;
        }
        if (returnInput) {
            if (inBuf != nullptr) {
                ReferencePcmDataBuf(inBuf);
                outBuf = inBuf;
            }
        } else if (inBuf || bufferUntilFlush) {
            outBuf = CreatePcmDataBuf(m_outputFmt, 1);
            const auto sample = inBuf ? inBuf->DataBuf()[0] : m_savedSample;
            outBuf->DataBuf()[0] = static_cast<uint8_t>(sample * multiplier + offset);
        }
        return true;
    }

    bool Release() override
    {
        ++m_state.releaseCount;
        m_savedSample = 0;
        return true;
    }

    bool forceFormat = false;
    bool returnInput = false;
    bool bufferUntilFlush = false;
    bool failInit = false;
    bool failProcess = false;
    int multiplier = 1;
    int offset = 0;

private:
    std::string m_name;
    EffectState& m_state;
    AudioFormat m_outputFmt{};
    uint8_t m_savedSample = 0;
};

struct BufferDeleter
{
    void operator()(CPcmDataBuf* buf) const { DestroyPcmDataBuf(buf); }
};

using PcmBuffer = std::unique_ptr<CPcmDataBuf, BufferDeleter>;

PcmBuffer MakeInput()
{
    PcmBuffer input(CreatePcmDataBuf(INPUT_FORMAT, 1));
    input->DataBuf()[0] = 5;
    return input;
}

} // namespace

TEST_CASE("AudioEffects owns registered effects and looks them up by name", "[player][audioeffects]")
{
    EffectState firstState, duplicateState, secondState;
    auto chain = CreateEffects();
    auto first = std::make_unique<CTestEffect>("first", firstState);
    auto duplicate = std::make_unique<CTestEffect>("first", duplicateState);
    auto second = std::make_unique<CTestEffect>("second", secondState);

    CHECK_FALSE(chain->AddEffect(nullptr));
    REQUIRE(chain->AddEffect(first.get()));
    auto* registered = first.release();
    CHECK_FALSE(chain->AddEffect(registered));
    CHECK_FALSE(chain->AddEffect(duplicate.get()));
    CHECK(duplicateState.destroyCount == 0);
    CHECK(chain->GetEffect("first") == registered);
    CHECK(std::as_const(*chain).GetEffect("first") == registered);

    REQUIRE(chain->AddEffect(second.get()));
    second.release();
    chain->RemoveEffect("first");
    CHECK(chain->GetEffect("first") == nullptr);
    CHECK(firstState.destroyCount == 1);
    CHECK(firstState.releaseCount == 0);
    chain->RemoveAllEffects();
    CHECK(chain->GetEffect("second") == nullptr);
    CHECK(secondState.destroyCount == 1);
}

TEST_CASE("AudioEffects processes in order and negotiates PCM formats", "[player][audioeffects]")
{
    EffectState firstState, secondState;
    auto chain = CreateEffects();
    auto first = std::make_unique<CTestEffect>("add", firstState);
    first->offset = 3;
    first->forceFormat = true;
    auto second = std::make_unique<CTestEffect>("multiply", secondState);
    second->multiplier = 2;
    REQUIRE(chain->AddEffect(first.get()));
    first.release();
    REQUIRE(chain->AddEffect(second.get()));
    second.release();
    chain->SetOutFormat(OUTPUT_FORMAT);
    auto input = MakeInput();

    for (int i = 0; i < 2; ++i) {
        CPcmDataBuf* out = nullptr;
        REQUIRE(chain->Process(input.get(), out, false));
        PcmBuffer output(out);
        REQUIRE(output);
        CHECK(output->DataBuf()[0] == 16);
        CHECK(IsSameAudioFormat(&output->PcmFormat(), &OUTPUT_FORMAT));
    }
    CHECK(input->DataBuf()[0] == 5);
    CHECK(firstState.initCount == 1);
    CHECK(secondState.initCount == 1);
    CHECK(IsSameAudioFormat(&firstState.requestedFmt, &INPUT_FORMAT));
    CHECK(IsSameAudioFormat(&secondState.inFmt, &OUTPUT_FORMAT));
    CHECK(IsSameAudioFormat(&secondState.requestedFmt, &OUTPUT_FORMAT));
    chain.reset();
    CHECK(firstState.releaseCount == 1);
    CHECK(secondState.releaseCount == 1);
}

TEST_CASE("AudioEffects retains pass-through buffers and rejects an unmet output format", "[player][audioeffects]")
{
    EffectState state;
    auto chain = CreateEffects();
    auto input = MakeInput();
    CPcmDataBuf* out = nullptr;
    REQUIRE(chain->Process(input.get(), out, false));
    PcmBuffer output(out);
    CHECK(output.get() == input.get());

    chain->SetOutFormat(OUTPUT_FORMAT);
    out = nullptr;
    CHECK_FALSE(chain->Process(input.get(), out, false));
    CHECK(out == nullptr);
    chain->SetOutFormat(INPUT_FORMAT);
    auto pass = std::make_unique<CTestEffect>("pass", state);
    pass->returnInput = true;
    REQUIRE(chain->AddEffect(pass.get()));
    pass.release();
    REQUIRE(chain->Process(input.get(), out, false));
    PcmBuffer effectOutput(out);
    CHECK(effectOutput.get() == input.get());
    input.reset();
    output.reset();
    CHECK(effectOutput->DataBuf()[0] == 5);
    chain->SetOutFormat(OUTPUT_FORMAT);
    CHECK(state.releaseCount == 1);
    out = nullptr;
    CHECK_FALSE(chain->Process(effectOutput.get(), out, false));
    CHECK(out == nullptr);
    CHECK(state.initCount == 2);
    CHECK(state.releaseCount == 2);
}

TEST_CASE("AudioEffects forwards buffered data downstream on flush", "[player][audioeffects]")
{
    EffectState firstState, secondState;
    auto chain = CreateEffects();
    auto first = std::make_unique<CTestEffect>("buffer", firstState);
    first->bufferUntilFlush = true;
    auto second = std::make_unique<CTestEffect>("add", secondState);
    second->offset = 4;
    REQUIRE(chain->AddEffect(first.get()));
    first.release();
    REQUIRE(chain->AddEffect(second.get()));
    second.release();
    auto input = MakeInput();
    CPcmDataBuf* out = nullptr;
    CHECK_FALSE(chain->Process(nullptr, out, false));
    REQUIRE(chain->Process(input.get(), out, false));
    CHECK(out == nullptr);
    CHECK(secondState.processCount == 0);
    REQUIRE(chain->Process(nullptr, out, true));
    PcmBuffer output(out);
    REQUIRE(output);
    CHECK(output->DataBuf()[0] == 9);
    CHECK(secondState.processCount == 1);
}

TEST_CASE("AudioEffects releases state on initialization and processing failure", "[player][audioeffects]")
{
    EffectState firstState, secondState;
    auto chain = CreateEffects();
    auto first = std::make_unique<CTestEffect>("first", firstState);
    auto second = std::make_unique<CTestEffect>("second", secondState);
    second->failInit = true;
    REQUIRE(chain->AddEffect(first.get()));
    first.release();
    REQUIRE(chain->AddEffect(second.get()));
    auto* registered = second.release();
    auto input = MakeInput();
    CPcmDataBuf* out = nullptr;

    CHECK_FALSE(chain->Process(input.get(), out, false));
    CHECK(out == nullptr);
    CHECK(firstState.processCount == 0);
    CHECK(firstState.releaseCount == 1);
    CHECK(secondState.releaseCount == 1);

    registered->failInit = false;
    registered->failProcess = true;
    CHECK_FALSE(chain->Process(input.get(), out, false));
    CHECK(out == nullptr);
    CHECK(firstState.processCount == 1);
    CHECK(firstState.releaseCount == 2);
    CHECK(secondState.releaseCount == 2);

    chain->RemoveEffect("second");
    REQUIRE(chain->Process(input.get(), out, false));
    PcmBuffer output(out);
    REQUIRE(output);
    CHECK(output->DataBuf()[0] == 5);
}

TEST_CASE("Equalizer accepts only interleaved Float32 and retains in-place output", "[player][audioeffects][equalizer]")
{
    auto equalizer = CreateEqualizerEffect();
    AudioFormat outFmt = OUTPUT_FORMAT;
    CHECK_FALSE(equalizer->Init(INPUT_FORMAT, outFmt));

    auto planarFmt = EQUALIZER_FORMAT;
    planarFmt.format = AudioDataFormat::Float32P;
    CHECK_FALSE(equalizer->Init(planarFmt, outFmt));

    auto invalidFmt = EQUALIZER_FORMAT;
    invalidFmt.blockAlign = sizeof(float);
    CHECK_FALSE(equalizer->Init(invalidFmt, outFmt));
    CHECK(IsSameAudioFormat(&outFmt, &OUTPUT_FORMAT));

    REQUIRE(equalizer->Init(EQUALIZER_FORMAT, outFmt));
    CHECK(IsSameAudioFormat(&outFmt, &EQUALIZER_FORMAT));
    PcmBuffer input(CreatePcmDataBuf(EQUALIZER_FORMAT, 1));
    auto* samples = reinterpret_cast<float*>(input->DataBuf());
    samples[0] = 1.25f;
    samples[1] = -0.5f;

    CPcmDataBuf* out = nullptr;
    CHECK_FALSE(equalizer->Process(nullptr, out, false));
    REQUIRE(equalizer->Process(input.get(), out, false));
    REQUIRE(out == input.get());
    PcmBuffer output(out);
    auto* probe = out;
    CHECK(ReferencePcmDataBuf(probe) == 3);
    DestroyPcmDataBuf(probe);
    input.reset();
    CHECK(samples[0] == 1.25f);
    CHECK(samples[1] == -0.5f);
}

TEST_CASE("Equalizer maintains independent channel and instance history and resets on flush",
    "[player][audioeffects][equalizer]")
{
    auto equalizer = CreateEqualizerEffect();
    auto other = CreateEqualizerEffect();
    REQUIRE(equalizer->SetBandGain(5, 6.0f));
    REQUIRE(other->SetBandGain(5, 6.0f));
    AudioFormat outFmt{};
    REQUIRE(equalizer->Init(EQUALIZER_FORMAT, outFmt));
    REQUIRE(other->Init(EQUALIZER_FORMAT, outFmt));

    PcmBuffer input(CreatePcmDataBuf(EQUALIZER_FORMAT, 1));
    auto* samples = reinterpret_cast<float*>(input->DataBuf());
    samples[0] = 0.5f;
    samples[1] = 0.0f;
    CPcmDataBuf* out = nullptr;
    REQUIRE(equalizer->Process(input.get(), out, false));
    CHECK(samples[0] > 0.5f);
    CHECK(samples[1] == 0.0f);
    DestroyPcmDataBuf(out);

    samples[0] = 0.0f;
    REQUIRE(other->Process(input.get(), out, false));
    CHECK(samples[0] == 0.0f);
    DestroyPcmDataBuf(out);

    REQUIRE(equalizer->Process(input.get(), out, false));
    CHECK(samples[0] > 0.0f);
    CHECK(samples[1] == 0.0f);
    DestroyPcmDataBuf(out);

    REQUIRE(equalizer->Process(nullptr, out, true));
    CHECK(out == nullptr);
    samples[0] = 0.0f;
    REQUIRE(equalizer->Process(input.get(), out, true));
    CHECK(samples[0] == 0.0f);
    DestroyPcmDataBuf(out);

    REQUIRE(equalizer->Release());
    CHECK_FALSE(equalizer->Process(input.get(), out, false));
    CHECK(out == nullptr);
}

TEST_CASE("Equalizer boosts the selected frequency at the input rate through the effect chain",
    "[player][audioeffects][equalizer]")
{
    auto chain = CreateEffects();
    auto equalizer = CreateEqualizerEffect();
    // +6.02 dB at 1 kHz doubles that band in steady state.
    REQUIRE(equalizer->SetBandGain(5, 6.0206f));
    REQUIRE(chain->AddEffect(equalizer.get()));
    equalizer.release();

    constexpr uint32_t FRAMES = 1024;
    constexpr double PHASE_STEP = 2.0 * std::numbers::pi * 1000.0 / EQUALIZER_FORMAT.sampleRate;
    PcmBuffer input(CreatePcmDataBuf(EQUALIZER_FORMAT, FRAMES));
    auto* samples = reinterpret_cast<float*>(input->DataBuf());
    for (uint32_t frame = 0; frame < FRAMES; ++frame) {
        const auto sample = static_cast<float>(0.25 * std::sin(PHASE_STEP * frame));
        samples[frame * 2] = sample;
        samples[frame * 2 + 1] = sample;
    }

    CPcmDataBuf* out = nullptr;
    REQUIRE(chain->Process(input.get(), out, true));
    PcmBuffer output(out);
    REQUIRE(output.get() == input.get());
    auto* probe = out;
    CHECK(ReferencePcmDataBuf(probe) == 3);
    DestroyPcmDataBuf(probe);

    // Check both channels at a positive peak after the filter has settled.
    constexpr uint32_t PEAK_FRAME = 1000;
    CHECK(std::abs(samples[PEAK_FRAME * 2] - 0.5f) < 0.001f);
    CHECK(std::abs(samples[PEAK_FRAME * 2 + 1] - 0.5f) < 0.001f);
}

TEST_CASE("Resample negotiates the configured PCM format and uses the default channel mix",
    "[player][audioeffects][resample]")
{
    constexpr AudioFormat STEREO{AudioDataFormat::PCM_S16, 2,
        CHANNEL_FRONT_LEFT | CHANNEL_FRONT_RIGHT, 48000, 16, 4};
    constexpr AudioFormat MONO{AudioDataFormat::Float32, 1, CHANNEL_FRONT_CENTER, 48000, 32, 4};
    auto resample = CreateResampleEffect();
    AudioFormat outFmt = OUTPUT_FORMAT;
    CHECK_FALSE(resample->Init(STEREO, outFmt));
    auto invalid = MONO;
    invalid.blockAlign = 2;
    resample->SetOutFormat(invalid);
    CHECK_FALSE(resample->Init(STEREO, outFmt));
    CHECK(IsSameAudioFormat(&outFmt, &OUTPUT_FORMAT));
    resample->SetOutFormat(MONO);
    REQUIRE(resample->Init(STEREO, outFmt));
    CHECK(IsSameAudioFormat(&outFmt, &MONO));

    auto wrongInput = MakeInput();
    CPcmDataBuf* out = nullptr;
    CHECK_FALSE(resample->Process(wrongInput.get(), out, false));
    CHECK(out == nullptr);
    REQUIRE(resample->Release());

    auto chain = CreateEffects();
    chain->SetOutFormat(MONO);
    REQUIRE(chain->AddEffect(resample.get()));
    resample.release();

    constexpr std::array<int16_t, 4> SAMPLES{8192, 8192, 8192, -8192};
    PcmBuffer input(CreatePcmDataBuf(STEREO, 2));
    std::memcpy(input->DataBuf(), SAMPLES.data(), sizeof(SAMPLES));
    REQUIRE(chain->Process(input.get(), out, true));
    PcmBuffer output(out);
    REQUIRE(output);
    REQUIRE(output->Frames() == 2);
    CHECK(IsSameAudioFormat(&output->PcmFormat(), &MONO));
    const auto* samples = reinterpret_cast<const float*>(output->DataBuf());
    CHECK(samples[0] > 0.20f);
    CHECK(std::abs(samples[1]) < 0.0001f);
}

TEST_CASE("Resample drains all produced frames into the final buffer and can process another batch",
    "[player][audioeffects][resample]")
{
    constexpr AudioFormat INPUT{AudioDataFormat::Float32, 1, CHANNEL_FRONT_CENTER, 48000, 32, 4};
    constexpr AudioFormat OUTPUT{AudioDataFormat::Float32, 1, CHANNEL_FRONT_CENTER, 44100, 32, 4};
    constexpr uint32_t HALF_BATCH = 480;
    auto resample = CreateResampleEffect();
    resample->SetOutFormat(OUTPUT);
    AudioFormat outFmt{};
    REQUIRE(resample->Init(INPUT, outFmt));

    PcmBuffer input(CreatePcmDataBuf(INPUT, HALF_BATCH * 2));
    auto* samples = reinterpret_cast<float*>(input->DataBuf());
    for (uint32_t frame = 0; frame < input->Frames(); ++frame) {
        samples[frame] = static_cast<float>(0.25 * std::sin(frame * 0.07));
    }
    CPcmDataBuf* out = nullptr;
    REQUIRE(resample->Process(input.get(), out, true));
    PcmBuffer complete(out);
    REQUIRE(complete);
    CHECK(complete->Frames() == 882);
    auto* expected = reinterpret_cast<const float*>(complete->DataBuf());

    PcmBuffer first(CreatePcmDataBuf(INPUT, HALF_BATCH));
    PcmBuffer last(CreatePcmDataBuf(INPUT, HALF_BATCH));
    std::memcpy(first->DataBuf(), samples, HALF_BATCH * sizeof(float));
    std::memcpy(last->DataBuf(), samples + HALF_BATCH, HALF_BATCH * sizeof(float));

    for (const bool flushWithInput : {true, false}) {
        std::vector<float> actual;
        auto process = [&](CPcmDataBuf* buffer, bool flush) {
            CPcmDataBuf* chunk = nullptr;
            REQUIRE(resample->Process(buffer, chunk, flush));
            PcmBuffer output(chunk);
            REQUIRE(output);
            CHECK(IsSameAudioFormat(&output->PcmFormat(), &OUTPUT));
            const auto* frames = reinterpret_cast<const float*>(output->DataBuf());
            actual.insert(actual.end(), frames, frames + output->Frames());
        };

        process(first.get(), false);
        CHECK(actual.size() < 441);
        process(last.get(), flushWithInput);
        if (!flushWithInput) {
            CHECK(actual.size() < complete->Frames());
            process(nullptr, true);
        }
        REQUIRE(actual.size() == complete->Frames());
        CHECK(std::equal(actual.begin(), actual.end(), expected,
            [](float actualSample, float expectedSample) {
                return std::abs(actualSample - expectedSample) < 0.000001f;
            }));

        out = nullptr;
        REQUIRE(resample->Process(nullptr, out, true));
        CHECK(out == nullptr);
    }
}

TEST_CASE("Resample preserves planar channel order when converting packed 24-bit PCM",
    "[player][audioeffects][resample]")
{
    constexpr AudioFormat INPUT{AudioDataFormat::PCM_S24, 2,
        CHANNEL_FRONT_LEFT | CHANNEL_FRONT_RIGHT, 48000, 24, 6};
    constexpr AudioFormat OUTPUT{AudioDataFormat::PCM_S24P, 2,
        CHANNEL_FRONT_LEFT | CHANNEL_FRONT_RIGHT, 48000, 24, 6};
    constexpr std::array<uint8_t, 12> INTERLEAVED{
        0x12, 0x34, 0x56, 0xfe, 0xdc, 0xba,
        0x42, 0x01, 0x00, 0x00, 0x00, 0x80};
    constexpr std::array<uint8_t, 12> PLANAR{
        0x12, 0x34, 0x56, 0x42, 0x01, 0x00,
        0xfe, 0xdc, 0xba, 0x00, 0x00, 0x80};

    auto resample = CreateResampleEffect();
    resample->SetOutFormat(OUTPUT);
    AudioFormat outFmt{};
    REQUIRE(resample->Init(INPUT, outFmt));
    PcmBuffer input(CreatePcmDataBuf(INPUT, 2));
    std::memcpy(input->DataBuf(), INTERLEAVED.data(), INTERLEAVED.size());
    CPcmDataBuf* out = nullptr;
    REQUIRE(resample->Process(input.get(), out, true));
    PcmBuffer output(out);
    REQUIRE(output);
    REQUIRE(output->Frames() == 2);
    CHECK(std::equal(PLANAR.begin(), PLANAR.end(), output->DataBuf()));
}

TEST_CASE("Resample flushes a batch shorter than the resampling filter",
    "[player][audioeffects][resample]")
{
    constexpr AudioFormat INPUT{AudioDataFormat::Float32, 1, CHANNEL_FRONT_CENTER, 48000, 32, 4};
    constexpr AudioFormat OUTPUT{AudioDataFormat::Float32, 1, CHANNEL_FRONT_CENTER, 8000, 32, 4};
    auto resample = CreateResampleEffect();
    resample->SetOutFormat(OUTPUT);
    AudioFormat outFmt{};
    REQUIRE(resample->Init(INPUT, outFmt));

    PcmBuffer input(CreatePcmDataBuf(INPUT, 4));
    std::fill_n(reinterpret_cast<float*>(input->DataBuf()), input->Frames(), 0.25f);
    CPcmDataBuf* out = nullptr;
    REQUIRE(resample->Process(input.get(), out, false));
    REQUIRE(out == nullptr);
    REQUIRE(resample->Process(input.get(), out, false));
    REQUIRE(out == nullptr);
    REQUIRE(resample->Process(nullptr, out, true));
    PcmBuffer output(out);
    REQUIRE(output);
    REQUIRE(output->Frames() == 2);
    const auto* samples = reinterpret_cast<const float*>(output->DataBuf());
    CHECK(samples[0] > 0.1f);
    CHECK(samples[1] > 0.1f);
}
