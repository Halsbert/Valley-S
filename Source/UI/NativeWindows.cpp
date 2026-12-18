// Utilidades nativas de ventanas (sin JUCE, para no mezclar cabeceras de Windows con las de JUCE)

#include <algorithm>

#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>

namespace
{
    struct ExtentSearch
    {
        POINT origin;
        long right = 0, bottom = 0;
    };

    BOOL CALLBACK collectChild (HWND child, LPARAM param)
    {
        auto& s = *reinterpret_cast<ExtentSearch*> (param);

        if (! IsWindowVisible (child))
            return TRUE;

        RECT r;

        if (GetWindowRect (child, &r))
        {
            s.right  = (std::max) (s.right,  r.right  - s.origin.x);
            s.bottom = (std::max) (s.bottom, r.bottom - s.origin.y);
        }

        return TRUE;
    }
}

namespace valley
{
    void nativeSetProcessPriority (int level)
    {
        // 0 normal · 1 y 2 alta (nunca «tiempo real» del sistema: puede congelar Windows)
        SetPriorityClass (GetCurrentProcess(), level > 0 ? HIGH_PRIORITY_CLASS : NORMAL_PRIORITY_CLASS);
    }

    double nativeProcessCpuSeconds()
    {
        FILETIME created, exited, kernel, user;

        if (! GetProcessTimes (GetCurrentProcess(), &created, &exited, &kernel, &user))
            return 0.0;

        auto toSec = [] (const FILETIME& f) { return (double) ((((unsigned long long) f.dwHighDateTime) << 32) | f.dwLowDateTime) * 1.0e-7; };
        return toSec (kernel) + toSec (user);
    }

    /** La ventana 'child' pasa a ser «propiedad» de 'owner': siempre por delante de ella (salvo minimizada)
        y se minimiza con ella, pero no por encima de otros programas. */
    bool setNativeOwner (void* child, void* owner)
    {
        if (child == nullptr || owner == nullptr || child == owner)
            return false;

        SetWindowLongPtr (static_cast<HWND> (child), GWLP_HWNDPARENT, reinterpret_cast<LONG_PTR> (owner));
        return true;
    }

    /** Tamaño (en píxeles físicos) que ocupan de verdad las ventanas hijas, p. ej. la interfaz de un plugin. */
    bool getNativeChildExtent (void* parentHandle, int& width, int& height)
    {
        auto parent = static_cast<HWND> (parentHandle);

        if (parent == nullptr)
            return false;

        ExtentSearch s;
        s.origin = { 0, 0 };
        ClientToScreen (parent, &s.origin);
        EnumChildWindows (parent, collectChild, reinterpret_cast<LPARAM> (&s));

        if (s.right <= 0 || s.bottom <= 0)
            return false;

        width = (int) s.right;
        height = (int) s.bottom;
        return true;
    }
}

#else

#include <ctime>

namespace valley
{
    void nativeSetProcessPriority (int) {}

    double nativeProcessCpuSeconds()
    {
        timespec ts {};
        clock_gettime (CLOCK_PROCESS_CPUTIME_ID, &ts);
        return (double) ts.tv_sec + (double) ts.tv_nsec * 1.0e-9;
    }

    bool getNativeChildExtent (void*, int&, int&)   { return false; }
    bool setNativeOwner (void*, void*)              { return false; }
}

#endif
