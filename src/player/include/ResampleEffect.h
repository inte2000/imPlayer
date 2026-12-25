#pragma once

#include <memory>

#include "AudioEffect.h"

struct SwrContext;

class CResampleEffect final : public AudioEffect
{
public:
    CResampleEffect() = default;
    ~CResampleEffect() override;
    CResampleEffect(const CResampleEffect&) = delete;
    CResampleEffect& operator=(const CResampleEffect&) = delete;

    // 在 Init 前指定输出格式。更改格式后需要重新调用 Init。
    void SetOutFormat(const AudioFormat& outFmt) noexcept;
    std::string GetName() override;
    bool Init(const AudioFormat& inFmt, AudioFormat& outFmt) override;
    bool Process(CPcmDataBuf* inBuf, CPcmDataBuf*& outBuf, bool bFlush) override;
    bool Release() noexcept override;

private:
    SwrContext* m_swr = nullptr;
    AudioFormat m_inFmt{};
    AudioFormat m_outFmt{};
};

std::unique_ptr<CResampleEffect> CreateResampleEffect();
