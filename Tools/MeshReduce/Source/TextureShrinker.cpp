#include "TextureShrinker.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <format>
#include <limits>
#include <span>

#include <Windows.h>
#include <objbase.h>
#include <wincodec.h>

#include "Engine/Graphics/Resources/ImageData.h"
#include "Engine/Utility/Logger.h"
#include "Engine/Utility/StringConvert.h"

namespace MeshReduce {
    namespace {
        /// @brief 面積の平均の 1 つの取り口（元の画素の番号と、その重み）。
        struct Tap final {
            std::uint32_t m_source = 0;
            float m_weight = 0.0f;
        };

        /// @brief 出力の 1 列（か 1 行）ごとに、覆う元の画素と重なった面積の重みの並びを作る（重みの和は 1）。
        [[nodiscard]] std::vector<std::vector<Tap>> MakeTaps(std::uint32_t sourceSize, std::uint32_t targetSize) {
            std::vector<std::vector<Tap>> taps(targetSize);
            const double scale = static_cast<double>(sourceSize) / static_cast<double>(targetSize);
            for (std::uint32_t d = 0; d < targetSize; ++d) {
                const double start = d * scale;
                const double end = (d + 1) * scale;
                const auto first = static_cast<std::uint32_t>(std::floor(start));
                const auto last = std::min(static_cast<std::uint32_t>(std::ceil(end)), sourceSize);
                for (std::uint32_t s = first; s < last; ++s) {
                    const double overlap = std::min(end, static_cast<double>(s) + 1.0) - std::max(start, static_cast<double>(s));
                    if (overlap > 0.0) {
                        taps[d].push_back(Tap{ s, static_cast<float>(overlap / scale) });
                    }
                }
            }
            return taps;
        }

        /// @brief sRGB の 8 ビットの値を線形の値（0〜1）にする表。
        [[nodiscard]] const std::array<float, 256>& GetSrgbToLinearTable() {
            static const std::array<float, 256> table = [] {
                std::array<float, 256> result{};
                for (std::size_t i = 0; i < result.size(); ++i) {
                    const double c = static_cast<double>(i) / 255.0;
                    result[i] = static_cast<float>(c <= 0.04045 ? c / 12.92 : std::pow((c + 0.055) / 1.055, 2.4));
                }
                return result;
            }();
            return table;
        }

        /// @brief 線形の値（0〜1）を sRGB の 8 ビットの値にする。
        [[nodiscard]] std::uint8_t LinearToSrgbByte(float value) {
            const double c = std::clamp(static_cast<double>(value), 0.0, 1.0);
            const double srgb = c <= 0.0031308 ? c * 12.92 : 1.055 * std::pow(c, 1.0 / 2.4) - 0.055;
            return static_cast<std::uint8_t>(std::lround(std::clamp(srgb, 0.0, 1.0) * 255.0));
        }

        /// @brief 0〜1 の値を 8 ビットにする。
        [[nodiscard]] std::uint8_t UnitToByte(float value) {
            return static_cast<std::uint8_t>(std::lround(std::clamp(static_cast<double>(value), 0.0, 1.0) * 255.0));
        }

        /// @brief RGBA8 の画像を、面積の平均で縮める。
        /// @param isColor         sRGB の値を線形に直して平均するか（色の絵）
        /// @param isPremultiplied 色にアルファを掛けてから平均するか（アルファを残す絵）
        [[nodiscard]] Engine::ImageData Resample(const Engine::ImageData& source, std::uint32_t width, std::uint32_t height, bool isColor, bool isPremultiplied) {
            const std::vector<std::vector<Tap>> columnTaps = MakeTaps(source.m_width, width);
            const std::vector<std::vector<Tap>> rowTaps = MakeTaps(source.m_height, height);
            const std::array<float, 256>& toLinear = GetSrgbToLinearTable();
            Engine::ImageData result;
            result.m_width = width;
            result.m_height = height;
            result.m_pixels.resize(static_cast<std::size_t>(width) * height * 4);
            std::vector<float> row(static_cast<std::size_t>(width) * 4);
            std::vector<float> sum(static_cast<std::size_t>(width) * 4);
            const std::size_t sourceStride = static_cast<std::size_t>(source.m_width) * 4;
            for (std::uint32_t y = 0; y < height; ++y) {
                std::fill(sum.begin(), sum.end(), 0.0f);
                for (const Tap& rowTap : rowTaps[y]) {
                    const std::uint8_t* sourceRow = source.m_pixels.data() + rowTap.m_source * sourceStride;
                    // 元の 1 行を、出力の幅に縮める
                    for (std::uint32_t x = 0; x < width; ++x) {
                        float r = 0.0f;
                        float g = 0.0f;
                        float b = 0.0f;
                        float a = 0.0f;
                        for (const Tap& columnTap : columnTaps[x]) {
                            const std::uint8_t* pixel = sourceRow + static_cast<std::size_t>(columnTap.m_source) * 4;
                            const float alpha = static_cast<float>(pixel[3]) / 255.0f;
                            float cr = isColor ? toLinear[pixel[0]] : static_cast<float>(pixel[0]) / 255.0f;
                            float cg = isColor ? toLinear[pixel[1]] : static_cast<float>(pixel[1]) / 255.0f;
                            float cb = isColor ? toLinear[pixel[2]] : static_cast<float>(pixel[2]) / 255.0f;
                            if (isPremultiplied) {
                                cr *= alpha;
                                cg *= alpha;
                                cb *= alpha;
                            }
                            r += columnTap.m_weight * cr;
                            g += columnTap.m_weight * cg;
                            b += columnTap.m_weight * cb;
                            a += columnTap.m_weight * alpha;
                        }
                        float* out = row.data() + static_cast<std::size_t>(x) * 4;
                        out[0] = r;
                        out[1] = g;
                        out[2] = b;
                        out[3] = a;
                    }
                    for (std::size_t i = 0; i < row.size(); ++i) {
                        sum[i] += rowTap.m_weight * row[i];
                    }
                }
                std::uint8_t* target = result.m_pixels.data() + static_cast<std::size_t>(y) * width * 4;
                for (std::uint32_t x = 0; x < width; ++x) {
                    const float* value = sum.data() + static_cast<std::size_t>(x) * 4;
                    float r = value[0];
                    float g = value[1];
                    float b = value[2];
                    const float a = value[3];
                    if (isPremultiplied && a > 0.0f) {
                        r /= a;
                        g /= a;
                        b /= a;
                    }
                    target[x * 4 + 0] = isColor ? LinearToSrgbByte(r) : UnitToByte(r);
                    target[x * 4 + 1] = isColor ? LinearToSrgbByte(g) : UnitToByte(g);
                    target[x * 4 + 2] = isColor ? LinearToSrgbByte(b) : UnitToByte(b);
                    target[x * 4 + 3] = UnitToByte(a);
                }
            }
            return result;
        }

        /// @brief WIC の呼び出しが失敗したときのログの文。
        [[nodiscard]] std::string FormatWicFailure(std::string_view api, HRESULT result, std::string_view name) {
            return std::format("failed: {} (hr=0x{:08X}, {}).", api, static_cast<unsigned int>(result), name);
        }

        /// @brief RGBA8 の画像を、WIC で JPEG か PNG のファイルのバイトにする（メモリの中に書く）。
        /// @param isPng      PNG で書くか（false は JPEG）
        /// @param hasAlpha   アルファを残すか（PNG だけ。32bppBGRA で書く。ほかは 24bppBGR）
        [[nodiscard]] std::optional<std::vector<std::uint8_t>> TryEncodeWic(IWICImagingFactory& factory, const Engine::ImageData& image, bool isPng, bool hasAlpha,
                                                                         int jpegQuality, std::string_view name) {
            Microsoft::WRL::ComPtr<IStream> stream;
            HRESULT result = ::CreateStreamOnHGlobal(nullptr, TRUE, stream.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(FormatWicFailure("CreateStreamOnHGlobal", result, name));
                return std::nullopt;
            }
            Microsoft::WRL::ComPtr<IWICBitmapEncoder> encoder;
            result = factory.CreateEncoder(isPng ? GUID_ContainerFormatPng : GUID_ContainerFormatJpeg, nullptr, encoder.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(FormatWicFailure("IWICImagingFactory::CreateEncoder", result, name));
                return std::nullopt;
            }
            result = encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache);
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(FormatWicFailure("IWICBitmapEncoder::Initialize", result, name));
                return std::nullopt;
            }
            Microsoft::WRL::ComPtr<IWICBitmapFrameEncode> frame;
            Microsoft::WRL::ComPtr<IPropertyBag2> properties;
            result = encoder->CreateNewFrame(frame.GetAddressOf(), properties.GetAddressOf());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(FormatWicFailure("IWICBitmapEncoder::CreateNewFrame", result, name));
                return std::nullopt;
            }
            if (!isPng) {
                // JPEG の質（0〜1）
                PROPBAG2 option{};
                wchar_t optionName[] = L"ImageQuality";
                option.pstrName = optionName;
                VARIANT value{};
                value.vt = VT_R4;
                value.fltVal = static_cast<float>(jpegQuality) / 100.0f;
                result = properties->Write(1, &option, &value);
                if (FAILED(result)) {
                    ENGINE_LOG_ERROR(FormatWicFailure("IPropertyBag2::Write (ImageQuality)", result, name));
                    return std::nullopt;
                }
            }
            result = frame->Initialize(properties.Get());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(FormatWicFailure("IWICBitmapFrameEncode::Initialize", result, name));
                return std::nullopt;
            }
            result = frame->SetSize(image.m_width, image.m_height);
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(FormatWicFailure("IWICBitmapFrameEncode::SetSize", result, name));
                return std::nullopt;
            }
            const bool isBgra = isPng && hasAlpha;
            const WICPixelFormatGUID requested = isBgra ? GUID_WICPixelFormat32bppBGRA : GUID_WICPixelFormat24bppBGR;
            WICPixelFormatGUID format = requested;
            result = frame->SetPixelFormat(&format);
            if (FAILED(result) || std::memcmp(&format, &requested, sizeof(format)) != 0) {
                ENGINE_LOG_ERROR(FormatWicFailure("IWICBitmapFrameEncode::SetPixelFormat", FAILED(result) ? result : E_FAIL, name));
                return std::nullopt;
            }
            // RGBA を BGR か BGRA に並べ替える
            const std::uint32_t bytesPerPixel = isBgra ? 4 : 3;
            const std::size_t stride = static_cast<std::size_t>(image.m_width) * bytesPerPixel;
            std::vector<std::uint8_t> pixels(stride * image.m_height);
            const std::size_t pixelCount = static_cast<std::size_t>(image.m_width) * image.m_height;
            for (std::size_t i = 0; i < pixelCount; ++i) {
                const std::uint8_t* source = image.m_pixels.data() + i * 4;
                std::uint8_t* target = pixels.data() + i * bytesPerPixel;
                target[0] = source[2];
                target[1] = source[1];
                target[2] = source[0];
                if (isBgra) {
                    target[3] = source[3];
                }
            }
            if (stride > std::numeric_limits<UINT>::max() || pixels.size() > std::numeric_limits<UINT>::max()) {
                ENGINE_LOG_ERROR(std::format("failed: the image is too large to encode ({}).", name));
                return std::nullopt;
            }
            result = frame->WritePixels(image.m_height, static_cast<UINT>(stride), static_cast<UINT>(pixels.size()), pixels.data());
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(FormatWicFailure("IWICBitmapFrameEncode::WritePixels", result, name));
                return std::nullopt;
            }
            result = frame->Commit();
            if (SUCCEEDED(result)) {
                result = encoder->Commit();
            }
            if (FAILED(result)) {
                ENGINE_LOG_ERROR(FormatWicFailure("Commit", result, name));
                return std::nullopt;
            }
            // 書いたバイトを読み出す
            STATSTG stat{};
            result = stream->Stat(&stat, STATFLAG_NONAME);
            if (FAILED(result) || stat.cbSize.QuadPart > std::numeric_limits<ULONG>::max()) {
                ENGINE_LOG_ERROR(FormatWicFailure("IStream::Stat", FAILED(result) ? result : E_FAIL, name));
                return std::nullopt;
            }
            std::vector<std::uint8_t> bytes(static_cast<std::size_t>(stat.cbSize.QuadPart));
            LARGE_INTEGER zero{};
            result = stream->Seek(zero, STREAM_SEEK_SET, nullptr);
            ULONG read = 0;
            if (SUCCEEDED(result)) {
                result = stream->Read(bytes.data(), static_cast<ULONG>(bytes.size()), &read);
            }
            if (FAILED(result) || read != bytes.size()) {
                ENGINE_LOG_ERROR(FormatWicFailure("IStream::Read", FAILED(result) ? result : E_FAIL, name));
                return std::nullopt;
            }
            return bytes;
        }
    } // namespace

    std::optional<Engine::ImageData> TextureShrinker::TryDecode(const GlbImage& image, std::string_view name) const {
        if (m_factory == nullptr) {
            ENGINE_LOG_ERROR(std::format("failed: TextureShrinker is not initialized ({}).", name));
            return std::nullopt;
        }
        const std::filesystem::path namePath = Engine::TryUtf8ToPath(name).value_or(std::filesystem::path(L"image"));
        return m_loader.TryLoadFromMemory(image.m_bytes, namePath);
    }

    std::optional<std::vector<std::uint8_t>> TextureShrinker::TryEncode(const Engine::ImageData& image, bool isPng, bool hasAlpha, int jpegQuality, std::string_view name) const {
        if (m_factory == nullptr) {
            ENGINE_LOG_ERROR(std::format("failed: TextureShrinker is not initialized ({}).", name));
            return std::nullopt;
        }
        return TryEncodeWic(*m_factory.Get(), image, isPng, hasAlpha, jpegQuality, name);
    }

    Engine::ImageData TextureShrinker::Resize(const Engine::ImageData& image, std::uint32_t width, std::uint32_t height, bool isColor, bool isPremultiplied) {
        return Resample(image, width, height, isColor, isPremultiplied);
    }

    std::pair<std::uint32_t, std::uint32_t> TextureShrinker::FitSize(std::uint32_t width, std::uint32_t height, std::uint32_t maxSize) {
        const std::uint32_t longest = std::max(width, height);
        if (maxSize == 0 || longest <= maxSize) {
            return { std::max<std::uint32_t>(1, width), std::max<std::uint32_t>(1, height) };
        }
        const double scale = static_cast<double>(maxSize) / static_cast<double>(longest);
        return { std::max<std::uint32_t>(1, static_cast<std::uint32_t>(std::lround(width * scale))),
                 std::max<std::uint32_t>(1, static_cast<std::uint32_t>(std::lround(height * scale))) };
    }

    TextureShrinker::TextureShrinker() = default;

    TextureShrinker::~TextureShrinker() {
        Finalize();
    }

    bool TextureShrinker::Initialize() {
        if (m_factory != nullptr) {
            return true;
        }
        if (!m_loader.Initialize()) {
            return false;
        }
        const HRESULT result = ::CoCreateInstance(CLSID_WICImagingFactory2, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(m_factory.GetAddressOf()));
        if (FAILED(result)) {
            ENGINE_LOG_ERROR(std::format("failed: CoCreateInstance for the WIC imaging factory (hr=0x{:08X}). Call CoInitializeEx first.", static_cast<unsigned int>(result)));
            m_loader.Finalize();
            return false;
        }
        return true;
    }

    void TextureShrinker::Finalize() {
        m_factory.Reset();
        m_loader.Finalize();
    }

    std::optional<ShrunkImage> TextureShrinker::TryShrink(const GlbImage& image, const ImageUsage& usage, std::uint32_t maxSize, int jpegQuality, std::string_view name) const {
        ShrunkImage shrunk;
        shrunk.m_sourceWidth = image.m_width;
        shrunk.m_sourceHeight = image.m_height;
        const bool isKnownFormat = image.m_mimeType == "image/jpeg" || image.m_mimeType == "image/png";
        const std::uint32_t longest = std::max(image.m_width, image.m_height);
        // 縮めなくてよく、JPEG か PNG なら、元のバイトのまま（質を落とさない）
        if (isKnownFormat && longest > 0 && (maxSize == 0 || longest <= maxSize)) {
            shrunk.m_mimeType = image.m_mimeType;
            shrunk.m_bytes = image.m_bytes;
            shrunk.m_width = image.m_width;
            shrunk.m_height = image.m_height;
            return shrunk;
        }
        if (m_factory == nullptr) {
            ENGINE_LOG_ERROR(std::format("failed: TextureShrinker is not initialized ({}).", name));
            return std::nullopt;
        }
        const std::filesystem::path namePath = Engine::TryUtf8ToPath(name).value_or(std::filesystem::path(L"image"));
        const std::optional<Engine::ImageData> decoded = m_loader.TryLoadFromMemory(image.m_bytes, namePath);
        if (!decoded.has_value()) {
            return std::nullopt; // Error は ImageLoader が出す
        }
        shrunk.m_sourceWidth = decoded->m_width;
        shrunk.m_sourceHeight = decoded->m_height;
        const auto [width, height] = FitSize(decoded->m_width, decoded->m_height, maxSize);

        // アルファを残すのは、アルファを使う材質の色の絵で、透明の画素がある物だけ
        bool hasTransparency = false;
        if (usage.m_isAlphaNeeded) {
            for (std::size_t i = 3; i < decoded->m_pixels.size(); i += 4) {
                if (decoded->m_pixels[i] != 255) {
                    hasTransparency = true;
                    break;
                }
            }
        }
        const bool isColor = usage.m_isColor;
        const Engine::ImageData resized = (width == decoded->m_width && height == decoded->m_height) ? *decoded : Resample(*decoded, width, height, isColor, hasTransparency);

        // 書き出す形式: 色の絵は JPEG（アルファを残すなら PNG）。データの絵は元と同じ形式（分からなければ PNG）
        bool isPng = false;
        if (isColor) {
            isPng = hasTransparency;
        } else {
            isPng = image.m_mimeType != "image/jpeg";
        }
        std::optional<std::vector<std::uint8_t>> bytes = TryEncodeWic(*m_factory.Get(), resized, isPng, hasTransparency, jpegQuality, name);
        if (!bytes.has_value()) {
            return std::nullopt;
        }
        shrunk.m_mimeType = isPng ? "image/png" : "image/jpeg";
        shrunk.m_bytes = std::move(*bytes);
        shrunk.m_width = width;
        shrunk.m_height = height;
        shrunk.m_isReencoded = true;
        return shrunk;
    }
} // namespace MeshReduce
