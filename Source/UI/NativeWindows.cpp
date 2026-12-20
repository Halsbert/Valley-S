// Utilidades nativas (sin JUCE, para no mezclar cabeceras de Windows con las de JUCE):
// ventanas, prioridad, CPU y memoria del proceso, informe de fallos y guardia de plugins externos.

#include <algorithm>
#include <cstdio>
#include <string>
#include "../Engine/NativeHelpers.h"

#ifdef _WIN32
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #include <windows.h>
 #include <psapi.h>
 #include <dbghelp.h>
 #include <tlhelp32.h>
 #include <malloc.h>
 #include <float.h>

 #pragma comment (lib, "dbghelp.lib")
 #pragma comment (lib, "psapi.lib")

namespace
{
    DWORD mainThreadId = 0;

    //==============================================================================
    // Guardia de plugins: solo se capturan fallos de verdad (no los avisos que Windows usa
    // para otras cosas, como dar nombre a un hilo)
    int guardFilter (unsigned int code)
    {
        switch (code)
        {
            case EXCEPTION_ACCESS_VIOLATION:
            case EXCEPTION_IN_PAGE_ERROR:
            case EXCEPTION_ILLEGAL_INSTRUCTION:
            case EXCEPTION_PRIV_INSTRUCTION:
            case EXCEPTION_INT_DIVIDE_BY_ZERO:
            case EXCEPTION_INT_OVERFLOW:
            case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
            case EXCEPTION_DATATYPE_MISALIGNMENT:
            case EXCEPTION_FLT_DENORMAL_OPERAND:
            case EXCEPTION_FLT_DIVIDE_BY_ZERO:
            case EXCEPTION_FLT_INEXACT_RESULT:
            case EXCEPTION_FLT_INVALID_OPERATION:
            case EXCEPTION_FLT_OVERFLOW:
            case EXCEPTION_FLT_STACK_CHECK:
            case EXCEPTION_FLT_UNDERFLOW:
            case EXCEPTION_STACK_OVERFLOW:
            case 0xE06D7363u:   // excepción de C++ que se escapa del plugin
                return EXCEPTION_EXECUTE_HANDLER;

            default:
                return EXCEPTION_CONTINUE_SEARCH;
        }
    }

    // Sin objetos con destructor: así __try/__except es válido con /EHsc
    unsigned int guardedCallImpl (void (*fn) (void*), void* ctx)
    {
        __try
        {
            fn (ctx);
        }
        __except (guardFilter (GetExceptionCode()))
        {
            return GetExceptionCode();
        }

        return 0;
    }

    //==============================================================================
    const char* exceptionName (DWORD code)
    {
        switch (code)
        {
            case EXCEPTION_ACCESS_VIOLATION:         return "acceso a memoria no válida";
            case EXCEPTION_IN_PAGE_ERROR:            return "error al leer una página de memoria";
            case EXCEPTION_ILLEGAL_INSTRUCTION:      return "instrucción no válida para este procesador";
            case EXCEPTION_PRIV_INSTRUCTION:         return "instrucción privilegiada";
            case EXCEPTION_INT_DIVIDE_BY_ZERO:       return "división entera por cero";
            case EXCEPTION_INT_OVERFLOW:             return "desbordamiento entero";
            case EXCEPTION_STACK_OVERFLOW:           return "desbordamiento de pila";
            case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:    return "fuera de los límites";
            case EXCEPTION_DATATYPE_MISALIGNMENT:    return "dato desalineado";
            case EXCEPTION_FLT_DIVIDE_BY_ZERO:
            case EXCEPTION_FLT_INVALID_OPERATION:
            case EXCEPTION_FLT_OVERFLOW:
            case EXCEPTION_FLT_UNDERFLOW:
            case EXCEPTION_FLT_DENORMAL_OPERAND:
            case EXCEPTION_FLT_INEXACT_RESULT:
            case EXCEPTION_FLT_STACK_CHECK:          return "excepción de coma flotante";
            case 0xE06D7363u:                        return "excepción de C++ sin capturar";
            case 0xC0000409u:                        return "corrupción de pila detectada";
            case 0xC0000374u:                        return "memoria dañada (heap)";
            default:                                 return "fallo";
        }
    }

    std::string fileNameOnly (const char* path)
    {
        std::string p (path != nullptr ? path : "");
        const auto slash = p.find_last_of ("\\/");
        return slash == std::string::npos ? p : p.substr (slash + 1);
    }

    /** Módulo (exe o DLL) que contiene la dirección, y desplazamiento dentro de él. */
    std::string moduleOf (const void* address, bool withOffset)
    {
        HMODULE m = nullptr;

        if (GetModuleHandleExA (GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                                (LPCSTR) address, &m) && m != nullptr)
        {
            char path[MAX_PATH] {};
            GetModuleFileNameA (m, path, MAX_PATH);
            auto name = fileNameOnly (path);

            if (withOffset)
            {
                char off[40];
                std::snprintf (off, sizeof (off), "+0x%llX", (unsigned long long) ((const char*) address - (const char*) m));
                name += off;
            }

            return name;
        }

        return "?";
    }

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

    double nativeProcessMemoryMB()
    {
        PROCESS_MEMORY_COUNTERS_EX pmc {};

        if (GetProcessMemoryInfo (GetCurrentProcess(), reinterpret_cast<PROCESS_MEMORY_COUNTERS*> (&pmc), sizeof (pmc)))
            return (double) pmc.PrivateUsage / (1024.0 * 1024.0);

        return 0.0;
    }

    unsigned int nativeGuardedCall (void (*fn) (void*), void* ctx)
    {
        const unsigned int code = guardedCallImpl (fn, ctx);

        if (code == EXCEPTION_STACK_OVERFLOW)
            _resetstkoflw();   // vuelve a poner la página de guarda de la pila

        if (code != 0)
            _clearfp();

        return code;
    }

    bool nativeCanGuard()     { return true; }

    void nativeMarkMainThread()     { mainThreadId = GetCurrentThreadId(); }

    namespace
    {
       #if defined (_M_X64)
        /** Recorre una pila a partir de un contexto y la escribe con nombres de funciones. */
        void appendStack (std::string& s, HANDLE process, HANDLE thread, CONTEXT context, int maxFrames)
        {
            STACKFRAME64 frame {};
            frame.AddrPC.Offset    = context.Rip;  frame.AddrPC.Mode    = AddrModeFlat;
            frame.AddrFrame.Offset = context.Rbp;  frame.AddrFrame.Mode = AddrModeFlat;
            frame.AddrStack.Offset = context.Rsp;  frame.AddrStack.Mode = AddrModeFlat;
            char line[1200];

            for (int i = 0; i < maxFrames; ++i)
            {
                if (! StackWalk64 (IMAGE_FILE_MACHINE_AMD64, process, thread, &frame, &context,
                                   nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
                    break;

                const DWORD64 address = frame.AddrPC.Offset;

                if (address == 0)
                    break;

                alignas (SYMBOL_INFO) char symbolBuffer[sizeof (SYMBOL_INFO) + 512] {};
                auto* symbol = reinterpret_cast<SYMBOL_INFO*> (symbolBuffer);
                symbol->SizeOfStruct = sizeof (SYMBOL_INFO);
                symbol->MaxNameLen = 511;
                DWORD64 displacement = 0;
                std::string function;

                if (SymFromAddr (process, address, &displacement, symbol))
                    function = std::string ("!") + symbol->Name;

                IMAGEHLP_LINE64 lineInfo {};
                lineInfo.SizeOfStruct = sizeof (lineInfo);
                DWORD lineDisplacement = 0;
                std::string where;

                if (SymGetLineFromAddr64 (process, address, &lineDisplacement, &lineInfo))
                    where = " (" + fileNameOnly (lineInfo.FileName) + ":" + std::to_string (lineInfo.LineNumber) + ")";

                std::snprintf (line, sizeof (line), "%2d  %s%s%s\n", i,
                               moduleOf ((const void*) address, function.empty()).c_str(), function.c_str(), where.c_str());
                s += line;
            }
        }

        void initSymbols (HANDLE process)
        {
            char exePath[MAX_PATH] {};
            GetModuleFileNameA (nullptr, exePath, MAX_PATH);
            std::string folder (exePath);
            folder = folder.substr (0, folder.find_last_of ("\\/"));
            SymSetOptions (SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS);
            SymInitialize (process, folder.c_str(), TRUE);
        }
       #endif
    }

    std::string nativeDescribeAllThreads()
    {
        std::string s;

       #if defined (_M_X64)
        HANDLE process = GetCurrentProcess();
        initSymbols (process);
        const DWORD self = GetCurrentThreadId(), pid = GetCurrentProcessId();
        HANDLE snap = CreateToolhelp32Snapshot (TH32CS_SNAPTHREAD, 0);

        if (snap == INVALID_HANDLE_VALUE)
            return s;

        THREADENTRY32 te {};
        te.dwSize = sizeof (te);

        for (BOOL ok = Thread32First (snap, &te); ok; ok = Thread32Next (snap, &te))
        {
            if (te.th32OwnerProcessID != pid || te.th32ThreadID == self)
                continue;

            HANDLE thread = OpenThread (THREAD_SUSPEND_RESUME | THREAD_GET_CONTEXT | THREAD_QUERY_INFORMATION, FALSE, te.th32ThreadID);

            if (thread == nullptr)
                continue;

            // Se para un instante solo para leer dónde está (sin pedir memoria mientras tanto)
            CONTEXT context {};
            context.ContextFlags = CONTEXT_FULL;
            bool got = false;

            if (SuspendThread (thread) != (DWORD) -1)
            {
                got = GetThreadContext (thread, &context) != 0;
                ResumeThread (thread);
            }

            char header[160];
            std::snprintf (header, sizeof (header), "\nHilo %lu%s:\n", (unsigned long) te.th32ThreadID,
                           te.th32ThreadID == mainThreadId ? " (principal, interfaz)" : "");
            s += header;

            if (got)
                appendStack (s, process, thread, context, 24);

            CloseHandle (thread);
        }

        CloseHandle (snap);
        SymCleanup (process);
       #endif

        return s;
    }

    std::string nativeDescribeCrash (void* exceptionInfo)
    {
        auto* ep = static_cast<EXCEPTION_POINTERS*> (exceptionInfo);

        if (ep == nullptr || ep->ExceptionRecord == nullptr || ep->ContextRecord == nullptr)
            return {};

        std::string s;
        char line[1200];
        const auto* rec = ep->ExceptionRecord;

        std::snprintf (line, sizeof (line), "Fallo 0x%08lX (%s)\n", (unsigned long) rec->ExceptionCode, exceptionName (rec->ExceptionCode));
        s += line;

        if (rec->ExceptionCode == EXCEPTION_ACCESS_VIOLATION && rec->NumberParameters >= 2)
        {
            const auto kind = rec->ExceptionInformation[0];
            std::snprintf (line, sizeof (line), "  Intento de %s en la dirección 0x%llX\n",
                           kind == 0 ? "lectura" : kind == 1 ? "escritura" : "ejecución",
                           (unsigned long long) rec->ExceptionInformation[1]);
            s += line;
        }

        s += "Dónde: " + moduleOf (rec->ExceptionAddress, true) + "\n";
        s += std::string ("Hilo: ") + (GetCurrentThreadId() == mainThreadId ? "principal (interfaz)" : "otro (audio o tarea de fondo)") + "\n\n";

       #if defined (_M_X64)
        HANDLE process = GetCurrentProcess();
        char exePath[MAX_PATH] {};
        GetModuleFileNameA (nullptr, exePath, MAX_PATH);
        std::string folder (exePath);
        folder = folder.substr (0, folder.find_last_of ("\\/"));

        // Los símbolos (Valley S.pdb) van junto al .exe
        SymSetOptions (SYMOPT_UNDNAME | SYMOPT_DEFERRED_LOADS | SYMOPT_LOAD_LINES | SYMOPT_FAIL_CRITICAL_ERRORS);
        SymInitialize (process, folder.c_str(), TRUE);

        CONTEXT context = *ep->ContextRecord;
        STACKFRAME64 frame {};
        frame.AddrPC.Offset    = context.Rip;  frame.AddrPC.Mode    = AddrModeFlat;
        frame.AddrFrame.Offset = context.Rbp;  frame.AddrFrame.Mode = AddrModeFlat;
        frame.AddrStack.Offset = context.Rsp;  frame.AddrStack.Mode = AddrModeFlat;

        s += "Pila de llamadas:\n";

        for (int i = 0; i < 48; ++i)
        {
            if (! StackWalk64 (IMAGE_FILE_MACHINE_AMD64, process, GetCurrentThread(), &frame, &context,
                               nullptr, SymFunctionTableAccess64, SymGetModuleBase64, nullptr))
                break;

            const DWORD64 address = frame.AddrPC.Offset;

            if (address == 0)
                break;

            alignas (SYMBOL_INFO) char symbolBuffer[sizeof (SYMBOL_INFO) + 512] {};
            auto* symbol = reinterpret_cast<SYMBOL_INFO*> (symbolBuffer);
            symbol->SizeOfStruct = sizeof (SYMBOL_INFO);
            symbol->MaxNameLen = 511;
            DWORD64 displacement = 0;
            std::string function;

            if (SymFromAddr (process, address, &displacement, symbol))
                function = std::string ("!") + symbol->Name;

            IMAGEHLP_LINE64 lineInfo {};
            lineInfo.SizeOfStruct = sizeof (lineInfo);
            DWORD lineDisplacement = 0;
            std::string where;

            if (SymGetLineFromAddr64 (process, address, &lineDisplacement, &lineInfo))
                where = " (" + fileNameOnly (lineInfo.FileName) + ":" + std::to_string (lineInfo.LineNumber) + ")";

            std::snprintf (line, sizeof (line), "%2d  %s%s%s\n", i,
                           moduleOf ((const void*) address, function.empty()).c_str(), function.c_str(), where.c_str());
            s += line;
        }

        SymCleanup (process);
       #endif

        return s;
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
#include <unistd.h>

namespace valley
{
    void nativeSetProcessPriority (int) {}

    double nativeProcessMemoryMB()
    {
        long pages = 0, resident = 0;

        if (auto* f = std::fopen ("/proc/self/statm", "r"))
        {
            if (std::fscanf (f, "%ld %ld", &pages, &resident) != 2)
                resident = 0;

            std::fclose (f);
        }

        return (double) resident * (double) sysconf (_SC_PAGESIZE) / (1024.0 * 1024.0);
    }

    unsigned int nativeGuardedCall (void (*fn) (void*), void* ctx)
    {
        fn (ctx);
        return 0;
    }

    bool nativeCanGuard()                       { return false; }
    void nativeMarkMainThread()                 {}
    std::string nativeDescribeCrash (void*)     { return {}; }
    std::string nativeDescribeAllThreads()      { return {}; }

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
