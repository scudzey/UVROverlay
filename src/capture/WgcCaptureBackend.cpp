#include "WgcCaptureBackend.h"

#include <Unknwn.h>
#include <Windows.h>
#include <d3d11_1.h>
#include <dxgi1_2.h>
#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>
#include <wrl/client.h>

#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>
#include <winrt/Windows.Graphics.DirectX.h>

#include <algorithm>
#include <atomic>
#include <chrono>

namespace uvr::capture {
namespace {

namespace wgc = winrt::Windows::Graphics::Capture;
namespace wgd = winrt::Windows::Graphics::DirectX;
namespace wgd3d = winrt::Windows::Graphics::DirectX::Direct3D11;

wgd3d::IDirect3DDevice createWinRTDirect3DDevice(IDXGIDevice* dxgiDevice) {
    winrt::com_ptr<::IInspectable> inspectable;
    winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgiDevice, inspectable.put()));
    return inspectable.as<wgd3d::IDirect3DDevice>();
}

wgc::GraphicsCaptureItem createCaptureItemForWindow(HWND hwnd) {
    auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, ::IGraphicsCaptureItemInterop>();
    wgc::GraphicsCaptureItem item{nullptr};
    winrt::check_hresult(interop->CreateForWindow(
        hwnd,
        winrt::guid_of<ABI::Windows::Graphics::Capture::IGraphicsCaptureItem>(),
        winrt::put_abi(item)));
    return item;
}

Microsoft::WRL::ComPtr<ID3D11Texture2D> surfaceToTexture2D(const wgd3d::IDirect3DSurface& surface) {
    auto access = surface.as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
    Microsoft::WRL::ComPtr<ID3D11Texture2D> tex;
    if (FAILED(access->GetInterface(IID_PPV_ARGS(&tex)))) {
        return nullptr;
    }
    return tex;
}

} // namespace

struct WgcCaptureBackend::CaptureSession : public std::enable_shared_from_this<CaptureSession> {
    WindowHandle windowHandle = kInvalidWindowHandle;
    D3DDeviceContext* d3d = nullptr;

    wgd3d::IDirect3DDevice winrtDevice{nullptr};
    wgc::GraphicsCaptureItem item{nullptr};
    wgc::Direct3D11CaptureFramePool framePool{nullptr};
    wgc::GraphicsCaptureSession session{nullptr};
    winrt::event_token frameArrivedToken{};
    winrt::event_token closedToken{};

    Microsoft::WRL::ComPtr<ID3D11Texture2D> sharedTexture;
    uint32_t texWidth = 0;
    uint32_t texHeight = 0;

    std::atomic<int> targetFps{60};
    std::atomic<bool> active{false};
    std::chrono::steady_clock::time_point lastEmitTime{};
    std::mutex sessionMutex;

    FrameCallback onFrame;
    ClosedCallback onClosed;

    bool ensureOutputTextureLocked(uint32_t width, uint32_t height) {
        if (width == 0 || height == 0) {
            return false;
        }
        if (sharedTexture && texWidth == width && texHeight == height) {
            return true;
        }

        sharedTexture.Reset();
        D3D11_TEXTURE2D_DESC desc{};
        desc.Width = width;
        desc.Height = height;
        desc.MipLevels = 1;
        desc.ArraySize = 1;
        desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        desc.SampleDesc.Count = 1;
        desc.Usage = D3D11_USAGE_DEFAULT;
        desc.BindFlags = D3D11_BIND_SHADER_RESOURCE | D3D11_BIND_RENDER_TARGET;

        if (FAILED(d3d->device()->CreateTexture2D(&desc, nullptr, &sharedTexture)) || !sharedTexture) {
            texWidth = 0;
            texHeight = 0;
            return false;
        }
        texWidth = width;
        texHeight = height;
        return true;
    }

    void handleFrameArrived(const wgc::Direct3D11CaptureFramePool& sender) {
        if (!active.load()) {
            return;
        }

        auto frame = sender.TryGetNextFrame();
        if (!frame) {
            return;
        }

        const auto contentSize = frame.ContentSize();
        const uint32_t w = contentSize.Width > 0 ? static_cast<uint32_t>(contentSize.Width) : 0u;
        const uint32_t h = contentSize.Height > 0 ? static_cast<uint32_t>(contentSize.Height) : 0u;
        if (w == 0 || h == 0) {
            return;
        }

        FrameCallback emitCb;
        CapturedFrame emittedFrame{};
        bool shouldEmit = false;

        {
            std::scoped_lock lock(sessionMutex);
            if (!active.load()) {
                return;
            }

            // Resize frame pool if the captured window dimensions changed.
            if (w != texWidth || h != texHeight) {
                framePool.Recreate(
                    winrtDevice,
                    wgd::DirectXPixelFormat::B8G8R8A8UIntNormalized,
                    2,
                    contentSize);
            }

            // Throttle frame submission to the user's configured target FPS.
            const auto now = std::chrono::steady_clock::now();
            const int fps = std::max(1, targetFps.load());
            const auto minInterval = std::chrono::milliseconds(1000 / fps);
            if (lastEmitTime.time_since_epoch().count() != 0 && (now - lastEmitTime) < minInterval) {
                return;
            }

            auto srcTexture = surfaceToTexture2D(frame.Surface());
            if (!srcTexture) {
                return;
            }

            {
                auto ctxLock = d3d->lockContext();
                if (!ensureOutputTextureLocked(w, h)) {
                    return;
                }
                d3d->context()->CopyResource(sharedTexture.Get(), srcTexture.Get());
                d3d->context()->Flush();
            }

            lastEmitTime = now;
            emitCb = onFrame;
            emittedFrame = CapturedFrame{sharedTexture.Get(), w, h};
            shouldEmit = true;
        }

        if (shouldEmit && emitCb) {
            emitCb(windowHandle, emittedFrame);
        }
    }

    void stop() {
        active.store(false);
        std::scoped_lock lock(sessionMutex);
        if (framePool) {
            if (frameArrivedToken.value != 0) {
                framePool.FrameArrived(frameArrivedToken);
                frameArrivedToken = {};
            }
            framePool.Close();
            framePool = nullptr;
        }
        if (session) {
            session.Close();
            session = nullptr;
        }
        if (item) {
            if (closedToken.value != 0) {
                item.Closed(closedToken);
                closedToken = {};
            }
            item = nullptr;
        }
        winrtDevice = nullptr;
        sharedTexture.Reset();
        texWidth = 0;
        texHeight = 0;
    }
};

WgcCaptureBackend::WgcCaptureBackend(D3DDeviceContext& d3d) : d3d_(d3d) {}

WgcCaptureBackend::~WgcCaptureBackend() {
    stopAll();
}

bool WgcCaptureBackend::startCapture(
    WindowHandle window,
    int targetFps,
    FrameCallback onFrame,
    ClosedCallback onClosed) {
    if (!d3d_.isInitialized() || window == kInvalidWindowHandle) {
        return false;
    }

    HWND hwnd = reinterpret_cast<HWND>(window);
    if (!IsWindow(hwnd)) {
        return false;
    }

    // Replace any existing capture session for this HWND cleanly.
    stopCapture(window);

    try {
        if (!wgc::GraphicsCaptureSession::IsSupported()) {
            return false;
        }

        auto session = std::make_shared<CaptureSession>();
        session->windowHandle = window;
        session->d3d = &d3d_;
        session->targetFps.store(std::max(1, targetFps));
        session->onFrame = std::move(onFrame);
        session->onClosed = std::move(onClosed);

        session->winrtDevice = createWinRTDirect3DDevice(d3d_.dxgiDevice());
        session->item = createCaptureItemForWindow(hwnd);
        if (!session->item) {
            return false;
        }

        const auto initialSize = session->item.Size();
        if (initialSize.Width <= 0 || initialSize.Height <= 0) {
            return false;
        }

        session->framePool = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(
            session->winrtDevice,
            wgd::DirectXPixelFormat::B8G8R8A8UIntNormalized,
            2,
            initialSize);

        std::weak_ptr<CaptureSession> weakSession = session;
        session->frameArrivedToken = session->framePool.FrameArrived(
            [weakSession](const wgc::Direct3D11CaptureFramePool& sender, const winrt::Windows::Foundation::IInspectable&) {
                if (auto locked = weakSession.lock()) {
                    locked->handleFrameArrived(sender);
                }
            });

        session->closedToken = session->item.Closed(
            [weakSession](const wgc::GraphicsCaptureItem&, const winrt::Windows::Foundation::IInspectable&) {
                if (auto locked = weakSession.lock()) {
                    ClosedCallback cb;
                    {
                        std::scoped_lock lock(locked->sessionMutex);
                        cb = locked->onClosed;
                    }
                    locked->active.store(false);
                    if (cb) {
                        cb(locked->windowHandle);
                    }
                }
            });

        session->session = session->framePool.CreateCaptureSession(session->item);
        session->active.store(true);

        {
            std::scoped_lock lock(sessionsMutex_);
            sessions_[window] = session;
        }

        session->session.StartCapture();
        return true;
    } catch (...) {
        return false;
    }
}

void WgcCaptureBackend::stopCapture(WindowHandle window) {
    std::shared_ptr<CaptureSession> session;
    {
        std::scoped_lock lock(sessionsMutex_);
        if (auto it = sessions_.find(window); it != sessions_.end()) {
            session = std::move(it->second);
            sessions_.erase(it);
        }
    }
    if (session) {
        session->stop();
    }
}

void WgcCaptureBackend::setTargetFps(WindowHandle window, int targetFps) {
    std::scoped_lock lock(sessionsMutex_);
    if (auto it = sessions_.find(window); it != sessions_.end() && it->second) {
        it->second->targetFps.store(std::max(1, targetFps));
    }
}

void WgcCaptureBackend::stopAll() {
    std::map<WindowHandle, std::shared_ptr<CaptureSession>> toStop;
    {
        std::scoped_lock lock(sessionsMutex_);
        toStop.swap(sessions_);
    }
    for (auto& [_, session] : toStop) {
        if (session) {
            session->stop();
        }
    }
}

} // namespace uvr::capture
