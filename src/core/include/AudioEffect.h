#pragma once

#include <string>

#include "PcmDataBuf.h"

struct AudioEffect
{
    virtual ~AudioEffect() = default;
    virtual std::string GetName() = 0;

    // outFmt 初始为期望格式；成功时填写实际输出格式。
    virtual bool Init(const AudioFormat& inFmt, AudioFormat& outFmt) = 0;

    // inBuf 为借用引用；仅在 bFlush 为 true 时可以为空。outBuf 进入时为空。
    // 成功时可返回 nullptr（暂无输出），否则转移一个引用；返回原输入时也须增加引用。
    // 返回 false 或抛出异常时，必须保持 outBuf 为空。
    virtual bool Process(CPcmDataBuf* inBuf, CPcmDataBuf*& outBuf, bool bFlush) = 0;

    // 清理一次 Init 尝试的状态（包括 Init 失败），不销毁对象，也不得抛出异常。
    virtual bool Release() = 0;
};
