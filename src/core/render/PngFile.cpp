#include "core/render/PngFile.h"

#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>

#include <objbase.h>
#include <wincodec.h>
#include <wrl/client.h>

#include <cstddef>
#include <cstdint>
#include <vector>

#include "core/Log.h"

namespace parallax::render
{
    namespace
    {
        using Microsoft::WRL::ComPtr;

        // The encoder is a COM object, and COM has to be started in the thread that uses it.
        class ComSession
        {
        public:
            ComSession()
                : started_(SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED)))
            {
            }

            ~ComSession()
            {
                // It also fails when the game has started COM in another way. COM works then, but isn't ours to stop.
                if (started_)
                {
                    CoUninitialize();
                }
            }

            ComSession(const ComSession&) = delete;
            ComSession& operator=(const ComSession&) = delete;

        private:
            bool started_;
        };

        bool Succeeded(HRESULT result, const char* step)
        {
            if (SUCCEEDED(result))
            {
                return true;
            }
            log::Warning("PNG file: {} failed (0x{:08X})", step, static_cast<std::uint32_t>(result));
            return false;
        }
    }

    bool SavePng(const std::filesystem::path& path, const Pixels& pixels)
    {
        const auto width = static_cast<UINT>(pixels.width);
        const auto height = static_cast<UINT>(pixels.height);
        const UINT rowSize = width * 3;
        std::vector<std::uint8_t> bgr(static_cast<std::size_t>(rowSize) * height);
        for (std::size_t i = 0, count = static_cast<std::size_t>(width) * height; i < count; ++i)
        {
            bgr[i * 3 + 0] = pixels.rgba[i * 4 + 2];
            bgr[i * 3 + 1] = pixels.rgba[i * 4 + 1];
            bgr[i * 3 + 2] = pixels.rgba[i * 4 + 0];
        }

        const ComSession session;
        ComPtr<IWICImagingFactory> factory;
        ComPtr<IWICStream> stream;
        ComPtr<IWICBitmapEncoder> encoder;
        ComPtr<IWICBitmapFrameEncode> frame;
        WICPixelFormatGUID format = GUID_WICPixelFormat24bppBGR;
        return Succeeded(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&factory)),
                         "finding the encoder") &&
               Succeeded(factory->CreateStream(&stream), "creating a stream") &&
               Succeeded(stream->InitializeFromFilename(path.c_str(), GENERIC_WRITE), "creating the file") &&
               Succeeded(factory->CreateEncoder(GUID_ContainerFormatPng, nullptr, &encoder), "creating the encoder") &&
               Succeeded(encoder->Initialize(stream.Get(), WICBitmapEncoderNoCache), "starting the encoder") &&
               Succeeded(encoder->CreateNewFrame(&frame, nullptr), "adding the picture") &&
               Succeeded(frame->Initialize(nullptr), "starting the picture") &&
               Succeeded(frame->SetSize(width, height), "setting the size") &&
               Succeeded(frame->SetPixelFormat(&format), "setting the format") &&
               Succeeded(frame->WritePixels(height, rowSize, static_cast<UINT>(bgr.size()), bgr.data()),
                         "writing the pixels") &&
               Succeeded(frame->Commit(), "finishing the picture") && Succeeded(encoder->Commit(), "finishing the file");
    }
}
