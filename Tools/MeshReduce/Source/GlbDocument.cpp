#include "GlbDocument.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <format>
#include <limits>
#include <span>
#include <string_view>

#include "Engine/Utility/Base64.h"
#include "Engine/Utility/FileRead.h"
#include "Engine/Utility/Json.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"

namespace MeshReduce {
    namespace {
        constexpr std::uint32_t kGlbMagic = 0x46546C67;      ///< "glTF"
        constexpr std::uint32_t kGlbVersion = 2;
        constexpr std::uint32_t kChunkTypeJson = 0x4E4F534A; ///< "JSON"
        constexpr std::uint32_t kChunkTypeBin = 0x004E4942;  ///< "BIN\0"
        constexpr std::size_t kGlbHeaderBytes = 12;
        constexpr std::size_t kChunkHeaderBytes = 8;

        constexpr int kComponentByte = 5120;
        constexpr int kComponentUnsignedByte = 5121;
        constexpr int kComponentShort = 5122;
        constexpr int kComponentUnsignedShort = 5123;
        constexpr int kComponentUnsignedInt = 5125;
        constexpr int kComponentFloat = 5126;

        constexpr int kModeTriangles = 4;
        constexpr int kModeTriangleStrip = 5;
        constexpr int kModeTriangleFan = 6;

        /// @brief extensionsRequired にあってよい拡張（道具が解ける物）。
        constexpr std::array<std::string_view, 3> kSupportedRequiredExtensions{ "KHR_materials_unlit", "KHR_materials_emissive_strength", "KHR_mesh_quantization" };

        /// @brief bufferView の範囲（buffer の中のバイトの位置）。
        struct BufferViewRange final {
            std::span<const std::uint8_t> m_bytes; ///< bufferView のバイト
            std::size_t m_byteStride = 0;          ///< byteStride（書いていなければ 0）
        };

        /// @brief accessor を解いた形（最初の要素の位置と、要素の間隔）。
        struct AccessorView final {
            const std::uint8_t* m_data = nullptr;
            std::size_t m_stride = 0;
            std::size_t m_count = 0;
            int m_componentType = 0;
            int m_componentCount = 0;
            bool m_isNormalized = false;
        };

        /// @brief 読みの途中の状態（誤りの文に出すパスと、解いた buffer と bufferView）。
        struct ReadContext final {
            const Engine::JsonValue* m_root = nullptr;
            std::filesystem::path m_folder;                        ///< モデルのフォルダ（外のファイルの uri の起点）
            std::string m_pathText;                                ///< 誤りの文に出すパス（UTF-8）
            std::vector<std::vector<std::uint8_t>> m_ownedBuffers; ///< 外のファイルか data: の buffer の中身（GLB の BIN は持たない）
            std::vector<std::span<const std::uint8_t>> m_buffers;  ///< buffer の番号ごとの中身
            std::vector<BufferViewRange> m_bufferViews;            ///< bufferView の番号ごとの範囲
        };

        /// @brief 読めない理由を Error のログに出す（どのファイルかを付ける）。
        void LogReadError(const ReadContext& context, std::string_view message) {
            ENGINE_LOG_ERROR(std::format("failed: {} cannot be read; {}", context.m_pathText, message)); // 発生元はこの関数になる（どのファイルかと理由は文に入れる）
        }

        /// @brief オブジェクトの key の配列（無ければ空）。key があるのに配列でなければ、読めない理由を出して std::nullopt（壊れたファイルを黙って読まない）。
        [[nodiscard]] std::optional<std::span<const Engine::JsonValue>> TryGetArray(const ReadContext& context, const Engine::JsonValue& object, std::string_view key,
                                                                                   std::string_view what) {
            const Engine::JsonValue* value = object.Find(key);
            if (value == nullptr) {
                return std::span<const Engine::JsonValue>{};
            }
            const Engine::JsonArray* array = value->FindArray();
            if (array == nullptr) {
                LogReadError(context, std::format("{} is not an array.", what));
                return std::nullopt;
            }
            return std::span<const Engine::JsonValue>(*array);
        }

        /// @brief 小さい端の 32 ビットを読む（x64 は小さい端）。
        [[nodiscard]] std::uint32_t ReadU32(std::span<const std::uint8_t> bytes, std::size_t offset) {
            std::uint32_t value = 0;
            std::memcpy(&value, bytes.data() + offset, sizeof(value));
            return value;
        }

        /// @brief 大きい端の 16 ビットを読む（JPEG の頭）。
        [[nodiscard]] std::uint32_t ReadBigEndian16(std::span<const std::uint8_t> bytes, std::size_t offset) {
            return (static_cast<std::uint32_t>(bytes[offset]) << 8) | bytes[offset + 1];
        }

        /// @brief 大きい端の 32 ビットを読む（PNG の頭）。
        [[nodiscard]] std::uint32_t ReadBigEndian32(std::span<const std::uint8_t> bytes, std::size_t offset) {
            return (static_cast<std::uint32_t>(bytes[offset]) << 24) | (static_cast<std::uint32_t>(bytes[offset + 1]) << 16) |
                   (static_cast<std::uint32_t>(bytes[offset + 2]) << 8) | bytes[offset + 3];
        }

        /// @brief JPEG と PNG の頭から、画像の幅と高さを読む（画像を解かない）。
        /// @return 読めなければ 0 と 0
        [[nodiscard]] std::pair<std::uint32_t, std::uint32_t> ReadImageSize(std::span<const std::uint8_t> bytes, std::string_view mimeType) {
            if (mimeType == "image/png") {
                // 頭の 8 バイトの印の後の IHDR の塊（長さ 4、型 4、幅 4、高さ 4。大きい端）
                if (bytes.size() >= 24) {
                    return { ReadBigEndian32(bytes, 16), ReadBigEndian32(bytes, 20) };
                }
                return { 0, 0 };
            }
            if (mimeType == "image/jpeg") {
                // 印（FF xx）を辿り、SOF（C0〜CF のうち C4、C8、CC を除く）の高さと幅を読む
                std::size_t position = 2;
                while (position + 9 <= bytes.size()) {
                    if (bytes[position] != 0xFF) {
                        return { 0, 0 };
                    }
                    const std::uint8_t marker = bytes[position + 1];
                    if (marker == 0xFF) {
                        ++position; // 詰め物の FF
                        continue;
                    }
                    const bool isStartOfFrame = marker >= 0xC0 && marker <= 0xCF && marker != 0xC4 && marker != 0xC8 && marker != 0xCC;
                    if (isStartOfFrame) {
                        return { ReadBigEndian16(bytes, position + 7), ReadBigEndian16(bytes, position + 5) };
                    }
                    if (marker == 0xD8 || (marker >= 0xD0 && marker <= 0xD7) || marker == 0x01) {
                        position += 2; // 長さの無い印
                        continue;
                    }
                    position += 2 + ReadBigEndian16(bytes, position + 2);
                }
            }
            return { 0, 0 };
        }

        /// @brief 0 以上の整数の番号を読む。
        /// @return 無ければ -1。あって 0 以上の整数でなければ std::nullopt
        [[nodiscard]] std::optional<int> TryGetIndex(const Engine::JsonValue& object, std::string_view key) {
            const Engine::JsonValue* value = object.Find(key);
            if (value == nullptr) {
                return -1;
            }
            const int index = value->GetInt(-1);
            if (index < 0) {
                return std::nullopt;
            }
            return index;
        }

        /// @brief 0 以上の整数のバイト数か数を読む（2^53 まで）。
        /// @param outValue 読んだ値（無くて isRequired でなければ、触らない）
        /// @return 無くて isRequired のときと、あって 0 以上の整数でないときは false
        [[nodiscard]] bool TryGetSize(const Engine::JsonValue& object, std::string_view key, bool isRequired, std::size_t& outValue) {
            const Engine::JsonValue* value = object.Find(key);
            if (value == nullptr) {
                return !isRequired;
            }
            const double number = value->GetNumber(-1.0);
            if (!value->IsNumber() || number < 0.0 || number != std::floor(number) || number > 9007199254740992.0) {
                return false;
            }
            outValue = static_cast<std::size_t>(number);
            return true;
        }

        /// @brief 数の並び（baseColorFactor、節の matrix など）を読む（TryGetNumbers と TryGetDoubles の中身）。
        /// @return 無ければ true で触らない。あって、ちょうど outValues の数の有限の数でなければ false
        template <typename T>
        [[nodiscard]] bool TryGetNumberArray(const Engine::JsonValue& object, std::string_view key, std::span<T> outValues) {
            const Engine::JsonValue* value = object.Find(key);
            if (value == nullptr) {
                return true;
            }
            const Engine::JsonArray* array = value->FindArray();
            if (array == nullptr || array->size() != outValues.size()) {
                return false;
            }
            for (std::size_t i = 0; i < outValues.size(); ++i) {
                const double number = (*array)[i].GetNumber(std::numeric_limits<double>::quiet_NaN());
                if (!std::isfinite(number)) {
                    return false;
                }
                outValues[i] = static_cast<T>(number);
            }
            return true;
        }

        /// @brief 数の並びを float で読む（材質の色など）。決まりは TryGetNumberArray。
        [[nodiscard]] bool TryGetNumbers(const Engine::JsonValue& object, std::string_view key, std::span<float> outValues) {
            return TryGetNumberArray(object, key, outValues);
        }

        /// @brief 数の並びを double で読む（節の変換。焼き込みの誤差を小さくするため）。決まりは TryGetNumberArray。
        [[nodiscard]] bool TryGetDoubles(const Engine::JsonValue& object, std::string_view key, std::span<double> outValues) {
            return TryGetNumberArray(object, key, outValues);
        }

        /// @brief 1 つの数を読む（無ければ fallback。数でないか有限でなければ std::nullopt）。
        [[nodiscard]] std::optional<float> TryGetNumber(const Engine::JsonValue& object, std::string_view key, float fallback) {
            const Engine::JsonValue* value = object.Find(key);
            if (value == nullptr) {
                return fallback;
            }
            const double number = value->GetNumber(std::numeric_limits<double>::quiet_NaN());
            if (!std::isfinite(number)) {
                return std::nullopt;
            }
            return static_cast<float>(number);
        }

        /// @brief uri の %XX を解く（glTF の uri は RFC 3986。日本語のファイル名は UTF-8 の %XX で書かれる）。
        /// @return %XX の形が崩れていれば std::nullopt
        [[nodiscard]] std::optional<std::string> TryDecodePercent(std::string_view uri) {
            std::string result;
            result.reserve(uri.size());
            for (std::size_t i = 0; i < uri.size(); ++i) {
                if (uri[i] != '%') {
                    result += uri[i];
                    continue;
                }
                if (i + 2 >= uri.size()) {
                    return std::nullopt;
                }
                int value = 0;
                for (std::size_t k = 1; k <= 2; ++k) {
                    const char c = uri[i + k];
                    value <<= 4;
                    if (c >= '0' && c <= '9') {
                        value |= c - '0';
                    } else if (c >= 'a' && c <= 'f') {
                        value |= c - 'a' + 10;
                    } else if (c >= 'A' && c <= 'F') {
                        value |= c - 'A' + 10;
                    } else {
                        return std::nullopt;
                    }
                }
                result += static_cast<char>(value);
                i += 2;
            }
            return result;
        }

        /// @brief uri（data: の base64 か、モデルのフォルダからの相対パス）の中身を読む。
        /// @param what 誤りの文に出す名前（"buffers[0]" など）
        [[nodiscard]] std::optional<std::vector<std::uint8_t>> TryLoadUri(const ReadContext& context, std::string_view uri, std::string_view what) {
            if (uri.starts_with("data:")) {
                const std::size_t comma = uri.find(',');
                if (comma == std::string_view::npos || !uri.substr(0, comma).ends_with(";base64")) {
                    LogReadError(context, std::format("{} is a data URI that is not base64.", what));
                    return std::nullopt;
                }
                std::optional<std::vector<std::uint8_t>> bytes = Engine::TryDecodeBase64(uri.substr(comma + 1));
                if (!bytes.has_value()) {
                    LogReadError(context, std::format("{} has a broken base64 data URI.", what));
                }
                return bytes;
            }
            const std::optional<std::string> decoded = TryDecodePercent(uri);
            const std::optional<std::filesystem::path> relative = decoded.has_value() ? Engine::TryUtf8ToPath(*decoded) : std::nullopt;
            if (!relative.has_value() || relative->empty()) {
                LogReadError(context, std::format("{} has a broken uri ({}).", what, uri));
                return std::nullopt;
            }
            const std::filesystem::path path = context.m_folder / *relative;
            std::optional<std::string> file = Engine::TryReadFile(path);
            if (!file.has_value()) {
                LogReadError(context, std::format("{} could not open {}.", what, Engine::PathToUtf8(path)));
                return std::nullopt;
            }
            return std::vector<std::uint8_t>(file->begin(), file->end());
        }

        /// @brief GLB を JSON の塊と BIN の塊に分ける。
        [[nodiscard]] bool TrySplitGlb(const ReadContext& context, std::span<const std::uint8_t> bytes, std::string_view& outJson,
                                       std::span<const std::uint8_t>& outBin, bool& outHasBin) {
            if (bytes.size() < kGlbHeaderBytes + kChunkHeaderBytes) {
                LogReadError(context, "the GLB is shorter than its header.");
                return false;
            }
            const std::uint32_t version = ReadU32(bytes, 4);
            const std::uint32_t length = ReadU32(bytes, 8);
            if (version != kGlbVersion) {
                LogReadError(context, std::format("the GLB version is {} (only 2 is read).", version));
                return false;
            }
            if (length > bytes.size() || length < kGlbHeaderBytes) {
                LogReadError(context, std::format("the GLB length ({}) does not fit the file ({} bytes).", length, bytes.size()));
                return false;
            }
            outHasBin = false;
            bool hasJson = false;
            std::size_t offset = kGlbHeaderBytes;
            while (offset + kChunkHeaderBytes <= length) {
                const std::uint32_t chunkLength = ReadU32(bytes, offset);
                const std::uint32_t chunkType = ReadU32(bytes, offset + 4);
                const std::size_t dataOffset = offset + kChunkHeaderBytes;
                if (chunkLength > length - dataOffset) {
                    LogReadError(context, std::format("a GLB chunk (type 0x{:08X}) runs past the end of the file.", chunkType));
                    return false;
                }
                const std::span<const std::uint8_t> data = bytes.subspan(dataOffset, chunkLength);
                if (!hasJson) {
                    if (chunkType != kChunkTypeJson) {
                        LogReadError(context, "the first GLB chunk is not JSON.");
                        return false;
                    }
                    outJson = std::string_view(reinterpret_cast<const char*>(data.data()), data.size());
                    hasJson = true;
                } else if (chunkType == kChunkTypeBin && !outHasBin) {
                    outBin = data;
                    outHasBin = true;
                }
                offset = dataOffset + chunkLength;
            }
            if (!hasJson) {
                LogReadError(context, "the GLB has no JSON chunk.");
                return false;
            }
            return true;
        }

        /// @brief buffers と bufferViews を読む。
        [[nodiscard]] bool TryReadBuffers(ReadContext& context, std::span<const std::uint8_t> binChunk, bool hasBinChunk) {
            const Engine::JsonValue& root = *context.m_root;
            const Engine::JsonArray* buffers = root.Find("buffers") != nullptr ? root.Find("buffers")->FindArray() : nullptr;
            const std::size_t bufferCount = buffers != nullptr ? buffers->size() : 0;
            context.m_ownedBuffers.resize(bufferCount); // 先に数を決めて、後で動かさない（m_buffers が中を指す）
            context.m_buffers.resize(bufferCount);
            for (std::size_t i = 0; i < bufferCount; ++i) {
                const Engine::JsonValue& buffer = (*buffers)[i];
                std::size_t byteLength = 0;
                if (!TryGetSize(buffer, "byteLength", true, byteLength)) {
                    LogReadError(context, std::format("buffers[{}] has no valid byteLength.", i));
                    return false;
                }
                const Engine::JsonValue* uri = buffer.Find("uri");
                if (uri == nullptr) {
                    if (i != 0 || !hasBinChunk) {
                        LogReadError(context, std::format("buffers[{}] has no uri and is not the GLB BIN chunk.", i));
                        return false;
                    }
                    if (byteLength > binChunk.size()) {
                        LogReadError(context, std::format("buffers[0] byteLength ({}) is longer than the BIN chunk ({}).", byteLength, binChunk.size()));
                        return false;
                    }
                    context.m_buffers[i] = binChunk.first(byteLength);
                    continue;
                }
                std::optional<std::vector<std::uint8_t>> bytes = TryLoadUri(context, uri->GetString(), std::format("buffers[{}]", i));
                if (!bytes.has_value()) {
                    return false;
                }
                if (bytes->size() < byteLength) {
                    LogReadError(context, std::format("buffers[{}] is shorter ({}) than its byteLength ({}).", i, bytes->size(), byteLength));
                    return false;
                }
                context.m_ownedBuffers[i] = std::move(*bytes);
                context.m_buffers[i] = std::span<const std::uint8_t>(context.m_ownedBuffers[i]).first(byteLength);
            }

            const Engine::JsonArray* bufferViews = root.Find("bufferViews") != nullptr ? root.Find("bufferViews")->FindArray() : nullptr;
            const std::size_t viewCount = bufferViews != nullptr ? bufferViews->size() : 0;
            context.m_bufferViews.resize(viewCount);
            for (std::size_t i = 0; i < viewCount; ++i) {
                const Engine::JsonValue& view = (*bufferViews)[i];
                const std::optional<int> bufferIndex = TryGetIndex(view, "buffer");
                std::size_t byteOffset = 0;
                std::size_t byteLength = 0;
                std::size_t byteStride = 0;
                if (!bufferIndex.has_value() || *bufferIndex < 0 || static_cast<std::size_t>(*bufferIndex) >= bufferCount ||
                    !TryGetSize(view, "byteOffset", false, byteOffset) || !TryGetSize(view, "byteLength", true, byteLength) ||
                    !TryGetSize(view, "byteStride", false, byteStride)) {
                    LogReadError(context, std::format("bufferViews[{}] is broken.", i));
                    return false;
                }
                // byteStride は glTF の決まりで 4〜252 の 4 の倍数（書いていなければ 0。大きすぎる値で範囲の確かめをあふれさせない）
                if (byteStride != 0 && (byteStride < 4 || byteStride > 252 || byteStride % 4 != 0)) {
                    LogReadError(context, std::format("bufferViews[{}] has a byteStride that is not a multiple of 4 in 4-252 ({}).", i, byteStride));
                    return false;
                }
                const std::span<const std::uint8_t> buffer = context.m_buffers[static_cast<std::size_t>(*bufferIndex)];
                if (byteOffset > buffer.size() || byteLength > buffer.size() - byteOffset) {
                    LogReadError(context, std::format("bufferViews[{}] runs past the end of its buffer.", i));
                    return false;
                }
                context.m_bufferViews[i] = BufferViewRange{ buffer.subspan(byteOffset, byteLength), byteStride };
            }
            return true;
        }

        /// @brief 型の名前（"VEC3" など）の成分の数（知らなければ 0）。
        [[nodiscard]] int GetComponentCount(std::string_view type) {
            if (type == "SCALAR") {
                return 1;
            }
            if (type == "VEC2") {
                return 2;
            }
            if (type == "VEC3") {
                return 3;
            }
            if (type == "VEC4" || type == "MAT2") {
                return 4;
            }
            if (type == "MAT3") {
                return 9;
            }
            if (type == "MAT4") {
                return 16;
            }
            return 0;
        }

        /// @brief 成分の型のバイト数（知らなければ 0）。
        [[nodiscard]] std::size_t GetComponentBytes(int componentType) {
            switch (componentType) {
            case kComponentByte:
            case kComponentUnsignedByte: return 1;
            case kComponentShort:
            case kComponentUnsignedShort: return 2;
            case kComponentUnsignedInt:
            case kComponentFloat: return 4;
            default: return 0;
            }
        }

        /// @brief accessor を解く（範囲を確かめる）。
        /// @param expectedComponents 要る成分の数（VEC3 なら 3）
        [[nodiscard]] std::optional<AccessorView> TryGetAccessor(const ReadContext& context, int accessorIndex, int expectedComponents, std::string_view what) {
            const Engine::JsonValue* accessors = context.m_root->Find("accessors");
            const Engine::JsonValue* accessor = accessors != nullptr && accessorIndex >= 0 ? accessors->At(static_cast<std::size_t>(accessorIndex)) : nullptr;
            if (accessor == nullptr) {
                LogReadError(context, std::format("{} points to a missing accessor ({}).", what, accessorIndex));
                return std::nullopt;
            }
            if (accessor->Find("sparse") != nullptr) {
                LogReadError(context, std::format("{} uses a sparse accessor (not supported).", what));
                return std::nullopt;
            }
            const std::optional<int> viewIndex = TryGetIndex(*accessor, "bufferView");
            std::size_t byteOffset = 0;
            std::size_t count = 0;
            AccessorView result;
            result.m_componentType = accessor->GetMemberInt("componentType", 0);
            result.m_componentCount = GetComponentCount(accessor->GetMemberString("type"));
            result.m_isNormalized = accessor->GetMemberBool("normalized", false);
            const std::size_t componentBytes = GetComponentBytes(result.m_componentType);
            if (!viewIndex.has_value() || *viewIndex < 0 || static_cast<std::size_t>(*viewIndex) >= context.m_bufferViews.size() ||
                !TryGetSize(*accessor, "byteOffset", false, byteOffset) || !TryGetSize(*accessor, "count", true, count) || componentBytes == 0) {
                LogReadError(context, std::format("{} has a broken accessor ({}).", what, accessorIndex));
                return std::nullopt;
            }
            if (result.m_componentCount != expectedComponents) {
                LogReadError(context, std::format("{} has {} components per element (expected {}).", what, result.m_componentCount, expectedComponents));
                return std::nullopt;
            }
            const BufferViewRange& view = context.m_bufferViews[static_cast<std::size_t>(*viewIndex)];
            const std::size_t elementBytes = componentBytes * static_cast<std::size_t>(result.m_componentCount);
            result.m_stride = view.m_byteStride != 0 ? view.m_byteStride : elementBytes;
            result.m_count = count;
            if (count > 0) {
                // 最後の要素の終わりが bufferView に入るか（掛け算であふれないように、割り算で比べる）
                const std::size_t size = view.m_bytes.size();
                if (result.m_stride < elementBytes || byteOffset > size || elementBytes > size - byteOffset ||
                    count - 1 > (size - byteOffset - elementBytes) / result.m_stride) {
                    LogReadError(context, std::format("{} accessor ({}) runs past the end of its bufferView.", what, accessorIndex));
                    return std::nullopt;
                }
                result.m_data = view.m_bytes.data() + byteOffset;
            }
            return result;
        }

        /// @brief 1 つの成分を float で読む（normalized の整数は glTF の決まりで -1〜1 か 0〜1 にする）。
        [[nodiscard]] float ReadComponent(const std::uint8_t* data, int componentType, bool isNormalized) {
            switch (componentType) {
            case kComponentFloat: {
                float value = 0.0f;
                std::memcpy(&value, data, sizeof(value));
                return value;
            }
            case kComponentByte: {
                const auto value = static_cast<std::int8_t>(data[0]);
                return isNormalized ? std::max(static_cast<float>(value) / 127.0f, -1.0f) : static_cast<float>(value);
            }
            case kComponentUnsignedByte: return isNormalized ? static_cast<float>(data[0]) / 255.0f : static_cast<float>(data[0]);
            case kComponentShort: {
                std::int16_t value = 0;
                std::memcpy(&value, data, sizeof(value));
                return isNormalized ? std::max(static_cast<float>(value) / 32767.0f, -1.0f) : static_cast<float>(value);
            }
            case kComponentUnsignedShort: {
                std::uint16_t value = 0;
                std::memcpy(&value, data, sizeof(value));
                return isNormalized ? static_cast<float>(value) / 65535.0f : static_cast<float>(value);
            }
            case kComponentUnsignedInt: {
                std::uint32_t value = 0;
                std::memcpy(&value, data, sizeof(value));
                return static_cast<float>(value);
            }
            default: return 0.0f;
            }
        }

        /// @brief 頂点の欄（VEC2 か VEC3）を float の並びに読む。
        template <std::size_t N>
        [[nodiscard]] bool TryReadAttribute(const ReadContext& context, int accessorIndex, std::vector<std::array<float, N>>& outValues, std::string_view what) {
            const std::optional<AccessorView> view = TryGetAccessor(context, accessorIndex, static_cast<int>(N), what);
            if (!view.has_value()) {
                return false;
            }
            const std::size_t componentBytes = GetComponentBytes(view->m_componentType);
            outValues.resize(view->m_count);
            for (std::size_t i = 0; i < view->m_count; ++i) {
                const std::uint8_t* element = view->m_data + i * view->m_stride;
                for (std::size_t c = 0; c < N; ++c) {
                    const float value = ReadComponent(element + c * componentBytes, view->m_componentType, view->m_isNormalized);
                    if (!std::isfinite(value)) {
                        LogReadError(context, std::format("{} has a value that is not finite (element {}).", what, i));
                        return false;
                    }
                    outValues[i][c] = value;
                }
            }
            return true;
        }

        /// @brief インデックスを 32 ビットの並びに読む。
        [[nodiscard]] bool TryReadIndices(const ReadContext& context, int accessorIndex, std::vector<std::uint32_t>& outIndices, std::string_view what) {
            const std::optional<AccessorView> view = TryGetAccessor(context, accessorIndex, 1, what);
            if (!view.has_value()) {
                return false;
            }
            if (view->m_componentType != kComponentUnsignedByte && view->m_componentType != kComponentUnsignedShort && view->m_componentType != kComponentUnsignedInt) {
                LogReadError(context, std::format("{} indices are not unsigned integers ({}).", what, view->m_componentType));
                return false;
            }
            outIndices.resize(view->m_count);
            for (std::size_t i = 0; i < view->m_count; ++i) {
                const std::uint8_t* element = view->m_data + i * view->m_stride;
                if (view->m_componentType == kComponentUnsignedByte) {
                    outIndices[i] = element[0];
                } else if (view->m_componentType == kComponentUnsignedShort) {
                    std::uint16_t value = 0;
                    std::memcpy(&value, element, sizeof(value));
                    outIndices[i] = value;
                } else {
                    std::uint32_t value = 0;
                    std::memcpy(&value, element, sizeof(value));
                    outIndices[i] = value;
                }
            }
            return true;
        }

        /// @brief 帯と扇の頂点の並びを、三角形の並びに直す（glTF の決まりの向き）。
        [[nodiscard]] std::vector<std::uint32_t> ToTriangleList(std::span<const std::uint32_t> indices, int mode) {
            std::vector<std::uint32_t> triangles;
            if (indices.size() < 3) {
                return triangles;
            }
            const std::size_t triangleCount = indices.size() - 2;
            triangles.reserve(triangleCount * 3);
            for (std::size_t i = 0; i < triangleCount; ++i) {
                if (mode == kModeTriangleStrip) {
                    // 偶数番は (i, i+1, i+2)、奇数番は (i, i+2, i+1)（向きをそろえる）
                    const bool isOdd = (i % 2) == 1;
                    triangles.push_back(indices[i]);
                    triangles.push_back(indices[isOdd ? i + 2 : i + 1]);
                    triangles.push_back(indices[isOdd ? i + 1 : i + 2]);
                } else {
                    // 扇は (i+1, i+2, 0)
                    triangles.push_back(indices[i + 1]);
                    triangles.push_back(indices[i + 2]);
                    triangles.push_back(indices[0]);
                }
            }
            return triangles;
        }

        /// @brief 1 つの部分を読む。
        [[nodiscard]] bool TryReadPrimitive(const ReadContext& context, const Engine::JsonValue& primitive, std::string_view what, GlbPrimitive& outPrimitive) {
            const int mode = primitive.GetMemberInt("mode", kModeTriangles);
            if (mode != kModeTriangles && mode != kModeTriangleStrip && mode != kModeTriangleFan) {
                LogReadError(context, std::format("{} is not made of triangles (mode {}).", what, mode));
                return false;
            }
            const Engine::JsonValue* attributes = primitive.Find("attributes");
            if (attributes == nullptr || !attributes->IsObject()) {
                LogReadError(context, std::format("{} has no attributes.", what));
                return false;
            }
            const std::optional<int> positionAccessor = TryGetIndex(*attributes, "POSITION");
            if (!positionAccessor.has_value() || *positionAccessor < 0) {
                LogReadError(context, std::format("{} has no POSITION.", what));
                return false;
            }
            if (!TryReadAttribute(context, *positionAccessor, outPrimitive.m_positions, std::format("{}.POSITION", what))) {
                return false;
            }
            const std::size_t vertexCount = outPrimitive.m_positions.size();
            const std::optional<int> normalAccessor = TryGetIndex(*attributes, "NORMAL");
            const std::optional<int> texCoordAccessor = TryGetIndex(*attributes, "TEXCOORD_0");
            if (!normalAccessor.has_value() || !texCoordAccessor.has_value()) {
                LogReadError(context, std::format("{} has a broken NORMAL or TEXCOORD_0.", what));
                return false;
            }
            if (*normalAccessor >= 0 && !TryReadAttribute(context, *normalAccessor, outPrimitive.m_normals, std::format("{}.NORMAL", what))) {
                return false;
            }
            if (*texCoordAccessor >= 0 && !TryReadAttribute(context, *texCoordAccessor, outPrimitive.m_texCoords, std::format("{}.TEXCOORD_0", what))) {
                return false;
            }
            if ((!outPrimitive.m_normals.empty() && outPrimitive.m_normals.size() != vertexCount) ||
                (!outPrimitive.m_texCoords.empty() && outPrimitive.m_texCoords.size() != vertexCount)) {
                LogReadError(context, std::format("{} attributes have different counts.", what));
                return false;
            }
            // 道具が使わない欄（印だけ付ける）
            for (const Engine::JsonMember& member : *attributes->FindObject()) {
                if (member.m_key.starts_with("TEXCOORD_") && member.m_key != "TEXCOORD_0") {
                    outPrimitive.m_hasOtherTexCoords = true;
                } else if (member.m_key.starts_with("COLOR_")) {
                    outPrimitive.m_hasVertexColors = true;
                } else if (member.m_key == "TANGENT") {
                    outPrimitive.m_hasTangents = true;
                } else if (member.m_key.starts_with("JOINTS_") || member.m_key.starts_with("WEIGHTS_")) {
                    outPrimitive.m_hasSkinWeights = true;
                }
            }
            outPrimitive.m_hasMorphTargets = primitive.Find("targets") != nullptr;

            const std::optional<int> indicesAccessor = TryGetIndex(primitive, "indices");
            const std::optional<int> material = TryGetIndex(primitive, "material");
            if (!indicesAccessor.has_value() || !material.has_value()) {
                LogReadError(context, std::format("{} has a broken indices or material.", what));
                return false;
            }
            outPrimitive.m_material = *material;
            std::vector<std::uint32_t> indices;
            if (*indicesAccessor >= 0) {
                if (!TryReadIndices(context, *indicesAccessor, indices, std::format("{}.indices", what))) {
                    return false;
                }
            } else {
                indices.resize(vertexCount);
                for (std::size_t i = 0; i < vertexCount; ++i) {
                    indices[i] = static_cast<std::uint32_t>(i);
                }
            }
            for (const std::uint32_t index : indices) {
                if (index >= vertexCount) {
                    LogReadError(context, std::format("{} has an index ({}) past its {} vertices.", what, index, vertexCount));
                    return false;
                }
            }
            if (mode == kModeTriangles) {
                if (indices.size() % 3 != 0) {
                    LogReadError(context, std::format("{} has {} indices (not a multiple of 3).", what, indices.size()));
                    return false;
                }
                outPrimitive.m_indices = std::move(indices);
            } else {
                outPrimitive.m_indices = ToTriangleList(indices, mode);
            }
            return true;
        }

        /// @brief 材質の拡張の名前を、捨てた拡張の並びに足す（重ねない）。
        void AddIgnoredExtension(GlbModel& model, std::string_view name) {
            if (std::find(model.m_ignoredExtensions.begin(), model.m_ignoredExtensions.end(), name) == model.m_ignoredExtensions.end()) {
                model.m_ignoredExtensions.emplace_back(name);
            }
        }

        /// @brief textureInfo（index、texCoord）を読み、textures を解いて画像とサンプラーの番号にする。
        [[nodiscard]] bool TryReadTextureRef(const ReadContext& context, const Engine::JsonValue* info, std::string_view what, GlbTextureRef& outRef) {
            if (info == nullptr) {
                return true;
            }
            const std::optional<int> textureIndex = TryGetIndex(*info, "index");
            const Engine::JsonValue* textures = context.m_root->Find("textures");
            const Engine::JsonValue* texture = textures != nullptr && textureIndex.has_value() && *textureIndex >= 0 ? textures->At(static_cast<std::size_t>(*textureIndex)) : nullptr;
            if (texture == nullptr) {
                LogReadError(context, std::format("{} points to a missing texture.", what));
                return false;
            }
            const Engine::JsonValue* extensions = info->Find("extensions");
            if (extensions != nullptr && extensions->Find("KHR_texture_transform") != nullptr) {
                LogReadError(context, std::format("{} uses KHR_texture_transform (not supported; the UVs would change).", what));
                return false;
            }
            std::optional<int> source = TryGetIndex(*texture, "source");
            const std::optional<int> sampler = TryGetIndex(*texture, "sampler");
            if (source.has_value() && *source < 0) {
                // source の無いテクスチャは、拡張（EXT_texture_webp など）の source を使う
                const Engine::JsonValue* textureExtensions = texture->Find("extensions");
                if (textureExtensions != nullptr && textureExtensions->FindObject() != nullptr) {
                    for (const Engine::JsonMember& member : *textureExtensions->FindObject()) {
                        source = TryGetIndex(member.m_value, "source");
                        if (source.has_value() && *source >= 0) {
                            break;
                        }
                    }
                }
            }
            const std::size_t imageCount = context.m_root->Find("images") != nullptr ? context.m_root->Find("images")->GetSize() : 0;
            const std::size_t samplerCount = context.m_root->Find("samplers") != nullptr ? context.m_root->Find("samplers")->GetSize() : 0;
            if (!source.has_value() || *source < 0 || static_cast<std::size_t>(*source) >= imageCount || !sampler.has_value() ||
                (*sampler >= 0 && static_cast<std::size_t>(*sampler) >= samplerCount)) {
                LogReadError(context, std::format("{} texture has a broken source or sampler.", what));
                return false;
            }
            const std::optional<int> texCoord = TryGetIndex(*info, "texCoord");
            if (!texCoord.has_value()) {
                LogReadError(context, std::format("{} has a broken texCoord.", what));
                return false;
            }
            outRef.m_image = *source;
            outRef.m_sampler = *sampler;
            outRef.m_texCoord = std::max(*texCoord, 0); // 書いていなければ 0（TryGetIndex は無いとき -1）
            return true;
        }

        /// @brief 材質を読む。
        [[nodiscard]] bool TryReadMaterial(const ReadContext& context, const Engine::JsonValue& json, std::string_view what, GlbModel& model, GlbMaterial& outMaterial) {
            outMaterial.m_name = std::string(json.GetMemberString("name"));
            const Engine::JsonValue* pbr = json.Find("pbrMetallicRoughness");
            if (pbr != nullptr) {
                const std::optional<float> metallic = TryGetNumber(*pbr, "metallicFactor", 1.0f);
                const std::optional<float> roughness = TryGetNumber(*pbr, "roughnessFactor", 1.0f);
                if (!TryGetNumbers(*pbr, "baseColorFactor", outMaterial.m_baseColorFactor) || !metallic.has_value() || !roughness.has_value()) {
                    LogReadError(context, std::format("{} has broken pbrMetallicRoughness values.", what));
                    return false;
                }
                outMaterial.m_metallicFactor = *metallic;
                outMaterial.m_roughnessFactor = *roughness;
                if (!TryReadTextureRef(context, pbr->Find("baseColorTexture"), std::format("{}.baseColorTexture", what), outMaterial.m_baseColorTexture) ||
                    !TryReadTextureRef(context, pbr->Find("metallicRoughnessTexture"), std::format("{}.metallicRoughnessTexture", what), outMaterial.m_metallicRoughnessTexture)) {
                    return false;
                }
            }
            const Engine::JsonValue* normal = json.Find("normalTexture");
            const Engine::JsonValue* occlusion = json.Find("occlusionTexture");
            if (!TryReadTextureRef(context, normal, std::format("{}.normalTexture", what), outMaterial.m_normalTexture) ||
                !TryReadTextureRef(context, occlusion, std::format("{}.occlusionTexture", what), outMaterial.m_occlusionTexture) ||
                !TryReadTextureRef(context, json.Find("emissiveTexture"), std::format("{}.emissiveTexture", what), outMaterial.m_emissiveTexture)) {
                return false;
            }
            const std::optional<float> normalScale = normal != nullptr ? TryGetNumber(*normal, "scale", 1.0f) : std::optional<float>(1.0f);
            const std::optional<float> occlusionStrength = occlusion != nullptr ? TryGetNumber(*occlusion, "strength", 1.0f) : std::optional<float>(1.0f);
            const std::optional<float> alphaCutoff = TryGetNumber(json, "alphaCutoff", 0.5f);
            if (!normalScale.has_value() || !occlusionStrength.has_value() || !alphaCutoff.has_value() || !TryGetNumbers(json, "emissiveFactor", outMaterial.m_emissiveFactor)) {
                LogReadError(context, std::format("{} has broken values.", what));
                return false;
            }
            outMaterial.m_normalScale = *normalScale;
            outMaterial.m_occlusionStrength = *occlusionStrength;
            outMaterial.m_alphaCutoff = *alphaCutoff;
            const std::string_view alphaMode = json.GetMemberString("alphaMode", "OPAQUE");
            if (alphaMode == "MASK") {
                outMaterial.m_alphaMode = GlbAlphaMode::Mask;
            } else if (alphaMode == "BLEND") {
                outMaterial.m_alphaMode = GlbAlphaMode::Blend;
            } else {
                outMaterial.m_alphaMode = GlbAlphaMode::Opaque;
            }
            outMaterial.m_isDoubleSided = json.GetMemberBool("doubleSided", false);

            const Engine::JsonValue* extensions = json.Find("extensions");
            if (extensions != nullptr && extensions->FindObject() != nullptr) {
                for (const Engine::JsonMember& member : *extensions->FindObject()) {
                    if (member.m_key == "KHR_materials_unlit") {
                        outMaterial.m_isUnlit = true;
                    } else if (member.m_key == "KHR_materials_emissive_strength") {
                        const std::optional<float> strength = TryGetNumber(member.m_value, "emissiveStrength", 1.0f);
                        if (!strength.has_value() || *strength < 0.0f) {
                            LogReadError(context, std::format("{} has a broken emissiveStrength.", what));
                            return false;
                        }
                        outMaterial.m_emissiveStrength = *strength;
                    } else {
                        AddIgnoredExtension(model, member.m_key);
                    }
                }
            }
            return true;
        }

        /// @brief 節の変換（matrix か TRS）を列優先の行列にする。
        [[nodiscard]] bool TryReadNodeMatrix(const Engine::JsonValue& node, std::array<double, 16>& outMatrix) {
            if (node.Find("matrix") != nullptr) {
                return TryGetDoubles(node, "matrix", outMatrix);
            }
            std::array<double, 3> translation{ 0.0, 0.0, 0.0 };
            std::array<double, 4> rotation{ 0.0, 0.0, 0.0, 1.0 };
            std::array<double, 3> scale{ 1.0, 1.0, 1.0 };
            if (!TryGetDoubles(node, "translation", translation) || !TryGetDoubles(node, "rotation", rotation) || !TryGetDoubles(node, "scale", scale)) {
                return false;
            }
            // 回転は単位の四元数に直してから使う（書き出した道具の丸めの誤差を残さない）
            double x = rotation[0];
            double y = rotation[1];
            double z = rotation[2];
            double w = rotation[3];
            const double length = std::sqrt(x * x + y * y + z * z + w * w);
            if (length <= 0.0) {
                return false;
            }
            x /= length;
            y /= length;
            z /= length;
            w /= length;
            // M = T * R * S（列優先。列 0 は回した X 軸に X の拡大を掛けた物）
            outMatrix = {
                (1.0 - 2.0 * (y * y + z * z)) * scale[0], 2.0 * (x * y + z * w) * scale[0], 2.0 * (x * z - y * w) * scale[0], 0.0,
                2.0 * (x * y - z * w) * scale[1], (1.0 - 2.0 * (x * x + z * z)) * scale[1], 2.0 * (y * z + x * w) * scale[1], 0.0,
                2.0 * (x * z + y * w) * scale[2], 2.0 * (y * z - x * w) * scale[2], (1.0 - 2.0 * (x * x + y * y)) * scale[2], 0.0,
                translation[0], translation[1], translation[2], 1.0,
            };
            return true;
        }

        // ============================================================
        // 書き出し
        // ============================================================

        constexpr int kTargetArrayBuffer = 34962;        ///< 頂点の bufferView
        constexpr int kTargetElementArrayBuffer = 34963; ///< インデックスの bufferView

        /// @brief float を JSON の数にする（float の最短の 10 進の字を double にして持つ。0.35f を 0.3499999940395355 と書かない）。
        [[nodiscard]] Engine::JsonValue FloatToJson(float value) {
            const std::string text = std::format("{}", value);
            double number = 0.0;
            std::from_chars(text.data(), text.data() + text.size(), number);
            return Engine::JsonValue(number);
        }

        /// @brief float の並びを JSON の配列にする。
        [[nodiscard]] Engine::JsonValue FloatsToJson(std::span<const float> values) {
            Engine::JsonValue array = Engine::JsonValue::MakeArray();
            for (const float value : values) {
                array.Add(FloatToJson(value));
            }
            return array;
        }

        /// @brief 書き出しの途中の状態（BIN のバイトと、bufferViews、accessors）。
        struct WriteContext final {
            std::vector<std::uint8_t> m_bin;
            Engine::JsonValue m_bufferViews = Engine::JsonValue::MakeArray();
            Engine::JsonValue m_accessors = Engine::JsonValue::MakeArray();

            /// @brief BIN に足して、bufferView を作る（4 バイトにそろえる）。
            /// @param target 0 なら書かない
            [[nodiscard]] std::size_t AddView(const void* data, std::size_t byteLength, int target) {
                while (m_bin.size() % 4 != 0) {
                    m_bin.push_back(0);
                }
                const std::size_t offset = m_bin.size();
                m_bin.resize(offset + byteLength);
                if (byteLength > 0) {
                    std::memcpy(m_bin.data() + offset, data, byteLength);
                }
                Engine::JsonValue view = Engine::JsonValue::MakeObject();
                view.Set("buffer", 0);
                view.Set("byteOffset", offset);
                view.Set("byteLength", byteLength);
                if (target != 0) {
                    view.Set("target", target);
                }
                m_bufferViews.Add(std::move(view));
                return m_bufferViews.GetSize() - 1;
            }

            /// @brief accessor を作る。
            [[nodiscard]] std::size_t AddAccessor(std::size_t view, int componentType, std::size_t count, std::string_view type) {
                Engine::JsonValue accessor = Engine::JsonValue::MakeObject();
                accessor.Set("bufferView", view);
                accessor.Set("componentType", componentType);
                accessor.Set("count", count);
                accessor.Set("type", type);
                m_accessors.Add(std::move(accessor));
                return m_accessors.GetSize() - 1;
            }
        };

        /// @brief 頂点の欄（float の VEC2 か VEC3）を BIN に書き、accessor の番号を返す。
        template <std::size_t N>
        [[nodiscard]] std::size_t WriteAttribute(WriteContext& context, const std::vector<std::array<float, N>>& values, std::string_view type, bool hasBounds) {
            const std::size_t view = context.AddView(values.data(), values.size() * sizeof(float) * N, kTargetArrayBuffer);
            const std::size_t accessor = context.AddAccessor(view, kComponentFloat, values.size(), type);
            if (hasBounds && !values.empty()) {
                std::array<float, N> minimum = values[0];
                std::array<float, N> maximum = values[0];
                for (const std::array<float, N>& value : values) {
                    for (std::size_t k = 0; k < N; ++k) {
                        minimum[k] = std::min(minimum[k], value[k]);
                        maximum[k] = std::max(maximum[k], value[k]);
                    }
                }
                Engine::JsonValue* json = context.m_accessors.At(accessor);
                json->Set("min", FloatsToJson(minimum));
                json->Set("max", FloatsToJson(maximum));
            }
            return accessor;
        }

        /// @brief テクスチャの参照（textureInfo）の JSON。テクスチャは、画像とサンプラーの組ごとに 1 つ。
        [[nodiscard]] Engine::JsonValue MakeTextureInfo(const GlbTextureRef& ref, std::vector<std::pair<int, int>>& textures) {
            const std::pair<int, int> key{ ref.m_image, ref.m_sampler };
            auto it = std::find(textures.begin(), textures.end(), key);
            if (it == textures.end()) {
                textures.push_back(key);
                it = textures.end() - 1;
            }
            Engine::JsonValue info = Engine::JsonValue::MakeObject();
            info.Set("index", static_cast<std::size_t>(it - textures.begin()));
            return info;
        }

        /// @brief 材質の JSON（glTF の既定と同じ値の欄は書かない。金属と粗さは、いつも書く）。
        /// @param textures 画像とサンプラーの組の表（重ねない。使う組を足していく）
        [[nodiscard]] Engine::JsonValue MakeMaterialJson(const GlbMaterial& material, std::vector<std::pair<int, int>>& textures) {
            Engine::JsonValue json = Engine::JsonValue::MakeObject();
            if (!material.m_name.empty()) {
                json.Set("name", material.m_name);
            }
            Engine::JsonValue pbr = Engine::JsonValue::MakeObject();
            if (material.m_baseColorFactor != std::array<float, 4>{ 1.0f, 1.0f, 1.0f, 1.0f }) {
                pbr.Set("baseColorFactor", FloatsToJson(material.m_baseColorFactor));
            }
            if (!material.m_baseColorTexture.IsEmpty()) {
                pbr.Set("baseColorTexture", MakeTextureInfo(material.m_baseColorTexture, textures));
            }
            pbr.Set("metallicFactor", FloatToJson(material.m_metallicFactor));
            pbr.Set("roughnessFactor", FloatToJson(material.m_roughnessFactor));
            if (!material.m_metallicRoughnessTexture.IsEmpty()) {
                pbr.Set("metallicRoughnessTexture", MakeTextureInfo(material.m_metallicRoughnessTexture, textures));
            }
            json.Set("pbrMetallicRoughness", std::move(pbr));
            if (!material.m_normalTexture.IsEmpty()) {
                Engine::JsonValue info = MakeTextureInfo(material.m_normalTexture, textures);
                if (material.m_normalScale != 1.0f) {
                    info.Set("scale", FloatToJson(material.m_normalScale));
                }
                json.Set("normalTexture", std::move(info));
            }
            if (!material.m_occlusionTexture.IsEmpty()) {
                Engine::JsonValue info = MakeTextureInfo(material.m_occlusionTexture, textures);
                if (material.m_occlusionStrength != 1.0f) {
                    info.Set("strength", FloatToJson(material.m_occlusionStrength));
                }
                json.Set("occlusionTexture", std::move(info));
            }
            if (!material.m_emissiveTexture.IsEmpty()) {
                json.Set("emissiveTexture", MakeTextureInfo(material.m_emissiveTexture, textures));
            }
            if (material.m_emissiveFactor != std::array<float, 3>{ 0.0f, 0.0f, 0.0f }) {
                json.Set("emissiveFactor", FloatsToJson(material.m_emissiveFactor));
            }
            if (material.m_alphaMode == GlbAlphaMode::Mask) {
                json.Set("alphaMode", "MASK");
                if (material.m_alphaCutoff != 0.5f) {
                    json.Set("alphaCutoff", FloatToJson(material.m_alphaCutoff));
                }
            } else if (material.m_alphaMode == GlbAlphaMode::Blend) {
                json.Set("alphaMode", "BLEND");
            }
            if (material.m_isDoubleSided) {
                json.Set("doubleSided", true);
            }
            Engine::JsonValue extensions = Engine::JsonValue::MakeObject();
            if (material.m_isUnlit) {
                extensions.Set("KHR_materials_unlit", Engine::JsonValue::MakeObject());
            }
            if (material.m_emissiveStrength != 1.0f) {
                Engine::JsonValue strength = Engine::JsonValue::MakeObject();
                strength.Set("emissiveStrength", FloatToJson(material.m_emissiveStrength));
                extensions.Set("KHR_materials_emissive_strength", std::move(strength));
            }
            if (extensions.GetSize() > 0) {
                json.Set("extensions", std::move(extensions));
            }
            return json;
        }

        /// @brief 32 ビットの値を小さい端で足す。
        void AppendU32(std::vector<std::uint8_t>& bytes, std::uint32_t value) {
            for (int i = 0; i < 4; ++i) {
                bytes.push_back(static_cast<std::uint8_t>((value >> (i * 8)) & 0xFF));
            }
        }

        /// @brief 文字列の並び（extensionsUsed など）を読む。
        [[nodiscard]] std::vector<std::string> ReadStrings(const Engine::JsonValue& root, std::string_view key) {
            std::vector<std::string> result;
            const Engine::JsonValue* value = root.Find(key);
            const Engine::JsonArray* array = value != nullptr ? value->FindArray() : nullptr;
            if (array != nullptr) {
                for (const Engine::JsonValue& item : *array) {
                    result.emplace_back(item.GetString());
                }
            }
            return result;
        }
    } // namespace

    std::string DetectImageMimeType(std::span<const std::uint8_t> bytes) {
        if (bytes.size() >= 8 && bytes[0] == 0x89 && bytes[1] == 'P' && bytes[2] == 'N' && bytes[3] == 'G') {
            return "image/png";
        }
        if (bytes.size() >= 3 && bytes[0] == 0xFF && bytes[1] == 0xD8 && bytes[2] == 0xFF) {
            return "image/jpeg";
        }
        return {};
    }

    std::optional<GlbModel> TryReadGlb(const std::filesystem::path& path) {
        ReadContext context;
        context.m_pathText = Engine::PathToUtf8(path);
        context.m_folder = path.parent_path();
        const std::optional<std::string> file = Engine::TryReadFile(path);
        if (!file.has_value()) {
            LogReadError(context, "could not open the file.");
            return std::nullopt;
        }
        const std::span<const std::uint8_t> bytes(reinterpret_cast<const std::uint8_t*>(file->data()), file->size());

        std::string_view jsonText;
        std::span<const std::uint8_t> binChunk;
        bool hasBinChunk = false;
        if (bytes.size() >= 4 && ReadU32(bytes, 0) == kGlbMagic) {
            if (!TrySplitGlb(context, bytes, jsonText, binChunk, hasBinChunk)) {
                return std::nullopt;
            }
        } else {
            jsonText = *file; // .gltf の JSON の文
        }
        Engine::JsonParseError parseError;
        const std::optional<Engine::JsonValue> root = Engine::TryParseJson(jsonText, &parseError);
        if (!root.has_value() || !root->IsObject()) {
            LogReadError(context, root.has_value() ? "the JSON is not an object." : std::format("broken JSON ({}).", Engine::DescribeJsonParseError(parseError)));
            return std::nullopt;
        }
        context.m_root = &*root;

        GlbModel model;
        model.m_fileBytes = file->size();
        const Engine::JsonValue* asset = root->Find("asset");
        if (asset == nullptr || !asset->GetMemberString("version").starts_with("2")) {
            LogReadError(context, "asset.version is not 2.x.");
            return std::nullopt;
        }
        model.m_generator = std::string(asset->GetMemberString("generator"));
        model.m_extensionsUsed = ReadStrings(*root, "extensionsUsed");
        for (const std::string& required : ReadStrings(*root, "extensionsRequired")) {
            if (std::find(kSupportedRequiredExtensions.begin(), kSupportedRequiredExtensions.end(), required) == kSupportedRequiredExtensions.end()) {
                LogReadError(context, std::format("the model requires an extension the tool cannot read ({}).", required));
                return std::nullopt;
            }
        }
        if (!TryReadBuffers(context, binChunk, hasBinChunk)) {
            return std::nullopt;
        }

        // 画像（埋め込みは bufferView、外のファイルと data: は uri）
        const std::optional<std::span<const Engine::JsonValue>> images = TryGetArray(context, *root, "images", "images");
        if (!images.has_value()) {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < images->size(); ++i) {
            const Engine::JsonValue& json = (*images)[i];
            GlbImage image;
            image.m_name = std::string(json.GetMemberString("name"));
            const std::optional<int> viewIndex = TryGetIndex(json, "bufferView");
            const Engine::JsonValue* uri = json.Find("uri");
            if (viewIndex.has_value() && *viewIndex >= 0 && static_cast<std::size_t>(*viewIndex) < context.m_bufferViews.size()) {
                const std::span<const std::uint8_t> view = context.m_bufferViews[static_cast<std::size_t>(*viewIndex)].m_bytes;
                image.m_bytes.assign(view.begin(), view.end());
            } else if (uri != nullptr && (!viewIndex.has_value() || *viewIndex < 0)) {
                std::optional<std::vector<std::uint8_t>> loaded = TryLoadUri(context, uri->GetString(), std::format("images[{}]", i));
                if (!loaded.has_value()) {
                    return std::nullopt;
                }
                image.m_bytes = std::move(*loaded);
            } else {
                LogReadError(context, std::format("images[{}] has neither a valid bufferView nor a uri.", i));
                return std::nullopt;
            }
            image.m_mimeType = DetectImageMimeType(image.m_bytes);
            if (image.m_mimeType.empty()) {
                image.m_mimeType = std::string(json.GetMemberString("mimeType"));
            }
            const auto [width, height] = ReadImageSize(image.m_bytes, image.m_mimeType);
            image.m_width = width;
            image.m_height = height;
            model.m_images.push_back(std::move(image));
        }

        const std::optional<std::span<const Engine::JsonValue>> samplers = TryGetArray(context, *root, "samplers", "samplers");
        if (!samplers.has_value()) {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < samplers->size(); ++i) {
            const Engine::JsonValue& json = (*samplers)[i];
            GlbSampler sampler;
            sampler.m_magFilter = json.GetMemberInt("magFilter", -1);
            sampler.m_minFilter = json.GetMemberInt("minFilter", -1);
            sampler.m_wrapS = json.GetMemberInt("wrapS", 10497);
            sampler.m_wrapT = json.GetMemberInt("wrapT", 10497);
            model.m_samplers.push_back(sampler);
        }

        const std::optional<std::span<const Engine::JsonValue>> materials = TryGetArray(context, *root, "materials", "materials");
        if (!materials.has_value()) {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < materials->size(); ++i) {
            GlbMaterial material;
            if (!TryReadMaterial(context, (*materials)[i], std::format("materials[{}]", i), model, material)) {
                return std::nullopt;
            }
            model.m_materials.push_back(std::move(material));
        }

        const std::optional<std::span<const Engine::JsonValue>> meshes = TryGetArray(context, *root, "meshes", "meshes");
        if (!meshes.has_value()) {
            return std::nullopt;
        }
        for (std::size_t i = 0; i < meshes->size(); ++i) {
            const Engine::JsonValue& json = (*meshes)[i];
            GlbMesh mesh;
            mesh.m_name = std::string(json.GetMemberString("name"));
            const Engine::JsonValue* primitives = json.Find("primitives");
            if (primitives == nullptr || primitives->FindArray() == nullptr) {
                LogReadError(context, std::format("meshes[{}] has no primitives.", i));
                return std::nullopt;
            }
            for (std::size_t p = 0; p < primitives->GetSize(); ++p) {
                GlbPrimitive primitive;
                if (!TryReadPrimitive(context, *primitives->At(p), std::format("meshes[{}].primitives[{}]", i, p), primitive)) {
                    return std::nullopt;
                }
                if (primitive.m_material >= 0 && static_cast<std::size_t>(primitive.m_material) >= model.m_materials.size()) {
                    LogReadError(context, std::format("meshes[{}].primitives[{}] points to a missing material ({}).", i, p, primitive.m_material));
                    return std::nullopt;
                }
                mesh.m_primitives.push_back(std::move(primitive));
            }
            model.m_meshes.push_back(std::move(mesh));
        }

        const std::optional<std::span<const Engine::JsonValue>> nodes = TryGetArray(context, *root, "nodes", "nodes");
        if (!nodes.has_value()) {
            return std::nullopt;
        }
        const std::size_t nodeCount = nodes->size();
        for (std::size_t i = 0; i < nodeCount; ++i) {
            const Engine::JsonValue& json = (*nodes)[i];
            GlbNode node;
            node.m_name = std::string(json.GetMemberString("name"));
            const std::optional<int> meshIndex = TryGetIndex(json, "mesh");
            if (!meshIndex.has_value() || (*meshIndex >= 0 && static_cast<std::size_t>(*meshIndex) >= model.m_meshes.size()) || !TryReadNodeMatrix(json, node.m_localMatrix)) {
                LogReadError(context, std::format("nodes[{}] has a broken mesh or transform.", i));
                return std::nullopt;
            }
            node.m_mesh = *meshIndex;
            node.m_hasSkin = json.Find("skin") != nullptr;
            const std::optional<std::span<const Engine::JsonValue>> children = TryGetArray(context, json, "children", std::format("nodes[{}].children", i));
            if (!children.has_value()) {
                return std::nullopt;
            }
            for (const Engine::JsonValue& childJson : *children) {
                const int child = childJson.GetInt(-1);
                if (child < 0 || static_cast<std::size_t>(child) >= nodeCount) {
                    LogReadError(context, std::format("nodes[{}] has a broken child.", i));
                    return std::nullopt;
                }
                node.m_children.push_back(child);
            }
            model.m_nodes.push_back(std::move(node));
        }

        // 描くシーンの根の節（scene、無ければ scenes の 0 番。シーンが無ければ、親の無い節を全部）
        const std::optional<std::span<const Engine::JsonValue>> scenes = TryGetArray(context, *root, "scenes", "scenes");
        const std::optional<int> sceneIndex = TryGetIndex(*root, "scene");
        if (!scenes.has_value() || !sceneIndex.has_value()) {
            if (scenes.has_value()) {
                LogReadError(context, "scene is broken.");
            }
            return std::nullopt;
        }
        if (!scenes->empty()) {
            const std::size_t chosen = *sceneIndex >= 0 ? static_cast<std::size_t>(*sceneIndex) : 0;
            if (chosen >= scenes->size()) {
                LogReadError(context, std::format("scene {} is missing.", chosen));
                return std::nullopt;
            }
            const std::optional<std::span<const Engine::JsonValue>> sceneNodes = TryGetArray(context, (*scenes)[chosen], "nodes", std::format("scenes[{}].nodes", chosen));
            if (!sceneNodes.has_value()) {
                return std::nullopt;
            }
            for (const Engine::JsonValue& sceneNode : *sceneNodes) {
                const int nodeIndex = sceneNode.GetInt(-1);
                if (nodeIndex < 0 || static_cast<std::size_t>(nodeIndex) >= nodeCount) {
                    LogReadError(context, std::format("scenes[{}] has a broken node.", chosen));
                    return std::nullopt;
                }
                model.m_sceneRoots.push_back(nodeIndex);
            }
        } else {
            std::vector<bool> hasParent(nodeCount, false);
            for (const GlbNode& node : model.m_nodes) {
                for (const int child : node.m_children) {
                    hasParent[static_cast<std::size_t>(child)] = true;
                }
            }
            for (std::size_t n = 0; n < nodeCount; ++n) {
                if (!hasParent[n]) {
                    model.m_sceneRoots.push_back(static_cast<int>(n));
                }
            }
        }
        const Engine::JsonValue* animations = root->Find("animations");
        model.m_animationCount = animations != nullptr ? animations->GetSize() : 0;
        return model;
    }

    std::optional<std::vector<std::uint8_t>> TryMakeGlbBytes(const GlbOutput& output) {
        WriteContext context;
        Engine::JsonValue primitives = Engine::JsonValue::MakeArray();
        for (const GlbOutputPrimitive& primitive : output.m_primitives) {
            Engine::JsonValue attributes = Engine::JsonValue::MakeObject();
            attributes.Set("POSITION", WriteAttribute(context, primitive.m_positions, "VEC3", true));
            if (!primitive.m_normals.empty()) {
                attributes.Set("NORMAL", WriteAttribute(context, primitive.m_normals, "VEC3", false));
            }
            if (!primitive.m_texCoords.empty()) {
                attributes.Set("TEXCOORD_0", WriteAttribute(context, primitive.m_texCoords, "VEC2", false));
            }
            // 頂点が 65,535 以下なら 16 ビットのインデックス（65,535 は、帯の区切りの値なので使わない）
            std::size_t indicesAccessor = 0;
            if (primitive.m_positions.size() <= 65535) {
                std::vector<std::uint16_t> indices(primitive.m_indices.size());
                for (std::size_t i = 0; i < indices.size(); ++i) {
                    indices[i] = static_cast<std::uint16_t>(primitive.m_indices[i]); // 頂点が 65,535 以下なので収まる
                }
                const std::size_t view = context.AddView(indices.data(), indices.size() * sizeof(std::uint16_t), kTargetElementArrayBuffer);
                indicesAccessor = context.AddAccessor(view, kComponentUnsignedShort, indices.size(), "SCALAR");
            } else {
                const std::size_t view = context.AddView(primitive.m_indices.data(), primitive.m_indices.size() * sizeof(std::uint32_t), kTargetElementArrayBuffer);
                indicesAccessor = context.AddAccessor(view, kComponentUnsignedInt, primitive.m_indices.size(), "SCALAR");
            }
            Engine::JsonValue json = Engine::JsonValue::MakeObject();
            json.Set("attributes", std::move(attributes));
            json.Set("indices", indicesAccessor);
            json.Set("material", primitive.m_material);
            primitives.Add(std::move(json));
        }

        // 材質（テクスチャは、画像とサンプラーの組ごとに作る）
        std::vector<std::pair<int, int>> textures;
        bool hasUnlit = false;             // どれかの材質が光を当てない印を持つか（extensionsUsed に書く）
        bool hasEmissiveStrength = false;  // どれかの材質が発光の強さ（1 でない）を持つか（同上）
        Engine::JsonValue materials = Engine::JsonValue::MakeArray();
        for (const GlbMaterial& material : output.m_materials) {
            materials.Add(MakeMaterialJson(material, textures));
            hasUnlit = hasUnlit || material.m_isUnlit;
            hasEmissiveStrength = hasEmissiveStrength || material.m_emissiveStrength != 1.0f;
        }

        Engine::JsonValue images = Engine::JsonValue::MakeArray();
        for (const GlbImage& image : output.m_images) {
            const std::size_t view = context.AddView(image.m_bytes.data(), image.m_bytes.size(), 0);
            Engine::JsonValue json = Engine::JsonValue::MakeObject();
            if (!image.m_name.empty()) {
                json.Set("name", image.m_name);
            }
            json.Set("bufferView", view);
            json.Set("mimeType", image.m_mimeType);
            images.Add(std::move(json));
        }
        Engine::JsonValue samplers = Engine::JsonValue::MakeArray();
        for (const GlbSampler& sampler : output.m_samplers) {
            Engine::JsonValue json = Engine::JsonValue::MakeObject();
            if (sampler.m_magFilter >= 0) {
                json.Set("magFilter", sampler.m_magFilter);
            }
            if (sampler.m_minFilter >= 0) {
                json.Set("minFilter", sampler.m_minFilter);
            }
            if (sampler.m_wrapS != 10497) {
                json.Set("wrapS", sampler.m_wrapS);
            }
            if (sampler.m_wrapT != 10497) {
                json.Set("wrapT", sampler.m_wrapT);
            }
            samplers.Add(std::move(json));
        }
        Engine::JsonValue textureArray = Engine::JsonValue::MakeArray();
        for (const auto& [image, sampler] : textures) {
            Engine::JsonValue json = Engine::JsonValue::MakeObject();
            if (sampler >= 0) {
                json.Set("sampler", sampler);
            }
            json.Set("source", image);
            textureArray.Add(std::move(json));
        }

        Engine::JsonValue root = Engine::JsonValue::MakeObject();
        Engine::JsonValue asset = Engine::JsonValue::MakeObject();
        asset.Set("version", "2.0");
        if (!output.m_generator.empty()) {
            asset.Set("generator", output.m_generator);
        }
        root.Set("asset", std::move(asset));
        if (hasUnlit || hasEmissiveStrength) {
            Engine::JsonValue used = Engine::JsonValue::MakeArray();
            if (hasUnlit) {
                used.Add("KHR_materials_unlit");
            }
            if (hasEmissiveStrength) {
                used.Add("KHR_materials_emissive_strength");
            }
            root.Set("extensionsUsed", std::move(used));
        }
        root.Set("scene", 0);
        Engine::JsonValue sceneNodes = Engine::JsonValue::MakeArray();
        sceneNodes.Add(0);
        Engine::JsonValue scene = Engine::JsonValue::MakeObject();
        scene.Set("nodes", std::move(sceneNodes));
        Engine::JsonValue scenes = Engine::JsonValue::MakeArray();
        scenes.Add(std::move(scene));
        root.Set("scenes", std::move(scenes));
        Engine::JsonValue node = Engine::JsonValue::MakeObject();
        node.Set("name", output.m_name);
        node.Set("mesh", 0);
        Engine::JsonValue nodes = Engine::JsonValue::MakeArray();
        nodes.Add(std::move(node));
        root.Set("nodes", std::move(nodes));
        Engine::JsonValue mesh = Engine::JsonValue::MakeObject();
        mesh.Set("name", output.m_name);
        mesh.Set("primitives", std::move(primitives));
        Engine::JsonValue meshes = Engine::JsonValue::MakeArray();
        meshes.Add(std::move(mesh));
        root.Set("meshes", std::move(meshes));
        if (materials.GetSize() > 0) {
            root.Set("materials", std::move(materials));
        }
        if (textureArray.GetSize() > 0) {
            root.Set("textures", std::move(textureArray));
        }
        if (images.GetSize() > 0) {
            root.Set("images", std::move(images));
        }
        if (samplers.GetSize() > 0) {
            root.Set("samplers", std::move(samplers));
        }
        while (context.m_bin.size() % 4 != 0) {
            context.m_bin.push_back(0);
        }
        Engine::JsonValue buffer = Engine::JsonValue::MakeObject();
        buffer.Set("byteLength", context.m_bin.size());
        Engine::JsonValue buffers = Engine::JsonValue::MakeArray();
        buffers.Add(std::move(buffer));
        root.Set("buffers", std::move(buffers));
        root.Set("bufferViews", std::move(context.m_bufferViews));
        root.Set("accessors", std::move(context.m_accessors));

        // GLB: 頭（12 バイト）、JSON の塊（空白で 4 バイトにそろえる）、BIN の塊（0 でそろえてある）
        std::string json = Engine::WriteJson(root, Engine::JsonWriteStyle::Compact);
        while (json.size() % 4 != 0) {
            json += ' ';
        }
        const std::size_t total = kGlbHeaderBytes + kChunkHeaderBytes + json.size() + kChunkHeaderBytes + context.m_bin.size();
        if (total > std::numeric_limits<std::uint32_t>::max()) {
            // GLB の頭と塊の長さは 32 ビット（4 GiB まで）。超えると長さが切れて壊れた形になるので、書かない
            ENGINE_LOG_ERROR(std::format("failed: the GLB would be {} bytes (over 4 GiB, the GLB limit).", total));
            return std::nullopt;
        }
        std::vector<std::uint8_t> bytes;
        bytes.reserve(total);
        AppendU32(bytes, kGlbMagic);
        AppendU32(bytes, kGlbVersion);
        AppendU32(bytes, static_cast<std::uint32_t>(total));
        AppendU32(bytes, static_cast<std::uint32_t>(json.size()));
        AppendU32(bytes, kChunkTypeJson);
        bytes.insert(bytes.end(), json.begin(), json.end());
        AppendU32(bytes, static_cast<std::uint32_t>(context.m_bin.size()));
        AppendU32(bytes, kChunkTypeBin);
        bytes.insert(bytes.end(), context.m_bin.begin(), context.m_bin.end());
        return bytes;
    }
} // namespace MeshReduce
