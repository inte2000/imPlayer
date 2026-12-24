#include <catch2/catch_test_macros.hpp>

#include <cstddef>
#include <stdexcept>
#include <type_traits>

#include "PcmDataBuf.h"

static_assert(!std::is_default_constructible_v<CPcmDataBuf>);
static_assert(!std::is_constructible_v<CPcmDataBuf, const AudioFormat&, uint32_t>);
static_assert(!std::is_destructible_v<CPcmDataBuf>);
static_assert(!std::is_copy_constructible_v<CPcmDataBuf>);
static_assert(!std::is_copy_assignable_v<CPcmDataBuf>);
static_assert(!std::is_move_constructible_v<CPcmDataBuf>);
static_assert(!std::is_move_assignable_v<CPcmDataBuf>);

TEST_CASE("CPcmDataBuf stores format and writable frame data", "[core][pcmdatabuf]")
{
    AudioFormat fmt{AudioDataFormat::PCM_S24_32, 2,
        CHANNEL_FRONT_LEFT | CHANNEL_FRONT_RIGHT, 48000, 24, 8};
    auto* buffer = CreatePcmDataBuf(fmt, 17);
    REQUIRE(buffer != nullptr);
    const CPcmDataBuf& view = *buffer;
    CHECK(view.Frames() == 17);
    CHECK(view.PcmFormat().format == fmt.format);
    CHECK(view.PcmFormat().numChannels == fmt.numChannels);
    CHECK(view.PcmFormat().chLayout == fmt.chLayout);
    CHECK(view.PcmFormat().sampleRate == fmt.sampleRate);
    CHECK(view.PcmFormat().bitsPerSample == fmt.bitsPerSample);
    CHECK(view.PcmFormat().blockAlign == fmt.blockAlign);
    fmt.sampleRate = 44100;
    CHECK(view.PcmFormat().sampleRate == 48000);

    REQUIRE(view.DataBuf() != nullptr);
    const std::size_t size = view.Frames() * view.PcmFormat().blockAlign;
    for (std::size_t i = 0; i < size; ++i) {
        view.DataBuf()[i] = static_cast<uint8_t>(i);
    }
    for (std::size_t i = 0; i < size; ++i) {
        CHECK(view.DataBuf()[i] == static_cast<uint8_t>(i));
    }

    DestroyPcmDataBuf(buffer);
    CHECK(buffer == nullptr);
}

TEST_CASE("CPcmDataBuf references retain data until last release", "[core][pcmdatabuf]")
{
    const AudioFormat fmt{AudioDataFormat::PCM_U8, 1, CHANNEL_FRONT_CENTER, 8000, 8, 1};
    auto* first = CreatePcmDataBuf(fmt, 4);
    auto* second = first;
    CHECK(ReferencePcmDataBuf(second) == 2);
    auto* third = second;
    CHECK(ReferencePcmDataBuf(third) == 3);
    first->DataBuf()[3] = 42;

    DestroyPcmDataBuf(first);
    CHECK(first == nullptr);
    CHECK(second->DataBuf()[3] == 42);
    DestroyPcmDataBuf(second);
    CHECK(second == nullptr);
    CHECK(third->DataBuf()[3] == 42);
    CHECK(ReferencePcmDataBuf(third) == 2);
    auto* fourth = third;
    DestroyPcmDataBuf(third);
    CHECK(third == nullptr);
    CHECK(fourth->Frames() == 4);
    DestroyPcmDataBuf(fourth);
    CHECK(fourth == nullptr);
    DestroyPcmDataBuf(fourth);
}

TEST_CASE("CPcmDataBuf supports empty buffers", "[core][pcmdatabuf]")
{
    const AudioFormat fmt{AudioDataFormat::Float32, 2,
        CHANNEL_FRONT_LEFT | CHANNEL_FRONT_RIGHT, 48000, 32, 8};
    auto* buffer = CreatePcmDataBuf(fmt, 0);
    CHECK(buffer->Frames() == 0);
    DestroyPcmDataBuf(buffer);
    CHECK(buffer == nullptr);
}

TEST_CASE("CPcmDataBuf rejects zero block alignment", "[core][pcmdatabuf]")
{
    const AudioFormat fmt{};
    CHECK_THROWS_AS(CreatePcmDataBuf(fmt, 1), std::invalid_argument);
}
