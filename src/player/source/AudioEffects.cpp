#include <algorithm>
#include <utility>

#include "AudioEffects.h"

namespace {

void ReleaseBuffer(CPcmDataBuf* buf)
{
    DestroyPcmDataBuf(buf);
}

} // namespace

CAudioEffects::~CAudioEffects()
{
    Reset();
}

bool CAudioEffects::AddEffect(AudioEffect* eff)
{
    if (eff == nullptr) {
        return false;
    }
    auto name = eff->GetName();
    if (name.empty() || std::ranges::any_of(m_effects, [&](const EffectEntry& entry) {
        return entry.name == name || entry.effect.get() == eff;
    })) {
        return false;
    }

    m_effects.push_back({std::move(name), nullptr});
    Reset();
    m_effects.back().effect.reset(eff);
    return true;
}

AudioEffect* CAudioEffects::GetEffect(const std::string& name)
{
    return const_cast<AudioEffect*>(std::as_const(*this).GetEffect(name));
}

const AudioEffect* CAudioEffects::GetEffect(const std::string& name) const
{
    const auto entry = std::ranges::find(m_effects, name, &EffectEntry::name);
    return entry == m_effects.end() ? nullptr : entry->effect.get();
}

void CAudioEffects::RemoveEffect(const std::string& name)
{
    const auto entry = std::ranges::find(m_effects, name, &EffectEntry::name);
    if (entry != m_effects.end()) {
        Reset();
        m_effects.erase(entry);
    }
}

void CAudioEffects::RemoveAllEffects()
{
    Reset();
    m_effects.clear();
}

void CAudioEffects::SetOutFormat(const AudioFormat& outFmt)
{
    if (!m_outFmt || !IsSameAudioFormat(&*m_outFmt, &outFmt)) {
        Reset();
        m_outFmt = outFmt;
    }
}

bool CAudioEffects::Init(const AudioFormat& inFmt)
{
    AudioFormat currentFmt = inFmt;
    for (auto& entry : m_effects) {
        entry.outFmt = m_outFmt && &entry == &m_effects.back() ? *m_outFmt : currentFmt;
        ++m_initializedCount;
        if (!entry.effect->Init(currentFmt, entry.outFmt)) {
            return false;
        }
        currentFmt = entry.outFmt;
    }
    m_inFmt = inFmt;
    return !m_outFmt || IsSameAudioFormat(&currentFmt, &*m_outFmt);
}

void CAudioEffects::Reset() noexcept
{
    while (m_initializedCount != 0) {
        m_effects[--m_initializedCount].effect->Release();
    }
}

bool CAudioEffects::Process(CPcmDataBuf* inBuf, CPcmDataBuf*& outBuf, bool bFlush)
{
    if (outBuf != nullptr || (inBuf == nullptr && !bFlush)) {
        return false;
    }

    try {
        if (inBuf != nullptr &&
            (m_initializedCount == 0 || !IsSameAudioFormat(&m_inFmt, &inBuf->PcmFormat()))) {
            Reset();
            if (!Init(inBuf->PcmFormat())) {
                Reset();
                return false;
            }
        } else if (m_initializedCount == 0 && inBuf == nullptr) {
            return true;
        }

        if (ProcessChain(inBuf, outBuf, bFlush)) {
            return true;
        }
    } catch (...) {
        Reset();
        throw;
    }
    Reset();
    return false;
}

bool CAudioEffects::ProcessChain(CPcmDataBuf* inBuf, CPcmDataBuf*& outBuf, bool bFlush)
{
    std::unique_ptr<CPcmDataBuf, decltype(&ReleaseBuffer)> current(inBuf, ReleaseBuffer);
    if (inBuf != nullptr) {
        ReferencePcmDataBuf(inBuf);
    }

    for (auto& entry : m_effects) {
        if (!current && !bFlush) {
            break;
        }
        CPcmDataBuf* next = nullptr;
        const bool ok = entry.effect->Process(current.get(), next, bFlush);
        if (next != current.get()) {
            current.reset(next);
        }
        if (!ok || (current && !IsSameAudioFormat(&current->PcmFormat(), &entry.outFmt))) {
            return false;
        }
    }
    outBuf = current.release();
    return true;
}

std::unique_ptr<CAudioEffects> CreateEffects()
{
    return std::make_unique<CAudioEffects>();
}
