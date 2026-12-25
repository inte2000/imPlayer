#include <catch2/catch_test_macros.hpp>

#include <memory>
#include <utility>

#include "AudioEffects.h"

namespace {

constexpr AudioFormat INPUT_FORMAT{AudioDataFormat::PCM_U8, 1, CHANNEL_FRONT_CENTER, 8000, 8, 1};
constexpr AudioFormat OUTPUT_FORMAT{AudioDataFormat::PCM_U8, 1, CHANNEL_FRONT_CENTER, 16000, 8, 1};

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
            outBuf = inBuf;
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
