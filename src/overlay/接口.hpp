#pragma once
#include "WphOverlayPreview.h"
#include <filesystem>
#include <cstdint>
struct IDXGISwapChain;
struct ID3D12CommandQueue;

namespace sks::overlay {
void service(const std::filesystem::path& log,IDXGISwapChain* swap,ID3D12CommandQueue* queue,uint64_t now) noexcept;
void mirrorImage(const void* pixels,UINT w,UINT h,bool loaded,UINT view,bool classic,bool folded,UINT zoom);
bool ready() noexcept;
}
namespace sks::mirror {
bool previewControl(HWND game,const std::filesystem::path& folder,UINT dpi,UINT op);
}
