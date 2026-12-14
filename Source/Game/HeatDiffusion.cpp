#include "Game/HeatDiffusion.h"

#include <cstring>

#include "Engine/Graphics/GpuBuffer.h"
#include "Engine/Utility/Assert.h"

void StepHeatDiffusionCpu(const HeatDiffusionCB& constants, std::span<const float> source, std::span<float> destination) {
    const std::size_t count = static_cast<std::size_t>(constants.g_heatWidth) * constants.g_heatHeight;
    ENGINE_ASSERT(source.size() >= count && destination.size() >= count, "StepHeatDiffusionCpu needs grids of width x height.");
    if (source.size() < count || destination.size() < count) {
        return;
    }
    for (std::uint32_t y = 0; y < constants.g_heatHeight; ++y) {
        for (std::uint32_t x = 0; x < constants.g_heatWidth; ++x) {
            const std::size_t index = static_cast<std::size_t>(y) * constants.g_heatWidth + x;
            // HeatDiffusionCS.hlsl と同じ式と同じ順（端の外は自分の値）
            const float center = source[index];
            const float left = x > 0 ? source[index - 1] : center;
            const float right = x + 1 < constants.g_heatWidth ? source[index + 1] : center;
            const float down = y > 0 ? source[index - constants.g_heatWidth] : center;
            const float up = y + 1 < constants.g_heatHeight ? source[index + constants.g_heatWidth] : center;
            float value = center + constants.g_heatRate * ((left + right + down + up) - 4.0f * center);
            value *= constants.g_heatCooling;
            if (x == constants.g_heatSourceX && y == constants.g_heatSourceY) {
                value += constants.g_heatSourceAmount;
            }
            destination[index] = value;
        }
    }
}

Engine::GpuComputeDispatch MakeHeatDiffusionDispatch(const std::shared_ptr<const Engine::ComputeShader>& shader, const HeatDiffusionCB& constants,
    const std::shared_ptr<Engine::GpuBuffer>& source, const std::shared_ptr<Engine::GpuBuffer>& destination) {
    Engine::GpuComputeDispatch dispatch;
    dispatch.m_shader = shader;
    dispatch.m_constants.resize(sizeof(HeatDiffusionCB));
    std::memcpy(dispatch.m_constants.data(), &constants, sizeof(HeatDiffusionCB));
    dispatch.m_indices[0] = source->GetSrvIndex();
    dispatch.m_indices[1] = destination->GetUavIndex();
    dispatch.m_readBuffers = { source };
    dispatch.m_writeBuffers = { destination };
    dispatch.m_groupCountX = (constants.g_heatWidth + kHeatDiffusionGroupSize - 1) / kHeatDiffusionGroupSize;
    dispatch.m_groupCountY = (constants.g_heatHeight + kHeatDiffusionGroupSize - 1) / kHeatDiffusionGroupSize;
    dispatch.m_groupCountZ = 1;
    return dispatch;
}
