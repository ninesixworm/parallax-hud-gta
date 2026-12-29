#include "games/sa/FrameCapture.h"

// <d3d9.h> brings in <windows.h>, whose min and max macros would break std::min and std::max.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX

#include <RenderWare.h>

#include <d3d9.h>
#include <wrl/client.h>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

#include "core/Log.h"

namespace parallax::sa
{
    namespace
    {
        using Microsoft::WRL::ComPtr;

        bool Succeeded(HRESULT result, const char* step)
        {
            if (SUCCEEDED(result))
            {
                return true;
            }
            log::Warning("Frame capture: {} failed (0x{:08X})", step, static_cast<std::uint32_t>(result));
            return false;
        }
        std::optional<render::Pixels> ReadSurface(IDirect3DDevice9* device, IDirect3DSurface9* surface,
                                                  int targetWidth, int targetHeight, D3DFORMAT format)
        {
            ComPtr<IDirect3DSurface9> memory;
            D3DLOCKED_RECT locked{};
            if (!Succeeded(device->CreateOffscreenPlainSurface(targetWidth, targetHeight, format, D3DPOOL_SYSTEMMEM,
                                                               &memory, nullptr),
                           "creating a surface in memory") ||
                !Succeeded(device->GetRenderTargetData(surface, memory.Get()), "copying the frame to memory") ||
                !Succeeded(memory->LockRect(&locked, nullptr, D3DLOCK_READONLY), "reading the frame"))
            {
                return std::nullopt;
            }

            render::Pixels pixels;
            pixels.width = targetWidth;
            pixels.height = targetHeight;
            pixels.rgba.resize(static_cast<std::size_t>(targetWidth) * targetHeight * 4);
            for (int y = 0; y < targetHeight; ++y)
            {
                const auto* source = static_cast<const std::uint8_t*>(locked.pBits) + static_cast<std::ptrdiff_t>(y) * locked.Pitch;
                std::uint8_t* target = pixels.rgba.data() + static_cast<std::size_t>(y) * targetWidth * 4;
                for (int x = 0; x < targetWidth; ++x)
                {
                    // Direct3D 9 stores these pixels as blue, green, red and an unused byte.
                    target[x * 4 + 0] = source[x * 4 + 2];
                    target[x * 4 + 1] = source[x * 4 + 1];
                    target[x * 4 + 2] = source[x * 4 + 0];
                    target[x * 4 + 3] = 255;
                }
            }
            memory->UnlockRect();
            return pixels;
        }

        // A tiny render target, reused every world frame. Neither a GPU readback nor a
        // CPU blur is performed until the actual native pause menu has opened.
        struct CachedFrame
        {
            IDirect3DDevice9* device = nullptr; // identity only; the game owns the device
            D3DSURFACE_DESC source{};
            ComPtr<IDirect3DSurface9> downsampledSurface;
            ComPtr<IDirect3DSurface9> resolved; // MSAA resolve, or full-size fallback if filtered copy fails
            int width = 0;
            int height = 0;
            bool valid = false;
            bool fullSizeFallback = false;
            bool disabled = false;
        };

        CachedFrame& Cache()
        {
            static CachedFrame cache;
            return cache;
        }

        bool SameSource(const CachedFrame& cache, IDirect3DDevice9* device, const D3DSURFACE_DESC& screen,
                        int width, int height)
        {
            return cache.device == device && cache.source.Width == screen.Width &&
                   cache.source.Height == screen.Height && cache.source.Format == screen.Format &&
                   cache.source.MultiSampleType == screen.MultiSampleType &&
                   cache.source.MultiSampleQuality == screen.MultiSampleQuality &&
                   cache.width == width && cache.height == height;
        }

        // If a driver rejects a GPU copy, don't retry or flood the log every frame.
        // A changed render target description or D3D reset enables a new attempt.
        bool CacheSucceeded(CachedFrame& cache, HRESULT result, const char* step)
        {
            if (Succeeded(result, step))
                return true;
            cache.valid = false;
            cache.disabled = true;
            cache.downsampledSurface.Reset();
            cache.resolved.Reset();
            return false;
        }
    }

    std::optional<render::Pixels> CaptureFrame(int height)
    {
        auto* device = static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        if (!device)
        {
            log::Warning("Frame capture: no Direct3D device");
            return std::nullopt;
        }

        ComPtr<IDirect3DSurface9> current;
        D3DSURFACE_DESC screen{};
        if (!Succeeded(device->GetRenderTarget(0, &current), "reading the render target") ||
            !Succeeded(current->GetDesc(&screen), "reading the size of the frame"))
        {
            return std::nullopt;
        }

        // Copying to memory needs both sides in the same format; both of these are four bytes per pixel.
        const D3DFORMAT format = screen.Format == D3DFMT_A8R8G8B8 ? D3DFMT_A8R8G8B8 : D3DFMT_X8R8G8B8;
        int currentWidth = static_cast<int>(screen.Width);
        int currentHeight = static_cast<int>(screen.Height);
        const int targetHeight = std::min(height, currentHeight);
        const int targetWidth =
            std::max(1, static_cast<int>(std::lround(static_cast<float>(currentWidth) * targetHeight / currentHeight)));

        // Copies the current picture into a new surface of the given size and makes that one current.
        const auto scaleTo = [&](int width, int newHeight, D3DTEXTUREFILTERTYPE filter)
        {
            ComPtr<IDirect3DSurface9> next;
            if (!Succeeded(device->CreateRenderTarget(width, newHeight, format, D3DMULTISAMPLE_NONE, 0, FALSE, &next,
                                                      nullptr),
                           "creating a surface") ||
                !Succeeded(device->StretchRect(current.Get(), nullptr, next.Get(), nullptr, filter),
                           "scaling the frame"))
            {
                return false;
            }
            current = next;
            currentWidth = width;
            currentHeight = newHeight;
            return true;
        };

        // An anti-aliased frame has several samples per pixel. They have to be merged first, at full size.
        if (screen.MultiSampleType != D3DMULTISAMPLE_NONE && !scaleTo(currentWidth, currentHeight, D3DTEXF_NONE))
        {
            return std::nullopt;
        }
        // Each step at most halves the size: a linear filter reads only four pixels, so a larger step would
        // skip some of them and small bright details would flicker or vanish.
        while (currentHeight > targetHeight * 2)
        {
            if (!scaleTo(currentWidth / 2, currentHeight / 2, D3DTEXF_LINEAR))
            {
                return std::nullopt;
            }
        }
        if (!scaleTo(targetWidth, targetHeight, D3DTEXF_LINEAR))
        {
            return std::nullopt;
        }

        return ReadSurface(device, current.Get(), targetWidth, targetHeight, format);
    }

    void CacheWorldFrame(int height)
    {
        CachedFrame& cache = Cache();
        auto* device = static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        if (!device || height <= 0)
            return;
        ComPtr<IDirect3DSurface9> current;
        D3DSURFACE_DESC screen{};
        // At RsCameraShowRaster the camera update is finished. Use the actual
        // swap-chain backbuffer rather than whichever temporary post-FX target
        // happened to be bound at renderEffectsEvent.
        HRESULT backbuffer = device->GetBackBuffer(0, 0, D3DBACKBUFFER_TYPE_MONO, &current);
        HRESULT description = current ? current->GetDesc(&screen) : E_FAIL;
        if (FAILED(backbuffer) || FAILED(description) || !screen.Width || !screen.Height)
        {
            current.Reset();
            backbuffer = device->GetRenderTarget(0, &current);
            description = current ? current->GetDesc(&screen) : E_FAIL;
        }
        if (FAILED(backbuffer) || FAILED(description) || !screen.Width || !screen.Height)
        {
            static bool reported = false;
            if (!reported)
            {
                reported = true;
                log::Warning("Pause frame: backbuffer unavailable (0x{:08X}, 0x{:08X})",
                             static_cast<std::uint32_t>(backbuffer), static_cast<std::uint32_t>(description));
            }
            return;
        }

        const int targetHeight = std::min(height, static_cast<int>(screen.Height));
        const int targetWidth = std::max(1, static_cast<int>(std::lround(
            static_cast<float>(screen.Width) * targetHeight / screen.Height)));

        if (!SameSource(cache, device, screen, targetWidth, targetHeight))
        {
            cache = {};
            cache.device = device;
            cache.source = screen;
            cache.width = targetWidth;
            cache.height = targetHeight;
            if (screen.Format != D3DFMT_X8R8G8B8 && screen.Format != D3DFMT_A8R8G8B8)
            {
                cache.disabled = true;
                log::Warning("Pause frame cache: unsupported backbuffer format {}", static_cast<int>(screen.Format));
                return;
            }
            if (!CacheSucceeded(cache, device->CreateRenderTarget(targetWidth, targetHeight, screen.Format,
                D3DMULTISAMPLE_NONE, 0, FALSE, &cache.downsampledSurface, nullptr), "creating the pause cache"))
                return;
            if (screen.MultiSampleType != D3DMULTISAMPLE_NONE &&
                !CacheSucceeded(cache, device->CreateRenderTarget(screen.Width, screen.Height, screen.Format,
                D3DMULTISAMPLE_NONE, 0, FALSE, &cache.resolved, nullptr), "creating the pause MSAA resolve"))
                return;
            log::Info("Pause frame cache: {}x{} finished-backbuffer GPU surface", targetWidth, targetHeight);
        }
        if (cache.disabled || !cache.downsampledSurface)
            return;

        IDirect3DSurface9* source = current.Get();
        if (cache.resolved)
        {
            if (!CacheSucceeded(cache, device->StretchRect(source, nullptr, cache.resolved.Get(), nullptr,
                D3DTEXF_NONE), "resolving/copying the pause cache"))
                return;
            source = cache.resolved.Get();
        }

        if (!cache.fullSizeFallback)
        {
            // Prefer bilinear downsampling; if unavailable, point filtering still
            // produces a usable blurred image.
            HRESULT copied = device->StretchRect(source, nullptr, cache.downsampledSurface.Get(), nullptr, D3DTEXF_LINEAR);
            if (FAILED(copied))
                copied = device->StretchRect(source, nullptr, cache.downsampledSurface.Get(), nullptr, D3DTEXF_POINT);
            if (FAILED(copied))
            {
                // Some D3D9 drivers only support an unscaled GPU copy. Retain an
                // identical-size surface, then resize it on the CPU *only* at pause.
                if (!cache.resolved)
                {
                    if (!CacheSucceeded(cache, device->CreateRenderTarget(screen.Width, screen.Height, screen.Format,
                        D3DMULTISAMPLE_NONE, 0, FALSE, &cache.resolved, nullptr), "creating full-size pause fallback") ||
                        !CacheSucceeded(cache, device->StretchRect(current.Get(), nullptr, cache.resolved.Get(), nullptr,
                        D3DTEXF_NONE), "copying full-size pause fallback"))
                        return;
                }
                cache.fullSizeFallback = true;
                log::Info("Pause frame cache: driver needs unscaled GPU copy; resizing at pause");
            }
        }
        if (!cache.valid)
            log::Info("Pause frame cache: finished world frame captured");
        cache.valid = true;
    }

    std::optional<render::Pixels> CaptureCachedWorldFrame()
    {
        CachedFrame& cache = Cache();
        auto* device = static_cast<IDirect3DDevice9*>(RwD3D9GetCurrentD3DDevice());
        if (!device || cache.device != device || !cache.valid || !cache.downsampledSurface)
            return std::nullopt;
        if (cache.fullSizeFallback && cache.resolved)
        {
            auto full = ReadSurface(device, cache.resolved.Get(), static_cast<int>(cache.source.Width),
                                    static_cast<int>(cache.source.Height), cache.source.Format);
            if (!full)
                return std::nullopt;
            render::Pixels scaled;
            scaled.width = cache.width;
            scaled.height = cache.height;
            scaled.rgba.resize(static_cast<std::size_t>(scaled.width) * scaled.height * 4);
            render::CopyScaled(*full, {0, 0, full->width, full->height}, scaled, {0, 0, scaled.width, scaled.height});
            return scaled;
        }
        return ReadSurface(device, cache.downsampledSurface.Get(), cache.width, cache.height, cache.source.Format);
    }

    void InvalidateWorldFrameCache()
    {
        Cache().valid = false;
    }

    void ResetWorldFrameCache()
    {
        Cache() = {};
    }

}
