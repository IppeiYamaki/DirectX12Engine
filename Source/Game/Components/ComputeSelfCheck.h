#pragma once

#include <cstdint>
#include <memory>
#include <string_view>
#include <vector>

#include "Engine/Graphics/GpuCompute.h"
#include "Engine/Scene/Component.h"

namespace Engine {
    class ComputeShader;
    class GpuBuffer;
} // namespace Engine

/// @brief Game の計算シェーダーの口（GpuCompute。9e4）の自己確かめ。OnStart から 3 回目の Update で、8 × 8 の格子を熱の広がりの CS で 4 歩進める頼み（構造化バッファ）と、
///        生のバッファに「番号 × 2 + 1」を書く頼みを積んで読み戻し、CPU で同じ計算をした答えと比べる（合えば Info、合わなければ Error）。
///        格子の初めの中身は Upload（フレームの中の写し）で入れ、もう 1 本は CreateBuffer の初めの中身（読み込みの写し）で 0 を入れる（写しの道を両方通す）。
/// @note  描かないので絵は変わらない。手元の確かめ（LT12 の app_log.py）の Warn 0 / Error 0 で、計算の土台（バッファ、UAV のバリア、計算の PSO、
///        前の束の記録、3 段の読み戻し）が GPU の上で動くことを毎回見る。DemoScene が置く（Debug の停止の間は Update が呼ばれないので、再生してから流れる）。
class ComputeSelfCheck final : public Engine::Component {
private:
    void OnStart() override;
    void Update(float deltaTime) override;
    void OnDestroy() override; ///< 読み戻しを待つ間に壊れたら、札を捨てる（GpuCompute に読まれない札を残さない）

    /// @brief 失敗で終える（Error を出し、取れている札を捨てて、m_state を Done に）。デバイスが落ちた後は Error を出さない（落ちた Error は GraphicsDevice が出す）。
    /// @param message 「failed: the GPU compute self-check 」に続ける文（終わりの「.」は付けない）
    void Fail(std::string_view message);

    /// @brief 2 つの読み戻しの札を捨てる（札なしと、読み終えた札は何もしない）。
    void DiscardReadbacks();

    /// @brief 頼みを積む（格子の 4 歩、生のバッファ、2 つの読み戻し）。CPU の答えも作る。
    void Request();

    /// @brief 読み戻しを見て、両方が済めば比べる（Info か Error を出して m_state を Done に）。
    void Poll();

    enum class State : std::uint8_t {
        Waiting,   ///< 3 回目の Update を待つ
        Requested, ///< 頼みを積んだ（読み戻しを待つ）
        Done,      ///< 済んだ（もう何もしない）
    };

    static constexpr std::uint32_t kGridSize = 8;   ///< 格子の 1 辺
    static constexpr int kStepCount = 4;           ///< 進める歩の数
    static constexpr std::uint32_t kRawCount = 16; ///< 生のバッファの 32 ビットの値の数

    State m_state = State::Waiting;
    int m_frameCount = 0; ///< OnStart からの Update の数（待ちの数えと、読み戻しの時間切れに使う）
    std::shared_ptr<Engine::ComputeShader> m_heatShader;
    std::shared_ptr<Engine::ComputeShader> m_rawShader;
    std::shared_ptr<Engine::GpuBuffer> m_gridA;
    std::shared_ptr<Engine::GpuBuffer> m_gridB;
    std::shared_ptr<Engine::GpuBuffer> m_raw;
    std::vector<float> m_expectedGrid;            ///< CPU で 4 歩進めた答え
    Engine::GpuComputeReadbackHandle m_gridReadback;
    Engine::GpuComputeReadbackHandle m_rawReadback;
    std::vector<float> m_readGrid;                 ///< 読み戻した格子（済むまで空）
    std::vector<std::uint32_t> m_readRaw;          ///< 読み戻した生の値（済むまで空）
    int m_requestedFrame = 0;                      ///< 頼みを積んだときの m_frameCount
};
