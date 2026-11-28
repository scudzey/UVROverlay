#pragma once

#include <cstdint>
#include <mutex>
#include <string>

#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <wrl/client.h>

namespace uvr::capture {

// Owns the shared Direct3D 11 device used for WGC capture and OpenVR texture submission.
// Uses Windows SDK D3D11 + WRL ComPtr exclusively (zero legacy D3DX, zero unused swapchain).
class D3DDeviceContext {
public:
    D3DDeviceContext() = default;
    ~D3DDeviceContext() = default;

    D3DDeviceContext(const D3DDeviceContext&) = delete;
    D3DDeviceContext& operator=(const D3DDeviceContext&) = delete;

    bool initialize(int32_t preferredAdapterIndex, std::string& outError);
    bool initializeWarp(std::string& outError);
    void shutdown();
    bool isInitialized() const { return device_ != nullptr && context_ != nullptr; }

    ID3D11Device* device() const { return device_.Get(); }
    ID3D11DeviceContext* context() const { return context_.Get(); }
    IDXGIDevice* dxgiDevice() const { return dxgiDevice_.Get(); }

    // RAII context lock (eliminates the legacy early-return unlockD3d deadlock).
    std::unique_lock<std::mutex> lockContext() { return std::unique_lock<std::mutex>(contextMutex_); }

private:
    bool finalizeDevice(std::string& outError);

    Microsoft::WRL::ComPtr<ID3D11Device> device_;
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> context_;
    Microsoft::WRL::ComPtr<IDXGIDevice> dxgiDevice_;
    std::mutex contextMutex_;
};

} // namespace uvr::capture
