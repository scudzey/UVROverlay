#include "D3DDeviceContext.h"

#include <array>
#include <d3d11_4.h>

namespace uvr::capture {

bool D3DDeviceContext::initialize(int32_t preferredAdapterIndex, std::string& outError) {
    shutdown();

    Microsoft::WRL::ComPtr<IDXGIFactory1> factory;
    HRESULT hr = CreateDXGIFactory1(IID_PPV_ARGS(&factory));
    if (FAILED(hr)) {
        outError = "CreateDXGIFactory1 failed.";
        return false;
    }

    Microsoft::WRL::ComPtr<IDXGIAdapter1> chosenAdapter;
    if (preferredAdapterIndex >= 0) {
        if (FAILED(factory->EnumAdapters1(static_cast<UINT>(preferredAdapterIndex), &chosenAdapter))) {
            chosenAdapter.Reset();
        }
    }

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifdef _DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    constexpr std::array<D3D_FEATURE_LEVEL, 3> kFeatureLevels = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
    };

    const D3D_DRIVER_TYPE driverType = chosenAdapter ? D3D_DRIVER_TYPE_UNKNOWN : D3D_DRIVER_TYPE_HARDWARE;
    hr = D3D11CreateDevice(chosenAdapter.Get(), driverType, nullptr, flags, kFeatureLevels.data(),
                           static_cast<UINT>(kFeatureLevels.size()), D3D11_SDK_VERSION, &device_, nullptr, &context_);

#ifdef _DEBUG
    // Retry without debug layer if D3D11 Graphics Tools optional feature is not installed.
    if (hr == DXGI_ERROR_SDK_COMPONENT_MISSING) {
        flags &= ~D3D11_CREATE_DEVICE_DEBUG;
        hr = D3D11CreateDevice(chosenAdapter.Get(), driverType, nullptr, flags, kFeatureLevels.data(),
                               static_cast<UINT>(kFeatureLevels.size()), D3D11_SDK_VERSION, &device_, nullptr,
                               &context_);
    }
#endif

    if (FAILED(hr) || !device_ || !context_) {
        outError = "D3D11CreateDevice failed (HRESULT=" + std::to_string(static_cast<long>(hr)) + ").";
        shutdown();
        return false;
    }

    return finalizeDevice(outError);
}

bool D3DDeviceContext::initializeWarp(std::string& outError) {
    shutdown();

    UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT;
#ifdef _DEBUG
    flags |= D3D11_CREATE_DEVICE_DEBUG;
#endif

    constexpr std::array<D3D_FEATURE_LEVEL, 3> kFeatureLevels = {
        D3D_FEATURE_LEVEL_11_1,
        D3D_FEATURE_LEVEL_11_0,
        D3D_FEATURE_LEVEL_10_1,
    };

    HRESULT hr =
        D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, kFeatureLevels.data(),
                          static_cast<UINT>(kFeatureLevels.size()), D3D11_SDK_VERSION, &device_, nullptr, &context_);

#ifdef _DEBUG
    if (hr == DXGI_ERROR_SDK_COMPONENT_MISSING) {
        flags &= ~D3D11_CREATE_DEVICE_DEBUG;
        hr = D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, flags, kFeatureLevels.data(),
                               static_cast<UINT>(kFeatureLevels.size()), D3D11_SDK_VERSION, &device_, nullptr,
                               &context_);
    }
#endif

    if (FAILED(hr) || !device_ || !context_) {
        outError = "D3D11CreateDevice (WARP) failed (HRESULT=" + std::to_string(static_cast<long>(hr)) + ").";
        shutdown();
        return false;
    }

    return finalizeDevice(outError);
}

bool D3DDeviceContext::finalizeDevice(std::string& outError) {
    const HRESULT hr = device_.As(&dxgiDevice_);
    if (FAILED(hr) || !dxgiDevice_) {
        outError = "Failed to query IDXGIDevice from ID3D11Device.";
        shutdown();
        return false;
    }

    Microsoft::WRL::ComPtr<ID3D11Multithread> multithread;
    if (SUCCEEDED(context_.As(&multithread)) && multithread) {
        multithread->SetMultithreadProtected(TRUE);
    }

    return true;
}

void D3DDeviceContext::shutdown() {
    std::scoped_lock lock(contextMutex_);
    dxgiDevice_.Reset();
    context_.Reset();
    device_.Reset();
}

} // namespace uvr::capture
