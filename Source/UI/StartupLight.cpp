#include "StartupLight.h"
#include "DawnFrame.h"
#include "BinaryData.h"
#include <JuceHeader.h>

#if JUCE_WINDOWS
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #include <windows.h>
 #include <condition_variable>
 #include <mutex>

namespace valley::dawn
{
    // Keep painting even while the JUCE thread is opening devices or a project.
    // No JUCE UI calls or audio state on this thread.
    static void animate (std::stop_token stop, Pixels source)
    {
        using Clock = std::chrono::steady_clock;
        Pixels frame;
        BITMAPINFO bitmap {};
        auto& info = bitmap.bmiHeader;
        info.biSize = sizeof (BITMAPINFOHEADER);
        info.biWidth = width;
        info.biHeight = -height;
        info.biPlanes = 1;
        info.biBitCount = 32;
        info.biCompression = BI_RGB;
        const int x = (GetSystemMetrics (SM_CXSCREEN) - width) / 2;
        const int y = (GetSystemMetrics (SM_CYSCREEN) - height) / 2;
        std::mutex mutex;
        std::unique_lock lock (mutex);
        std::condition_variable_any wait;
        const auto start = Clock::now();
        render (source, frame, 0);
        if (stop.stop_requested()) return;
        auto hwnd = CreateWindowExW (WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE,
                                    L"STATIC", L"", WS_POPUP | SS_BLACKRECT,
                                    x, y, width, height, nullptr, nullptr, GetModuleHandleW (nullptr), nullptr);
        if (hwnd == nullptr) return;
        ShowWindow (hwnd, SW_SHOWNOACTIVATE);
        while (! stop.stop_requested() && IsWindow (hwnd))
        {
            const auto deadline = Clock::now() + std::chrono::milliseconds (40);
            MSG message {};
            while (PeekMessageW (&message, hwnd, 0, 0, PM_REMOVE))
                DispatchMessageW (&message);
            if (! IsWindow (hwnd)) break;
            if (auto dc = GetDC (hwnd))
            {
                SetDIBitsToDevice (dc, 0, 0, width, height, 0, 0, 0, height, frame.data(), &bitmap, DIB_RGB_COLORS);
                ReleaseDC (hwnd, dc);
            }
            render (source, frame, std::chrono::duration<double> (Clock::now() - start).count() + 0.04);
            wait.wait_until (lock, stop, deadline, [] { return false; });
        }
        if (IsWindow (hwnd)) DestroyWindow (hwnd);
    }
}
#endif

std::jthread valley::dawn::show()
{
   #if JUCE_WINDOWS
    try
    {
        const auto logo = juce::ImageFileFormat::loadFrom (BinaryData::Dawn_png, BinaryData::Dawn_pngSize);
        if (logo.getWidth() != width || logo.getHeight() != height) return {};
        juce::Image::BitmapData pixels (logo, juce::Image::BitmapData::readOnly);
        Pixels source (width * height);
        for (int y = 0; y < height; ++y)
            for (int x = 0; x < width; ++x)
                source[static_cast<std::size_t> (y*width+x)] = pixels.getPixelColour (x, y).getARGB();
        return std::jthread (animate, std::move (source));
    }
    catch (...) {} // Branding is optional if a system resource is unavailable.
   #endif
    return {};
}
