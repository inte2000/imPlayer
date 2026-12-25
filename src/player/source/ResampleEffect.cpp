#include <algorithm>
#include <climits>
#include <cstring>
#include <utility>
#include <vector>

extern "C" {
#include <libavutil/mathematics.h>
#include <libswresample/swresample.h>
}

#include "ResampleEffect.h"
#include "ScopeGuard.h"

namespace {

enum class PcmStorage { Native, Signed8, Packed24, Padded24 };

struct PcmSampleFormat
{
    AVSampleFormat avFormat;
    PcmStorage storage = PcmStorage::Native;

    std::size_t StorageBytes() const
    {
        return storage == PcmStorage::Packed24 ? 3 : av_get_bytes_per_sample(avFormat);
    }
};

PcmSampleFormat GetSampleFormat(AudioDataFormat format)
{
    using enum AudioDataFormat;
    switch (format) {
    case PCM_U8:      return {AV_SAMPLE_FMT_U8};
    case PCM_S8:      return {AV_SAMPLE_FMT_U8, PcmStorage::Signed8};
    case PCM_S16:     return {AV_SAMPLE_FMT_S16};
    case PCM_S24:     return {AV_SAMPLE_FMT_S32, PcmStorage::Packed24};
    case PCM_S24_32:  return {AV_SAMPLE_FMT_S32, PcmStorage::Padded24};
    case PCM_S32:     return {AV_SAMPLE_FMT_S32};
    case PCM_64:      return {AV_SAMPLE_FMT_S64};
    case Float32:     return {AV_SAMPLE_FMT_FLT};
    case Float64:     return {AV_SAMPLE_FMT_DBL};
    case PCM_U8P:     return {AV_SAMPLE_FMT_U8P};
    case PCM_S8P:     return {AV_SAMPLE_FMT_U8P, PcmStorage::Signed8};
    case PCM_S16P:    return {AV_SAMPLE_FMT_S16P};
    case PCM_S24P:    return {AV_SAMPLE_FMT_S32P, PcmStorage::Packed24};
    case PCM_S24_32P: return {AV_SAMPLE_FMT_S32P, PcmStorage::Padded24};
    case PCM_S32P:    return {AV_SAMPLE_FMT_S32P};
    case PCM_64P:     return {AV_SAMPLE_FMT_S64P};
    case Float32P:    return {AV_SAMPLE_FMT_FLTP};
    case Float64P:    return {AV_SAMPLE_FMT_DBLP};
    default:         return {AV_SAMPLE_FMT_NONE};
    }
}

bool IsValidFormat(const AudioFormat& format, PcmSampleFormat sampleFormat)
{
    return sampleFormat.avFormat != AV_SAMPLE_FMT_NONE &&
        format.sampleRate != 0 && format.sampleRate <= INT_MAX &&
        format.numChannels != 0 && format.numChannels <= INT_MAX &&
        format.blockAlign == sampleFormat.StorageBytes() * uint64_t{format.numChannels} &&
        (format.bitsPerSample == sampleFormat.StorageBytes() * CHAR_BIT ||
            (sampleFormat.storage == PcmStorage::Padded24 && format.bitsPerSample == 24));
}

const uint8_t* PrepareInput(const CPcmDataBuf& input, PcmStorage storage,
    std::vector<uint8_t>& scratch)
{
    const auto* data = input.DataBuf();
    const auto samples = static_cast<std::size_t>(input.Frames()) * input.PcmFormat().numChannels;
    switch (storage) {
    case PcmStorage::Signed8:
        scratch.resize(samples);
        for (std::size_t sample = 0; sample < samples; ++sample) {
            scratch[sample] = data[sample] ^ 0x80;
        }
        return scratch.data();
    case PcmStorage::Packed24:
        // 将小端 24 位 PCM 左对齐到 libswresample 使用的 32 位容器。
        scratch.resize(samples * 4);
        for (std::size_t sample = 0; sample < samples; ++sample) {
            std::memcpy(scratch.data() + sample * 4 + 1, data + sample * 3, 3);
        }
        return scratch.data();
    default:
        return data;
    }
}

void CopyOutput(uint8_t* output, const uint8_t* data, std::size_t samples,
    PcmSampleFormat sampleFormat)
{
    switch (sampleFormat.storage) {
    case PcmStorage::Signed8:
        for (std::size_t sample = 0; sample < samples; ++sample) {
            output[sample] = data[sample] ^ 0x80;
        }
        break;
    case PcmStorage::Packed24:
        for (std::size_t sample = 0; sample < samples; ++sample) {
            std::memcpy(output + sample * 3, data + sample * 4 + 1, 3);
        }
        break;
    case PcmStorage::Padded24:
        for (std::size_t sample = 0; sample < samples; ++sample) {
            output[sample * 4] = 0;
            std::memcpy(output + sample * 4 + 1, data + sample * 4 + 1, 3);
        }
        break;
    default:
        std::memcpy(output, data, samples * sampleFormat.StorageBytes());
        break;
    }
}

} // namespace

CResampleEffect::~CResampleEffect()
{
    Release();
}

void CResampleEffect::SetOutFormat(const AudioFormat& outFmt) noexcept
{
    if (!IsSameAudioFormat(&m_outFmt, &outFmt)) {
        Release();
        m_outFmt = outFmt;
    }
}

std::string CResampleEffect::GetName()
{
    return "Resample";
}

bool CResampleEffect::Init(const AudioFormat& inFmt, AudioFormat& outFmt)
{
    Release();
    const auto inSampleFormat = GetSampleFormat(inFmt.format);
    const auto outSampleFormat = GetSampleFormat(m_outFmt.format);
    if (!IsValidFormat(inFmt, inSampleFormat) || !IsValidFormat(m_outFmt, outSampleFormat)) {
        return false;
    }

    AVChannelLayout inLayout{};
    AVChannelLayout outLayout{};
    av_channel_layout_default(&inLayout, static_cast<int>(inFmt.numChannels));
    av_channel_layout_default(&outLayout, static_cast<int>(m_outFmt.numChannels));
    const int result = swr_alloc_set_opts2(&m_swr,
        &outLayout, outSampleFormat.avFormat, static_cast<int>(m_outFmt.sampleRate),
        &inLayout, inSampleFormat.avFormat, static_cast<int>(inFmt.sampleRate), 0, nullptr);
    av_channel_layout_uninit(&inLayout);
    av_channel_layout_uninit(&outLayout);
    if (result < 0 || swr_init(m_swr) < 0) {
        Release();
        return false;
    }

    m_inFmt = inFmt;
    outFmt = m_outFmt;
    return true;
}

bool CResampleEffect::Process(CPcmDataBuf* inBuf, CPcmDataBuf*& outBuf, bool bFlush)
{
    if (outBuf || !m_swr || (!inBuf && !bFlush) ||
        (inBuf && !IsSameAudioFormat(&inBuf->PcmFormat(), &m_inFmt))) {
        return false;
    }
    const uint32_t inputFrames = inBuf ? inBuf->Frames() : 0;
    if (inputFrames > INT_MAX) {
        return false;
    }
    if (inputFrames == 0 && !bFlush) {
        return true;
    }

    // 转换失败后不能继续使用可能已消耗部分输入的 SWR 上下文。
    auto resetOnError = MakeGuard([this]() noexcept { Release(); });
    const auto outSampleFormat = GetSampleFormat(m_outFmt.format);
    const auto outPlaneCount = av_sample_fmt_is_planar(outSampleFormat.avFormat) ? m_outFmt.numChannels : 1u;
    const auto samplesPerPlaneFrame = m_outFmt.numChannels / outPlaneCount;
    const auto outPlaneStride = samplesPerPlaneFrame *
        static_cast<std::size_t>(av_get_bytes_per_sample(outSampleFormat.avFormat));
    std::vector<std::vector<uint8_t>> outputPlanes(outPlaneCount);
    std::vector<uint8_t*> outputPointers(outPlaneCount);
    uint32_t outputFrames = 0;

    auto convert = [&](const uint8_t* const* input, int frames, int maxOutputFrames = INT_MAX) {
        const int bound = swr_get_out_samples(m_swr, frames);
        if (bound < 0) {
            return bound;
        }
        const int capacity = std::clamp(bound, 1, maxOutputFrames);
        if (av_samples_get_buffer_size(nullptr, static_cast<int>(m_outFmt.numChannels),
                capacity, outSampleFormat.avFormat, 1) < 0 ||
            static_cast<uint32_t>(capacity) > UINT32_MAX - outputFrames ||
            uint64_t{outputFrames} + capacity > SIZE_MAX / outPlaneStride) {
            return -1;
        }
        const auto offset = static_cast<std::size_t>(outputFrames) * outPlaneStride;
        for (uint32_t plane = 0; plane < outPlaneCount; ++plane) {
            outputPlanes[plane].resize(offset + static_cast<std::size_t>(capacity) * outPlaneStride);
            outputPointers[plane] = outputPlanes[plane].data() + offset;
        }
        const int converted = swr_convert(m_swr, outputPointers.data(), capacity, input, frames);
        if (converted > 0) {
            outputFrames += static_cast<uint32_t>(converted);
        }
        return converted;
    };

    if (inputFrames != 0) {
        const auto inSampleFormat = GetSampleFormat(m_inFmt.format);
        const int inputBytes = av_samples_get_buffer_size(nullptr, static_cast<int>(m_inFmt.numChannels),
            static_cast<int>(inputFrames), inSampleFormat.avFormat, 1);
        if (inputBytes < 0) {
            return false;
        }
        const auto inPlaneCount = av_sample_fmt_is_planar(inSampleFormat.avFormat) ? m_inFmt.numChannels : 1u;
        std::vector<uint8_t> inputScratch;
        const auto* input = PrepareInput(*inBuf, inSampleFormat.storage, inputScratch);
        std::vector<const uint8_t*> inputPointers(inPlaneCount);
        for (uint32_t plane = 0; plane < inPlaneCount; ++plane) {
            inputPointers[plane] = input + plane * (static_cast<std::size_t>(inputBytes) / inPlaneCount);
        }
        if (convert(inputPointers.data(), static_cast<int>(inputFrames)) < 0) {
            return false;
        }
    }

    if (bFlush) {
        // 用两种采样率的公倍数计量延迟，避免提前舍入剩余帧数。
        const auto delayBase = static_cast<int64_t>(m_inFmt.sampleRate) * m_outFmt.sampleRate;
        const auto pendingFrames = av_rescale_rnd(swr_get_delay(m_swr, delayBase),
            1, m_inFmt.sampleRate, AV_ROUND_UP);
        const auto framesBeforeFlush = outputFrames;
        int converted;
        do {
            converted = convert(nullptr, 0);
        } while (converted > 0);
        if (converted < 0) {
            return false;
        }

        const auto missingFrames = pendingFrames - (outputFrames - framesBeforeFlush);
        if (missingFrames > 0) {
            // 极短批次的常规 flush 可能无法填满默认滤波器。补静音推进滤波，
            // 只取原始输入时长内的帧，不返回补齐部分。
            constexpr int FILTER_PADDING = 64;
            const auto padding = av_rescale_rnd(FILTER_PADDING,
                std::max(m_inFmt.sampleRate, m_outFmt.sampleRate), m_outFmt.sampleRate, AV_ROUND_UP);
            if (missingFrames > INT_MAX || padding > INT_MAX ||
                swr_inject_silence(m_swr, static_cast<int>(padding)) < 0 ||
                convert(nullptr, 0, static_cast<int>(missingFrames)) != missingFrames) {
                return false;
            }
        }

        // 使下一批输入从干净的滤波状态开始，同时保留同一组格式。
        swr_close(m_swr);
        if (swr_init(m_swr) < 0) {
            return false;
        }
    }

    if (outputFrames != 0) {
        const auto samplesPerPlane = static_cast<std::size_t>(outputFrames) * samplesPerPlaneFrame;
        const auto planeBytes = samplesPerPlane * outSampleFormat.StorageBytes();
        auto* output = CreatePcmDataBuf(m_outFmt, outputFrames);
        for (uint32_t plane = 0; plane < outPlaneCount; ++plane) {
            CopyOutput(output->DataBuf() + plane * planeBytes, outputPlanes[plane].data(),
                samplesPerPlane, outSampleFormat);
        }
        outBuf = output;
    }
    resetOnError.Dismiss();
    return true;
}

bool CResampleEffect::Release() noexcept
{
    swr_free(&m_swr);
    m_inFmt = {};
    return true;
}

std::unique_ptr<CResampleEffect> CreateResampleEffect()
{
    return std::make_unique<CResampleEffect>();
}
