#pragma once

#include <cstdint>

namespace Engine {
    /// @brief 遮蔽のカリング（DOD-2 の ⑧'）の頂点シェーダーの道を、隠れる物の少ない間だけ休ませる決まり（DOD-2 の ⑬a。メインの視点だけ）。
    /// @note  ⑧' の道は、隠れる物が 0 でも、候補の表作り・計算 2 回・物ごとの間接の描画の手間が全部かかる（7,000 個の止まった物で CPU 約 +1.7 ms）。
    ///        読み戻した数で、遮蔽で外した割合が kRatio 未満の読みが kReadingsToRest 回続いたら休み（組を受けず、従来のインスタンスの描画で描く）、
    ///        休みの間は kProbeInterval フレームごとに kProbeFrames フレームだけ組を受けて試し、試しの最後のフレームの数を急いで読み戻す。
    ///        試しで外した割合が kRatio 以上なら休みを解く。MS の道の遮蔽（⑪）は休ませない（数がこの道の物だけなので）。
    class OcclusionIdleGate final {
    public:
        /// @brief 休みに入る、外した割合の上限（これ未満で「少ない」）。
        static constexpr float kRatio = 0.02f;
        /// @brief 休みに入るまでの、少ない読みの続く回数（読み戻しは 30 フレームに 1 回なので、約 60 フレーム）。
        static constexpr std::uint32_t kReadingsToRest = 2;
        /// @brief 休みの間に試す間隔（フレーム）。
        static constexpr std::uint32_t kProbeInterval = 120;
        /// @brief 1 回の試しのフレーム数（初めのフレームは古い履歴なので、最後のフレームの数で決める）。
        static constexpr std::uint32_t kProbeFrames = 3;

        /// @brief メインの視点のフレームの頭。このフレームに頂点シェーダーの道の組を受けるかを返す。
        [[nodiscard]] bool BeginFrame() {
            if (!m_isResting) {
                return true;
            }
            ++m_restingFrames;
            if (m_probeFramesLeft == 0 && m_restingFrames % kProbeInterval == 0) {
                m_probeFramesLeft = kProbeFrames;
            }
            if (m_probeFramesLeft == 0) {
                return false;
            }
            --m_probeFramesLeft;
            if (m_probeFramesLeft == 0) {
                m_shouldReadback = true; // 試しの最後のフレームの数を読む
            }
            return true;
        }

        /// @brief このフレームの数を、間引かずに読み戻すか（読んだら false に戻る）。
        [[nodiscard]] bool ConsumeReadbackRequest() {
            const bool should = m_shouldReadback;
            m_shouldReadback = false;
            return should;
        }

        /// @brief 読み戻した数を受ける。候補が 0 なら決めない。
        void OnStats(std::uint32_t candidateCount, std::uint32_t occludedCount) {
            if (candidateCount == 0) {
                return;
            }
            const bool isFew = static_cast<float>(occludedCount) < kRatio * static_cast<float>(candidateCount);
            if (!isFew) {
                m_isResting = false;
                m_lowReadings = 0;
                m_probeFramesLeft = 0;
                return;
            }
            if (m_isResting) {
                return; // 試しでも少ない: 休みのまま
            }
            if (++m_lowReadings >= kReadingsToRest) {
                m_isResting = true;
                m_lowReadings = 0;
                m_restingFrames = 0;
                m_probeFramesLeft = 0;
            }
        }

        /// @brief 休んでいるか（試しのフレームも休みの中に数える）。
        [[nodiscard]] bool IsResting() const { return m_isResting; }

        /// @brief 初めに戻す（遮蔽を入れ直したとき）。
        void Reset() { *this = OcclusionIdleGate{}; }

    private:
        bool m_isResting = false;
        bool m_shouldReadback = false;
        std::uint32_t m_lowReadings = 0;
        std::uint32_t m_probeFramesLeft = 0;
        std::uint64_t m_restingFrames = 0;
    };
} // namespace Engine
