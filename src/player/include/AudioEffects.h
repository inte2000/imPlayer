#pragma once

#include <cstddef>
#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "AudioEffect.h"

// 按添加顺序处理；调用方负责同步。
class CAudioEffects final
{
public:
    CAudioEffects() = default;
    ~CAudioEffects();
    CAudioEffects(const CAudioEffects&) = delete;
    CAudioEffects& operator=(const CAudioEffects&) = delete;

    // 成功才接管 eff；名称必须非空且唯一。查询返回借用指针。
    bool AddEffect(AudioEffect* eff);
    AudioEffect* GetEffect(const std::string& name);
    const AudioEffect* GetEffect(const std::string& name) const;
    void RemoveEffect(const std::string& name);
    void RemoveAllEffects();

    // 指定最终格式，由效果链实现转换；无法匹配时 Process 返回 false。
    // 更改格式或链成员会丢弃当前效果状态；下次收到输入时重新初始化。
    void SetOutFormat(const AudioFormat& outFmt);

    // 不接管 inBuf。outBuf 必须初始为空；成功返回非空时，调用方拥有一次引用。
    // nullptr + bFlush 用于排出尾部数据；成功但无数据时 outBuf 保持为空。
    bool Process(CPcmDataBuf* inBuf, CPcmDataBuf*& outBuf, bool bFlush);

private:
    struct EffectEntry
    {
        std::string name;
        std::unique_ptr<AudioEffect> effect;
        AudioFormat outFmt{};
    };

    bool Init(const AudioFormat& inFmt);
    void Reset() noexcept;
    bool ProcessChain(CPcmDataBuf* inBuf, CPcmDataBuf*& outBuf, bool bFlush);

    std::vector<EffectEntry> m_effects;
    std::optional<AudioFormat> m_outFmt;
    AudioFormat m_inFmt{};
    std::size_t m_initializedCount = 0;
};

std::unique_ptr<CAudioEffects> CreateEffects();
