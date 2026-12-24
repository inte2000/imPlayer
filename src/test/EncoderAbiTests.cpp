#include <catch2/catch_test_macros.hpp>

#include <cstring>
#include <limits>
#include <memory>
#include <type_traits>

#include "oplugsdk.h"

static_assert(sizeof(EncoderFormatDefine) == 324);
static_assert(sizeof(EncoderValue) == 264);
static_assert(sizeof(EncoderParamter) == 332);
static_assert(sizeof(EncoderParamterDefine) == 17252);
static_assert(sizeof(PluginEncodingFormatsDefine) == 82952);
static_assert(sizeof(PluginEncodingParamtersDefine) == 552072);
static_assert(sizeof(EncoderPluginOpen) == 10640 + sizeof(void*));
static_assert(alignof(EncoderValue) == 4);
static_assert(alignof(EncoderParamter) == 4);
static_assert(alignof(EncoderParamterDefine) == 4);
static_assert(std::is_standard_layout_v<EncoderFormatDefine> && std::is_trivially_copyable_v<EncoderFormatDefine>);
static_assert(std::is_standard_layout_v<EncoderParamter> && std::is_trivially_copyable_v<EncoderParamter>);
static_assert(std::is_standard_layout_v<EncoderParamterDefine> && std::is_trivially_copyable_v<EncoderParamterDefine>);
static_assert(std::is_standard_layout_v<PluginEncodingFormatsDefine> && std::is_trivially_copyable_v<PluginEncodingFormatsDefine>);
static_assert(std::is_standard_layout_v<PluginEncodingParamtersDefine> && std::is_trivially_copyable_v<PluginEncodingParamtersDefine>);
static_assert(std::is_standard_layout_v<EncoderPluginOpen> && std::is_trivially_copyable_v<EncoderPluginOpen>);

TEST_CASE("Encoder fixed strings accept the maximum and reject overflow", "[encoder][abi]")
{
    const std::string description(EncoderFormatDescLimit - 1, 'd');
    const std::string extensions(EncoderFormatExtnameLimit - 1, 'e');
    EncoderFormatDefine format(StreamFormatWav, description, extensions);
    REQUIRE(ReadEncoderString(format.desc) == description);
    REQUIRE(ReadEncoderString(format.extname) == extensions);
    REQUIRE_THROWS(EncoderFormatDefine(StreamFormatWav, std::string(EncoderFormatDescLimit, 'd'), ".wav"));
    REQUIRE_THROWS(EncoderFormatDefine(StreamFormatWav, "WAV", std::string(EncoderFormatExtnameLimit, 'e')));
    EncoderParamter parameter;
    parameter.SetName(std::string(EncoderParamNameLimit - 1, 'n'));
    REQUIRE(parameter.GetName().size() == EncoderParamNameLimit - 1);
    REQUIRE_THROWS(parameter.SetName(std::string(EncoderParamNameLimit, 'n')));
    REQUIRE_THROWS(parameter.SetName(std::string("a\0b", 3)));
    parameter.SetString(std::string(EncoderParamStringLimit - 1, 's'));
    REQUIRE(parameter.GetValue<std::string>()->size() == EncoderParamStringLimit - 1);
    REQUIRE_THROWS(parameter.SetString(std::string(EncoderParamStringLimit, 's')));
    parameter.SetUnsignedInt(42);
    REQUIRE_THROWS(parameter.SetCustom(std::vector<uint8_t>(EncoderParamCustomLimit + 1)));
    REQUIRE(parameter.GetType() == EncoderParamType::UnsignedInt);
    REQUIRE(parameter.GetValue<uint32_t>() == 42);
}

TEST_CASE("Encoder union values round trip all types and survive byte copying", "[encoder][abi]")
{
    const std::vector<EncoderValueType> values{
        std::monostate{}, std::string("UTF-8 \xe4\xb8\xad\0value", 15),
        (std::numeric_limits<uint32_t>::max)(), (std::numeric_limits<int32_t>::min)(),
        true, 0.125, std::vector<uint8_t>(EncoderParamCustomLimit, 0xA5)
    };
    for (const auto& value : values) {
        const auto stored = MakeEncoderValue(value);
        REQUIRE(ReadEncoderValue(stored) == value);
        EncoderParamter parameter("value", stored.type, value);
        EncoderParamter copy;
        std::memcpy(&copy, &parameter, sizeof(copy));
        parameter.SetString("changed");
        copy.Validate();
        REQUIRE(copy.GetName() == "value");
        REQUIRE(copy.GetValue() == value);
    }
    EncoderValue malformed{};
    malformed.type = EncoderParamType::String;
    malformed.length = EncoderParamStringLimit;
    REQUIRE_THROWS(ReadEncoderValue(malformed));
    malformed.type = EncoderParamType::Custom;
    malformed.length = EncoderParamCustomLimit + 1;
    REQUIRE_THROWS(ReadEncoderValue(malformed));
    malformed.type = EncoderParamType::Bool;
    malformed.data.boolValue = 2;
    REQUIRE_THROWS(ReadEncoderValue(malformed));
    malformed.type = static_cast<EncoderParamType>(99);
    REQUIRE_THROWS(ReadEncoderValue(malformed));
}

TEST_CASE("Encoder definition fixed options and numeric ranges are preserved", "[encoder][abi]")
{
    EncoderParamterDefine definition("mode", EncoderParamType::String, std::string("default"));
    const std::vector<EncoderValueType> options(EncoderParamOptionsLimit, std::string("option"));
    definition.SetOptionValues(options);
    REQUIRE(definition.GetOptionValues() == options);
    REQUIRE_THROWS(definition.SetOptionValues(std::vector<EncoderValueType>(EncoderParamOptionsLimit + 1)));
    REQUIRE(definition.GetOptionValues() == options);
    definition.SetUnsignedIntRange(1, 10);
    REQUIRE(std::get<std::pair<uint32_t, uint32_t>>(definition.GetRange()) == std::pair<uint32_t, uint32_t>{1, 10});
    definition.SetSignedIntRange(-5, 5);
    REQUIRE(std::get<std::pair<int32_t, int32_t>>(definition.GetRange()) == std::pair<int32_t, int32_t>{-5, 5});
    definition.SetFloatRange(0.25, 0.75);
    REQUIRE(std::get<std::pair<double, double>>(definition.GetRange()) == std::pair<double, double>{0.25, 0.75});
    EncoderParamterDefine copy;
    std::memcpy(&copy, &definition, sizeof(copy));
    definition.SetDefaultValue(std::string("changed"));
    definition.SetOptionValues({});
    REQUIRE(std::get<std::string>(copy.GetDefaultValue()) == "default");
    REQUIRE(copy.GetOptionValues() == options);
    copy.ClearRange();
    REQUIRE(std::holds_alternative<std::monostate>(copy.GetRange()));
}

TEST_CASE("Encoder ABI inline arrays can be filled to capacity without shared ownership", "[encoder][abi]")
{
    auto formats = std::make_unique<PluginEncodingFormatsDefine>();
    formats->size = sizeof(*formats);
    for (uint32_t i = 0; i < EncoderFormatItemsLimit; ++i)
        formats->fmtDef[formats->count++] = EncoderFormatDefine(i + 1, "Format", ".format");
    REQUIRE(formats->count == EncoderFormatItemsLimit);
    REQUIRE(formats->fmtDef[formats->count - 1].streamFmt == EncoderFormatItemsLimit);
    auto definitions = std::make_unique<PluginEncodingParamtersDefine>();
    auto copied = std::make_unique<PluginEncodingParamtersDefine>();
    definitions->size = sizeof(*definitions);
    for (uint32_t i = 0; i < EncoderParamItemsLimit; ++i)
        definitions->paramDef[definitions->count++] = EncoderParamterDefine("value", EncoderParamType::UnsignedInt, i);
    std::memcpy(copied.get(), definitions.get(), sizeof(*copied));
    definitions.reset();
    REQUIRE(copied->count == EncoderParamItemsLimit);
    REQUIRE(std::get<uint32_t>(copied->paramDef[copied->count - 1].GetDefaultValue()) == EncoderParamItemsLimit - 1);
    EncoderPluginOpen open{};
    for (uint32_t i = 0; i < EncoderParamItemsLimit; ++i)
        open.params[open.count++] = EncoderParamter("value", EncoderParamType::UnsignedInt, i);
    REQUIRE(open.count == EncoderParamItemsLimit);
    REQUIRE(open.params[open.count - 1].GetValue<uint32_t>() == EncoderParamItemsLimit - 1);
}
