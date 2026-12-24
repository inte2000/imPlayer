#pragma once

#include <cstdint>
#include <memory>

#include "AudioInfo.h"

class CPcmDataBuf;

CPcmDataBuf* CreatePcmDataBuf(const AudioFormat& fmt, uint32_t frames);
// 释放调用方持有的一次引用，并将 bufObj 置空；允许传入空指针。
void DestroyPcmDataBuf(CPcmDataBuf*& bufObj);
// bufObj 必须有效；返回递增后的引用计数。
uint32_t ReferencePcmDataBuf(CPcmDataBuf* bufObj);

// 引用计数和数据访问均不提供线程同步，共享时由调用方同步。
class CPcmDataBuf final
{
public:
    CPcmDataBuf(const CPcmDataBuf&) = delete;
    CPcmDataBuf& operator=(const CPcmDataBuf&) = delete;
    CPcmDataBuf(CPcmDataBuf&&) = delete;
    CPcmDataBuf& operator=(CPcmDataBuf&&) = delete;

    uint8_t* DataBuf() const { return m_data.get(); }
    const AudioFormat& PcmFormat() const { return m_pcmFmt; }
    uint32_t Frames() const { return m_frames; }

private:
    CPcmDataBuf(const AudioFormat& fmt, uint32_t frames);
    ~CPcmDataBuf() = default;

    friend CPcmDataBuf* CreatePcmDataBuf(const AudioFormat& fmt, uint32_t frames);
    friend void DestroyPcmDataBuf(CPcmDataBuf*& bufObj);
    friend uint32_t ReferencePcmDataBuf(CPcmDataBuf* bufObj);

    std::unique_ptr<uint8_t[]> m_data;
    AudioFormat m_pcmFmt;
    uint32_t m_frames;
    uint32_t m_refCount;
};
