#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

#include <wrl/client.h>

#include "Engine/Graphics/Resources/ImageLoader.h"
#include "GlbDocument.h"

struct IWICImagingFactory;

namespace MeshReduce {
    /// @brief 画像の使い道（縮めるときの平均の取り方と、書き出す形式を決める）。
    struct ImageUsage final {
        bool m_isColor = false;      ///< 色の絵（基本色か発光）として使う（sRGB の値を線形に直して平均する。書き出しは JPEG か、アルファが要れば PNG）
        bool m_isData = false;       ///< データの絵（法線、金属と粗さ、遮蔽）として使う（値のまま平均する。書き出しは元と同じ形式）
        bool m_isAlphaNeeded = false; ///< アルファを使う材質（MASK か BLEND）の基本色（アルファを残す）
    };

    /// @brief 縮めた画像（GLB に入れるファイルのバイト）。
    struct ShrunkImage final {
        std::string m_mimeType;            ///< "image/jpeg" か "image/png"
        std::vector<std::uint8_t> m_bytes; ///< 画像のファイルのバイト
        std::uint32_t m_width = 0;
        std::uint32_t m_height = 0;
        std::uint32_t m_sourceWidth = 0;
        std::uint32_t m_sourceHeight = 0;
        bool m_isReencoded = false; ///< 解いて書き直したか（false は、元のバイトのまま）
    };

    /// @brief 画像を縮めて、JPEG か PNG に書き直す（Windows の WIC で読み書きする。COM の初期化が要る）。
    /// @note  縮めるのは、長い辺が上限を超える画像だけ。上限の中の JPEG と PNG は、使い道とアルファを見ずに元のバイトのまま使う（質を落とさない。JPEG に
    ///        アルファは無く、PNG はアルファを残すので、要るアルファは失われない）。
    ///        縮め方は面積の平均（出力の 1 画素が覆う元の画素を、重なった面積で重み付けして平均する）。色の絵は、sRGB の値を線形に直して平均し、
    ///        sRGB に戻す（明るさの違う細かい模様が暗くならない）。アルファを残す絵は、色にアルファを掛けてから平均する（透明の画素の色を混ぜない）。
    class TextureShrinker final {
    public:
        TextureShrinker();
        ~TextureShrinker(); // ComPtr<IWICImagingFactory> を前方宣言のまま持つので、.cpp で定義する
        TextureShrinker(const TextureShrinker&) = delete;
        TextureShrinker& operator=(const TextureShrinker&) = delete;

        /// @brief WIC のファクトリを作る。作成済みなら何もせず true。
        /// @return 作れたら true（COM を初期化していなければ Error を出して false）
        [[nodiscard]] bool Initialize();

        /// @brief ファクトリを手放す。何度呼んでもよい。
        void Finalize();

        /// @brief 画像を縮める（要らなければ元のまま）。
        /// @param image        元の画像
        /// @param usage        使い道
        /// @param maxSize      長い辺の上限（0 なら縮めない）
        /// @param jpegQuality  JPEG で書くときの質（1〜100）
        /// @param name         Error の文に出す名前
        /// @return できなければ std::nullopt（Error を出す）
        [[nodiscard]] std::optional<ShrunkImage> TryShrink(const GlbImage& image, const ImageUsage& usage, std::uint32_t maxSize, int jpegQuality, std::string_view name) const;

        /// @brief 画像のファイルのバイトを解いて RGBA8 にする（テクスチャの枚のまとめ、島の色のにじませ、見比べの絵が使う）。
        /// @return 解けなければ std::nullopt（Error は Engine の ImageLoader が出す）
        [[nodiscard]] std::optional<Engine::ImageData> TryDecode(const GlbImage& image, std::string_view name) const;

        /// @brief RGBA8 の画像を、JPEG か PNG のファイルのバイトにする（メモリの中に書く）。
        /// @param isPng       PNG で書くか（false は JPEG）
        /// @param hasAlpha    アルファを残すか（PNG だけ。32bppBGRA で書く。ほかは 24bppBGR）
        /// @param jpegQuality JPEG の質（1〜100）
        /// @return できなければ std::nullopt（Error を出す）
        [[nodiscard]] std::optional<std::vector<std::uint8_t>> TryEncode(const Engine::ImageData& image, bool isPng, bool hasAlpha, int jpegQuality, std::string_view name) const;

        /// @brief RGBA8 の画像を、面積の平均で width × height に縮める（TryShrink と同じ縮め方）。
        /// @param isColor         sRGB の値を線形に直して平均するか（色の絵）
        /// @param isPremultiplied 色にアルファを掛けてから平均するか（アルファを残す絵）
        [[nodiscard]] static Engine::ImageData Resize(const Engine::ImageData& image, std::uint32_t width, std::uint32_t height, bool isColor, bool isPremultiplied);

        /// @brief 長い辺を上限に収めた大きさ（縦横の比を保つ。TryShrink と同じ決め方）。
        /// @param maxSize 長い辺の上限（0 か、上限の中なら元の大きさのまま）
        /// @return 幅と高さ（どちらも 1 以上）
        [[nodiscard]] static std::pair<std::uint32_t, std::uint32_t> FitSize(std::uint32_t width, std::uint32_t height, std::uint32_t maxSize);

    private:
        Engine::ImageLoader m_loader;
        Microsoft::WRL::ComPtr<IWICImagingFactory> m_factory;
    };
} // namespace MeshReduce
