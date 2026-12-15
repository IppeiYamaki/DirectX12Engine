#include "Engine/Render/TaaHistory.h"

#include <cmath>

#include "Engine/Utility/Math/MathConstants.h"

namespace Engine {
    Vector3 MakeTaaCameraForward(const Matrix& view) {
        // ビュー行列の 3 列目の 3 行が、ビューの +Z（前）のワールドの向き（回転は直交なので、逆行列の 3 行目と同じ）
        const Vector3 forward(view.Get(0, 2), view.Get(1, 2), view.Get(2, 2));
        const float length = forward.Length();
        return length > 0.0f ? forward / length : Vector3(0.0f, 0.0f, 1.0f);
    }

    bool ShouldResetTaaHistory(const TaaHistoryState& state, const TaaHistoryInput& input) {
        if (!state.m_isValid || input.m_frameNumber != state.m_frameNumber + 1) {
            return true; // 初め、または前のフレームに TAA を描いていない（縁の取り方を替えた、描かなかった、Scene の窓を閉じていた）
        }
        if (input.m_width != state.m_width || input.m_height != state.m_height || input.m_projection != state.m_projection) {
            return true; // 大きさか射影（画角・近い面・遠い面）が変わった
        }
        // カメラが飛んだ（カメラや Scene の切り替え、ワープ）
        const float distance = (input.m_cameraPosition - state.m_cameraPosition).Length();
        const float cosine = input.m_cameraForward.Dot(state.m_cameraForward);
        const float cutCosine = std::cos(Math::ToRadians(kTaaCameraCutAngleDegrees));
        return !(distance <= kTaaCameraCutDistance) || !(cosine >= cutCosine);
    }

    void RememberTaaHistory(TaaHistoryState& state, const TaaHistoryInput& input) {
        state.m_frameNumber = input.m_frameNumber;
        state.m_width = input.m_width;
        state.m_height = input.m_height;
        state.m_projection = input.m_projection;
        state.m_cameraPosition = input.m_cameraPosition;
        state.m_cameraForward = input.m_cameraForward;
        state.m_isValid = true;
    }
} // namespace Engine
