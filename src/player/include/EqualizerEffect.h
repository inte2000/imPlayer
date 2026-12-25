#pragma once

#include <cstddef>
#include <memory>

#include "AudioEffect.h"

class CEqualizerEffect final : public AudioEffect
{
public:
    static constexpr std::size_t BAND_COUNT = 10;

    CEqualizerEffect();
    ~CEqualizerEffect() override;

    std::string GetName() override;
    bool Init(const AudioFormat& inFmt, AudioFormat& outFmt) override;
    bool Process(CPcmDataBuf* inBuf, CPcmDataBuf*& outBuf, bool bFlush) override;
    bool Release() noexcept override;

    // 频段从低到高为 31、62、125、250、500、1000、2000、4000、8000、16000 Hz。
    // 默认 0 dB，可设为 -12 至 +12 dB；请在 Process 调用之间设置。
    bool SetBandGain(std::size_t band, float gainDb) noexcept;

private:
    struct CImpl;
    std::unique_ptr<CImpl> m_impl;
};

std::unique_ptr<CEqualizerEffect> CreateEqualizerEffect();
