#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

#include "EqualizerEffect.h"
#include "iir.h"

static_assert(CEqualizerEffect::BAND_COUNT == EQ_BAND_COUNT);

struct CEqualizerEffect::CImpl
{
    AudioFormat format{};
    std::array<sIIRCoefficients, BAND_COUNT> coefficients{};
    std::array<double, BAND_COUNT> gains{};
    std::vector<sIIRChannel> history;
};

CEqualizerEffect::CEqualizerEffect() : m_impl(std::make_unique<CImpl>())
{
}

CEqualizerEffect::~CEqualizerEffect() = default;

std::string CEqualizerEffect::GetName()
{
    return "Equalizer";
}

bool CEqualizerEffect::Init(const AudioFormat& inFmt, AudioFormat& outFmt)
{
    Release();
    if (inFmt.format != AudioDataFormat::Float32 || inFmt.bitsPerSample != 32 ||
        inFmt.sampleRate == 0 || inFmt.numChannels == 0 ||
        inFmt.blockAlign != static_cast<uint64_t>(inFmt.numChannels) * sizeof(float)) {
        return false;
    }

    m_impl->history.resize(inFmt.numChannels);
    eq_init_iir(m_impl->coefficients.data(), inFmt.sampleRate);
    m_impl->format = inFmt;
    outFmt = inFmt;
    return true;
}

bool CEqualizerEffect::Process(CPcmDataBuf* inBuf, CPcmDataBuf*& outBuf, bool bFlush)
{
    if (outBuf != nullptr) {
        return false;
    }
    if (inBuf != nullptr) {
        if (!IsSameAudioFormat(&inBuf->PcmFormat(), &m_impl->format) || m_impl->history.empty()) {
            return false;
        }
        eq_iir(reinterpret_cast<float*>(inBuf->DataBuf()), inBuf->Frames(),
            m_impl->format.numChannels, m_impl->coefficients.data(), m_impl->gains.data(),
            m_impl->history.data());
        ReferencePcmDataBuf(inBuf);
        outBuf = inBuf;
    }
    if (bFlush) {
        std::ranges::fill(m_impl->history, sIIRChannel{});
    }
    return inBuf != nullptr || bFlush;
}

bool CEqualizerEffect::Release() noexcept
{
    m_impl->history.clear();
    m_impl->format = {};
    return true;
}

bool CEqualizerEffect::SetBandGain(std::size_t band, float gainDb) noexcept
{
    if (band >= BAND_COUNT || !std::isfinite(gainDb) || gainDb < -12.0f || gainDb > 12.0f) {
        return false;
    }

    // IIR 输出是叠加到原始 PCM 上的，因此 0 dB 对应滤波分量为零。
    m_impl->gains[band] = std::expm1(static_cast<double>(gainDb) * (std::log(10.0) / 20.0));
    if (gainDb == 0.0f) {
        for (auto& channel : m_impl->history) {
            channel.bands[band] = {};
        }
    }
    return true;
}

std::unique_ptr<CEqualizerEffect> CreateEqualizerEffect()
{
    return std::make_unique<CEqualizerEffect>();
}
