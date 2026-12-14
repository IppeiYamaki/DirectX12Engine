#pragma once

#include <cstdint>
#include <memory>
#include <random>
#include <vector>

#include "Engine/Scene/Component.h"
#include "Engine/Utility/Math/Vector3.h"

namespace Engine {
    class TerrainHeightField;
} // namespace Engine

/// @brief 撮影用の Scene「桜とたき火」の、ひらひら落ちる 3D の花びら（CPU で動かし、同じ GameObject の VegetationComponent の型 0 のインスタンスとして描く）。
/// @note  1 枚ずつ向きを持つ板なので、太陽とたき火の光を受け、傾きで明るさが変わる。位置はこの GameObject のローカル（地形と同じ空間）。
///        草木の 1 本の向きは上向きの軸の y が 0 以上なので、傾きは左右に約 70 度までの揺れにする（板が裏返る途中で向きが飛ばないように）。
///        地面に着いた花びらは、しばらく寝てから小さくなって消え、次の花びらに使い回す。
class PhotoFallingPetals final : public Engine::Component {
public:
    /// @brief 動かす場所を決める。インスタンスの数も、この時に用意する。
    /// @param field 地面の高さ（この GameObject のローカル。nullptr なら高さ 0 の平らな地面）
    /// @param spawnPoints 花びらが散り始める点（この GameObject のローカル。1 つ以上）
    /// @param spawnRadius 散り始める点のまわりの球の半径（m）
    void Configure(std::shared_ptr<const Engine::TerrainHeightField> field, std::vector<Engine::Vector3> spawnPoints, float spawnRadius);

    /// @brief 1 秒に散る花びらの数（0 で新しく散らない。今落ちている物は最後まで落ちる）。
    void SetEmissionRate(float rate) { m_emissionRate = rate; }

    /// @brief 風の速さ（m/秒）。
    void SetWind(const Engine::Vector3& wind) { m_wind = wind; }

private:
    /// @brief 1 枚の花びらの動き。
    struct Petal final {
        Engine::Vector3 m_position;
        Engine::Vector3 m_swayDirection; ///< 左右に揺れる向き（水平で長さ 1）
        Engine::Vector3 m_up = Engine::Vector3(0.0f, 1.0f, 0.0f); ///< 今の上向きの軸
        float m_yaw = 0.0f;
        float m_spin = 0.0f;         ///< 軸の周りに回る速さ（ラジアン/秒）
        float m_flutter = 0.0f;      ///< 揺れの位相（ラジアン）
        float m_flutterSpeed = 0.0f; ///< 揺れの速さ（ラジアン/秒）
        float m_swaySpeed = 0.0f;    ///< 左右に揺れる速さ（m/秒）
        float m_fallSpeed = 0.0f;    ///< 落ちる速さ（m/秒）
        float m_scale = 0.0f;        ///< 大きさ
        float m_age = 0.0f;          ///< 散ってからの秒数
        float m_restTime = 0.0f;     ///< 地面に寝ている残りの秒数
        float m_color = 0.0f;        ///< 色のゆらぎ（−1〜1）
        bool m_isActive = false;
        bool m_isResting = false;
    };

    /// @brief 落ち始めのようすをそろえてから、最初の絵を出す。
    void OnStart() override;
    void Update(float deltaTime) override;

    /// @brief 全部の花びらを deltaTime だけ動かす。
    void Step(float deltaTime);
    /// @brief 花びらを 1 枚、散り始める点から出す。
    void Spawn(Petal& petal);
    /// @brief 位置 (x, z) の地面の高さ（地形の外なら無い）。
    [[nodiscard]] bool TryGetGround(float x, float z, float& outHeight, Engine::Vector3& outNormal) const;
    /// @brief 今の花びらをインスタンスの表へ写す。
    void WriteInstances();

    std::shared_ptr<const Engine::TerrainHeightField> m_field;
    std::vector<Engine::Vector3> m_spawnPoints;
    std::vector<Petal> m_petals;
    std::mt19937 m_random{ 20261124u };
    Engine::Vector3 m_wind;
    float m_spawnRadius = 0.5f;
    float m_emissionRate = 0.0f;
    float m_spawnBudget = 0.0f;
    float m_time = 0.0f;
};
