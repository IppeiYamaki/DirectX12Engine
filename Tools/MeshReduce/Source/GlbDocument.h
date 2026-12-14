#pragma once

// GLB の読みと書きの型と関数をまとめて置く（CPP-HDR-005 の 1 ファイル 1 型から外す訳: 読みの GlbModel と書きの GlbOutput と、両方が使う材質・画像・
// サンプラーは、どれも glTF の形の写しで、1 つのファイルに並べると読みと書きの対応を 1 か所で見られるため）。

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace MeshReduce {
    /// @brief glTF のサンプラーの値（samplers。書いていない欄は glTF の既定）。
    struct GlbSampler final {
        int m_magFilter = -1;   ///< magFilter（書いていなければ -1）
        int m_minFilter = -1;   ///< minFilter（書いていなければ -1）
        int m_wrapS = 10497;    ///< wrapS（既定 REPEAT）
        int m_wrapT = 10497;    ///< wrapT（既定 REPEAT）

        [[nodiscard]] bool operator==(const GlbSampler& other) const = default;
    };

    /// @brief 画像（images）。埋め込みの画像も外のファイルの画像も、ファイルのバイトのまま持つ。
    struct GlbImage final {
        std::string m_name;                ///< images の name（無ければ空）
        std::string m_mimeType;            ///< バイトの頭から決めた形式（"image/jpeg"、"image/png"。どちらでもなければ書いてあった mimeType か空）
        std::vector<std::uint8_t> m_bytes; ///< 画像のファイルのバイト
        std::uint32_t m_width = 0;         ///< 画像の頭から読んだ幅（JPEG と PNG だけ。読めなければ 0）
        std::uint32_t m_height = 0;        ///< 画像の頭から読んだ高さ（同上）
    };

    /// @brief 材質が使うテクスチャの参照（textureInfo。textures を解き、画像とサンプラーの番号にした物）。
    struct GlbTextureRef final {
        int m_image = -1;   ///< 画像の番号（GlbModel::m_images。テクスチャ無しは -1）
        int m_sampler = -1; ///< サンプラーの番号（GlbModel::m_samplers。書いていなければ -1 で、glTF の既定）
        int m_texCoord = 0; ///< 使う UV の組（TEXCOORD_<n>）

        [[nodiscard]] bool IsEmpty() const { return m_image < 0; }
        [[nodiscard]] bool operator==(const GlbTextureRef& other) const = default;
    };

    /// @brief 材質のアルファの使い方（alphaMode）。
    enum class GlbAlphaMode : std::uint8_t {
        Opaque,
        Mask,
        Blend,
    };

    /// @brief 材質（materials。道具が読み書きする欄だけ。値は glTF のまま（線形の色））。
    struct GlbMaterial final {
        std::string m_name;
        std::array<float, 4> m_baseColorFactor{ 1.0f, 1.0f, 1.0f, 1.0f };
        GlbTextureRef m_baseColorTexture;
        float m_metallicFactor = 1.0f;
        float m_roughnessFactor = 1.0f;
        GlbTextureRef m_metallicRoughnessTexture;
        GlbTextureRef m_normalTexture;
        float m_normalScale = 1.0f;
        GlbTextureRef m_occlusionTexture;
        float m_occlusionStrength = 1.0f;
        GlbTextureRef m_emissiveTexture;
        std::array<float, 3> m_emissiveFactor{ 0.0f, 0.0f, 0.0f };
        float m_emissiveStrength = 1.0f; ///< KHR_materials_emissive_strength（無ければ 1）
        GlbAlphaMode m_alphaMode = GlbAlphaMode::Opaque;
        float m_alphaCutoff = 0.5f;
        bool m_isDoubleSided = false;
        bool m_isUnlit = false; ///< KHR_materials_unlit がある

        [[nodiscard]] bool operator==(const GlbMaterial& other) const = default;
    };

    /// @brief 1 つの部分（primitive）の頂点と三角形。accessor を解いて、float と 32 ビットのインデックスの三角形の並びにした物。
    struct GlbPrimitive final {
        std::vector<std::array<float, 3>> m_positions; ///< POSITION
        std::vector<std::array<float, 3>> m_normals;   ///< NORMAL（無ければ空）
        std::vector<std::array<float, 2>> m_texCoords; ///< TEXCOORD_0（無ければ空）
        std::vector<std::uint32_t> m_indices;          ///< 三角形（3 つずつ。帯と扇は三角形の並びに直してある。インデックスの無い部分は 0, 1, 2, …）
        int m_material = -1;                           ///< 材質の番号（GlbModel::m_materials。書いていなければ -1 で、glTF の既定の材質）
        bool m_hasOtherTexCoords = false;              ///< TEXCOORD_1 から先がある（道具は捨てる。報告用）
        bool m_hasVertexColors = false;                ///< COLOR_0 がある（道具は捨てる。報告用）
        bool m_hasTangents = false;                    ///< TANGENT がある（道具は捨てる。報告用）
        bool m_hasSkinWeights = false;                 ///< JOINTS_0 か WEIGHTS_0 がある
        bool m_hasMorphTargets = false;                ///< targets がある
    };

    /// @brief メッシュ（meshes）。
    struct GlbMesh final {
        std::string m_name;
        std::vector<GlbPrimitive> m_primitives;
    };

    /// @brief 節（nodes）。
    struct GlbNode final {
        std::string m_name;
        int m_mesh = -1;             ///< メッシュの番号（無ければ -1）
        std::vector<int> m_children; ///< 子の節の番号
        std::array<double, 16> m_localMatrix{ 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0, 0.0, 0.0, 0.0, 0.0, 1.0 }; ///< 親から見た変換（列優先。matrix か TRS から）
        bool m_hasSkin = false;      ///< skin がある
    };

    /// @brief GLB（か .gltf）から読んだモデル。
    struct GlbModel final {
        std::vector<GlbImage> m_images;
        std::vector<GlbSampler> m_samplers;
        std::vector<GlbMaterial> m_materials;
        std::vector<GlbMesh> m_meshes;
        std::vector<GlbNode> m_nodes;
        std::vector<int> m_sceneRoots;                    ///< 描くシーン（scene、無ければ scenes の 0 番。シーンが無ければ、親の無い節）の根の節
        std::size_t m_animationCount = 0;                 ///< animations の数
        std::string m_generator;                          ///< asset.generator（報告用）
        std::vector<std::string> m_extensionsUsed;        ///< extensionsUsed（報告用）
        std::vector<std::string> m_ignoredExtensions;     ///< 読まずに捨てた材質の拡張（報告用。重ねない）
        std::uintmax_t m_fileBytes = 0;                   ///< ファイルの大きさ（報告用）
    };

    /// @brief 書き出す 1 つの部分（自分の頂点の並びと、その中の番号の三角形）。
    struct GlbOutputPrimitive final {
        std::vector<std::array<float, 3>> m_positions;
        std::vector<std::array<float, 3>> m_normals;   ///< 空なら書かない
        std::vector<std::array<float, 2>> m_texCoords; ///< 空なら書かない
        std::vector<std::uint32_t> m_indices;          ///< 三角形（3 つずつ）。頂点が 65,535 以下なら 16 ビットで書く
        std::uint32_t m_material = 0;                  ///< GlbOutput::m_materials の番号
    };

    /// @brief 書き出すモデル（1 つの節が 1 つのメッシュを持つ形。節の変換は無し）。
    struct GlbOutput final {
        std::string m_name;                           ///< 節とメッシュの名前（UTF-8。LOD の名前の約束の <名前>_LOD0）
        std::string m_generator;                      ///< asset.generator
        std::vector<GlbOutputPrimitive> m_primitives;
        std::vector<GlbMaterial> m_materials;         ///< テクスチャの参照は m_images と m_samplers の番号（m_texCoord は 0）
        std::vector<GlbImage> m_images;               ///< 埋め込む画像（JPEG か PNG のバイト）
        std::vector<GlbSampler> m_samplers;
    };

    /// @brief GLB のファイルのバイトを作る（JSON の塊と BIN の塊。画像は BIN に埋め込む）。
    /// @return 作れなければ std::nullopt（Error を出す。全体が 4 GiB を超えるとき。GLB の頭と塊の長さは 32 ビット）
    /// @note  bufferView は 4 バイトにそろえる。POSITION の accessor には min と max を書く。テクスチャは、画像とサンプラーの組ごとに 1 つ作る。
    ///        材質の拡張は、光を当てない印（KHR_materials_unlit）と発光の強さ（KHR_materials_emissive_strength。1 でないときだけ）だけを書く。
    [[nodiscard]] std::optional<std::vector<std::uint8_t>> TryMakeGlbBytes(const GlbOutput& output);

    /// @brief GLB のファイル（か .gltf の文と、そのフォルダの .bin と画像）を読む。
    /// @param path 読むファイル（頭が "glTF" なら GLB、ほかは .gltf の JSON の文として読む）
    /// @return 読めなければ std::nullopt（Error のログに理由とパスを出す）
    /// @note  解けない拡張（extensionsRequired にあって道具が知らない物。Draco や meshopt の圧縮など）、sparse の accessor、
    ///        三角形でない部分（点と線）は断る。スキン、モーフ、アニメーションは読めるが、持っていることを印にするだけ（軽くする所が断る）。
    [[nodiscard]] std::optional<GlbModel> TryReadGlb(const std::filesystem::path& path);

    /// @brief 画像のファイルのバイトの頭から、形式（"image/jpeg"、"image/png"）を決める。
    /// @return どちらでもなければ空
    [[nodiscard]] std::string DetectImageMimeType(std::span<const std::uint8_t> bytes);
} // namespace MeshReduce
