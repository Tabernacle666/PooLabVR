#pragma once
#include <d3d12.h>
#include <filesystem>
#include <memory>
#include <span>

namespace OASIS {
// Records the presented eye. The renderer never maps a frame or waits on
// the encoder. Completed takes are drained on normal shutdown.
class LaraVideo {
    struct State;
    std::unique_ptr<State> state;
public:
    LaraVideo();
    ~LaraVideo();
    void init(ID3D12Device* device,ID3D12Fence* direct,const std::filesystem::path& folder,
              std::span<const std::byte> shader,UINT width,UINT height) noexcept;
    void record(ID3D12GraphicsCommandList7* list,ID3D12Resource* eye,DXGI_FORMAT format,
                const D3D12_BOX& area,unsigned look,float hz,INT64 displayNs) noexcept;
    void submitted(UINT64 serial) noexcept;
};
}
