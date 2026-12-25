#include <cassert>
#include <limits>
#include <new>
#include <stdexcept>

#include "PcmDataBuf.h"

CPcmDataBuf::CPcmDataBuf(const AudioFormat& fmt, uint32_t frames)
    : m_pcmFmt(fmt), m_frames(frames), m_refCount(1)
{
    if (fmt.blockAlign == 0) {
        throw std::invalid_argument("PCM block alignment must be nonzero");
    }
    if (frames > (std::numeric_limits<std::size_t>::max)() / fmt.blockAlign) {
        throw std::bad_array_new_length();
    }
    m_data = std::make_unique_for_overwrite<uint8_t[]>(
        static_cast<std::size_t>(frames) * fmt.blockAlign);
}

CPcmDataBuf* CreatePcmDataBuf(const AudioFormat& fmt, uint32_t frames)
{
    return new CPcmDataBuf(fmt, frames);
}

void DestroyPcmDataBuf(CPcmDataBuf*& bufObj)
{
    if (bufObj == nullptr) {
        return;
    }

    auto* buffer = bufObj;
    bufObj = nullptr;
    if (--buffer->m_refCount == 0) {
        delete buffer;
    }
}

uint32_t ReferencePcmDataBuf(CPcmDataBuf* bufObj)
{
    assert(bufObj != nullptr);
    assert(bufObj->m_refCount < (std::numeric_limits<uint32_t>::max)());
    return ++bufObj->m_refCount;
}
