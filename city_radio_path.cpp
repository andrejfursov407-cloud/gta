#include <filesystem>
#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#endif

namespace city::radio {
std::filesystem::path applicationDirectory(const char* fallback) {
#ifdef _WIN32
    // Raylib exposes its application directory as narrow text. Use the
    // executable's actual UTF-16 path for installation names in any language.
    wchar_t buffer[32768]{};
    const DWORD n=GetModuleFileNameW(nullptr,buffer,static_cast<DWORD>(sizeof(buffer)/sizeof(buffer[0])));
    if(n>0 && n<sizeof(buffer)/sizeof(buffer[0]))
        return std::filesystem::path(std::wstring(buffer,n)).parent_path();
#endif
    return std::filesystem::path(fallback);
}
}
