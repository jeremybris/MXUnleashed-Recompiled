#pragma once
#include <cstdint>
#include <vector>

#include "gpu/shader_builds.h"

// local change (MX Unleashed port): compiled shaders and the pipelines made of them, kept on disk between runs.
// shadercache\<exe>_shaders.bin beside the exe, or cache in a launcher's data folder. Records are added as they are
// made, each with a checksum, so a run killed meanwhile loses the last one at most. Another build of the exe starts
// the file over. Any thread.
namespace gpu {
struct PsoKey;
}

namespace gpu::shader_cache {

// by ShaderBuilds' hash, which covers the source, the entry point and the profile
Microsoft::WRL::ComPtr<ID3DBlob> FindCode(uint64_t hash);  // null when there is none
void AddCode(uint64_t hash, ID3DBlob* code);

enum class Kind : uint32_t { Code, D3D12, Vulkan };
// PsoKeys the renderer made pipelines from; keys with shaders the file lacks are left out
std::vector<PsoKey> Pipelines(Kind kind);
void AddPipeline(Kind kind, const PsoKey& key);

}  // namespace gpu::shader_cache
