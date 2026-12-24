# 编码器固定容量数据结构

本次仅调整编码格式、参数定义及打开参数的内存布局，不修改 `CDataStream`、
`CMediaTag` 或元数据接口。它们原有的 C++ ABI 兼容要求仍然存在。

## 数据布局

- `EncoderFormatDefine` 使用 `char desc[256]`、`char extname[64]`。
- `PluginEncodingFormatsDefine` 使用 256 项内嵌格式数组及 `count`。
- `PluginEncodingParamtersDefine` 使用 32 项内嵌参数定义数组及 `count`。
- `EncoderPluginOpen` 使用 32 项内嵌参数数组及 `count`，保留原有 `CDataStream*`。
- `EncoderParamter` 的名称为 `char[64]`，值采用带类型标记的 C 风格 `union`。
  布尔值存储为 `uint32_t`，字符串与自定义数据使用内嵌字节数组，不含动态内存。
- `EncoderParamterDefine` 的默认值、范围、候选项也使用标量、联合体和内嵌数组，
  不再通过它间接携带 `string`、`variant`、`vector` 或 `pair` 对象。
- 上述结构统一按 4 字节打包。双方必须使用相同架构和相同容量常量。

原有 C++ 构造器、getter、setter 作为模块内部便捷接口保留；它们可临时生成标准库
对象，但这些对象不是结构的数据成员，不通过插件导出接口传递。
`GetValue()`、`GetDefaultValue()`、`GetRange()`、`GetOptionValues()` 现在返回独立值，
修改时应使用相应 setter，不应保存不同临时返回值的迭代器并混用。

## 容量与校验

| 内容 | 容量常量 | 上限 |
| --- | --- | --- |
| 格式描述 | `EncoderFormatDescLimit` | 256 字节，含 NUL |
| 扩展名列表 | `EncoderFormatExtnameLimit` | 64 字节，含 NUL |
| 格式数组 | `EncoderFormatItemsLimit` | 256 项 |
| 参数名 | `EncoderParamNameLimit` | 64 字节，含 NUL |
| 参数字符串 | `EncoderParamStringLimit` | 256 字节，含 NUL |
| 自定义数据 | `EncoderParamCustomLimit` | 256 字节 |
| 参数候选项 | `EncoderParamOptionsLimit` | 64 项 |
| 参数与参数定义 | `EncoderParamItemsLimit` | 32 项 |

文本使用 UTF-8，上限按字节而非字符计算。参数字符串另有字节长度，可保留嵌入的
NUL；格式描述、扩展名和参数名不允许嵌入 NUL。超出容量明确抛出错误，不静默截断。
接收插件数据时，在访问前核对计数上限、字符串终止符、类型及数据长度。
数组仅 `[0, count)` 有效，不依赖剩余数组项是否已清零。

所有新增编码数据都可以按值复制，不存在跨 DLL 的容器分配或释放。
参数定义查询结构约 539 KiB，宿主在堆上创建它，第三方调用方也应避免在小栈上分配。

## 二进制兼容性

这三种插件参数结构的大小已改变，旧编码器插件需要重新编译。
插件必须在使用数据前校验 `size == sizeof(对应结构)`。
`EncoderAbiTests.cpp` 对标准布局、可平凡复制性、大小、对齐以及容量边界进行验证；
现有插件测试继续通过真实 DLL 验证编码、参数与资源释放。
