#include <windows.h>
#include <cstddef>
#include <string>
#include "NativeCodePage.h"
#include "detours.h"

namespace {
constexpr UINT kPage = NativeCodePage::CodePage;
constexpr LCID kLocale = 0x0804; // zh-CN
constexpr LANGID kLanguage = 0x0804;

UINT Page(UINT page) {
    return page == CP_ACP || page == CP_OEMCP || page == CP_THREAD_ACP ? kPage : page;
}
LCID Locale(LCID locale) {
    return locale == LOCALE_NEUTRAL || locale == LOCALE_USER_DEFAULT || locale == LOCALE_SYSTEM_DEFAULT ? kLocale : locale;
}

decltype(&MultiByteToWideChar) realMultiByteToWideChar;
decltype(&WideCharToMultiByte) realWideCharToMultiByte;
decltype(&GetACP) realGetACP;
decltype(&GetOEMCP) realGetOEMCP;
decltype(&GetCPInfo) realGetCPInfo;
decltype(&IsDBCSLeadByte) realIsDBCSLeadByte;
decltype(&IsDBCSLeadByteEx) realIsDBCSLeadByteEx;
decltype(&GetUserDefaultLCID) realGetUserDefaultLCID;
decltype(&GetSystemDefaultLCID) realGetSystemDefaultLCID;
decltype(&GetUserDefaultLangID) realGetUserDefaultLangID;
decltype(&GetSystemDefaultLangID) realGetSystemDefaultLangID;
decltype(&LCMapStringA) realLCMapStringA;
decltype(&CompareStringA) realCompareStringA;
decltype(&GetStringTypeExA) realGetStringTypeExA;
decltype(&GetLocaleInfoA) realGetLocaleInfoA;
decltype(&CreateWindowExA) realCreateWindowExA;
decltype(&DefWindowProcA) realDefWindowProcA;
decltype(&MessageBoxA) realMessageBoxA;
decltype(&CreateFontIndirectExW) realCreateFontIndirectExW;
decltype(&CreateFontIndirectW) realCreateFontIndirectW;
decltype(&CreateFontW) realCreateFontW;

int WINAPI MultiByteToWideCharHook(UINT page, DWORD flags, LPCCH in, int inSize, LPWSTR out, int outSize) {
    return realMultiByteToWideChar(Page(page), flags, in, inSize, out, outSize);
}
int WINAPI WideCharToMultiByteHook(UINT page, DWORD flags, LPCWCH in, int inSize, LPSTR out, int outSize, LPCCH fallback, LPBOOL used) {
    return realWideCharToMultiByte(Page(page), flags, in, inSize, out, outSize, fallback, used);
}
UINT WINAPI GetACPHook() { return kPage; }
UINT WINAPI GetOEMCPHook() { return kPage; }
BOOL WINAPI GetCPInfoHook(UINT page, LPCPINFO info) { return realGetCPInfo(Page(page), info); }
BOOL WINAPI IsDBCSLeadByteHook(BYTE value) { return realIsDBCSLeadByteEx(kPage, value); }
BOOL WINAPI IsDBCSLeadByteExHook(UINT page, BYTE value) { return realIsDBCSLeadByteEx(Page(page), value); }
LCID WINAPI GetUserDefaultLCIDHook() { return kLocale; }
LCID WINAPI GetSystemDefaultLCIDHook() { return kLocale; }
LANGID WINAPI GetUserDefaultLangIDHook() { return kLanguage; }
LANGID WINAPI GetSystemDefaultLangIDHook() { return kLanguage; }
int WINAPI LCMapStringAHook(LCID locale, DWORD flags, LPCSTR in, int inSize, LPSTR out, int outSize) {
    return realLCMapStringA(Locale(locale), flags, in, inSize, out, outSize);
}
int WINAPI CompareStringAHook(LCID locale, DWORD flags, PCNZCH a, int aSize, PCNZCH b, int bSize) {
    return realCompareStringA(Locale(locale), flags, a, aSize, b, bSize);
}
BOOL WINAPI GetStringTypeExAHook(LCID locale, DWORD type, LPCSTR in, int size, LPWORD out) {
    return realGetStringTypeExA(Locale(locale), type, in, size, out);
}
int WINAPI GetLocaleInfoAHook(LCID locale, LCTYPE type, LPSTR out, int size) {
    return realGetLocaleInfoA(Locale(locale), type, out, size);
}

std::wstring Wide(const char* text) {
    const int size = realMultiByteToWideChar(kPage, 0, text, -1, nullptr, 0);
    std::wstring wide(size > 0 ? size : 1, L'\0');
    if (size > 0) realMultiByteToWideChar(kPage, 0, text, -1, &wide[0], size);
    wide.resize(wide.size() - 1);
    return wide;
}
bool HasNativeText(const char* text) {
    if (!text || IS_INTRESOURCE(text)) return false;
    for (; *text; ++text) if (static_cast<unsigned char>(*text) >= 0x80) return true;
    return false;
}

// Window text is stored by the kernel, which only knows the system code page: hand it Unicode.
LRESULT WINAPI DefWindowProcAHook(HWND window, UINT message, WPARAM wParam, LPARAM lParam) {
    if (message == WM_SETTEXT && HasNativeText(reinterpret_cast<const char*>(lParam)))
        return DefWindowProcW(window, message, wParam, reinterpret_cast<LPARAM>(Wide(reinterpret_cast<const char*>(lParam)).c_str()));
    return realDefWindowProcA(window, message, wParam, lParam);
}
HWND WINAPI CreateWindowExAHook(DWORD exStyle, LPCSTR className, LPCSTR title, DWORD style, int x, int y, int width, int height,
    HWND parent, HMENU menu, HINSTANCE instance, LPVOID param) {
    HWND window = realCreateWindowExA(exStyle, className, title, style, x, y, width, height, parent, menu, instance, param);
    if (window && !(style & WS_CHILD) && HasNativeText(title))
        DefWindowProcW(window, WM_SETTEXT, 0, reinterpret_cast<LPARAM>(Wide(title).c_str()));
    return window;
}
int WINAPI MessageBoxAHook(HWND window, LPCSTR text, LPCSTR caption, UINT type) {
    return MessageBoxW(window, text ? Wide(text).c_str() : nullptr, caption ? Wide(caption).c_str() : nullptr, type);
}

// The client asks for Arial with the default character set, which means the system language:
// without this a Japanese Windows draws Chinese text with Japanese glyphs instead of SimSun.
HFONT WINAPI CreateFontIndirectExWHook(const ENUMLOGFONTEXDVW* font) {
    if (!font || font->elfEnumLogfontEx.elfLogFont.lfCharSet != DEFAULT_CHARSET) return realCreateFontIndirectExW(font);
    ENUMLOGFONTEXDVW copy;
    // Callers may pass a design vector shorter than the declared maximum.
    const size_t used = offsetof(ENUMLOGFONTEXDVW, elfDesignVector) + offsetof(DESIGNVECTOR, dvValues) +
        min(font->elfDesignVector.dvNumAxes, static_cast<DWORD>(MM_MAX_NUMAXES)) * sizeof(LONG);
    memcpy(&copy, font, used);
    copy.elfEnumLogfontEx.elfLogFont.lfCharSet = GB2312_CHARSET;
    return realCreateFontIndirectExW(&copy);
}
// These two do not go through the function above; the A versions do.
HFONT WINAPI CreateFontIndirectWHook(const LOGFONTW* font) {
    if (!font || font->lfCharSet != DEFAULT_CHARSET) return realCreateFontIndirectW(font);
    LOGFONTW copy = *font;
    copy.lfCharSet = GB2312_CHARSET;
    return realCreateFontIndirectW(&copy);
}
HFONT WINAPI CreateFontWHook(int height, int width, int escapement, int orientation, int weight, DWORD italic, DWORD underline,
    DWORD strikeOut, DWORD charSet, DWORD outPrecision, DWORD clipPrecision, DWORD quality, DWORD pitch, LPCWSTR face) {
    return realCreateFontW(height, width, escapement, orientation, weight, italic, underline, strikeOut,
        charSet == DEFAULT_CHARSET ? GB2312_CHARSET : charSet, outPrecision, clipPrecision, quality, pitch, face);
}

// ntdll converts file names, window messages and other "A" arguments by itself, with the system
// code page. RtlResetRtlTranslations does nothing on recent Windows 11, so replace the conversions.
using ToUnicode = LONG(NTAPI*)(PWCH, ULONG, PULONG, const char*, ULONG);
using ToUnicodeSize = LONG(NTAPI*)(PULONG, const char*, ULONG);
using FromUnicode = LONG(NTAPI*)(PCHAR, ULONG, PULONG, const wchar_t*, ULONG);
using FromUnicodeSize = LONG(NTAPI*)(PULONG, const wchar_t*, ULONG);
LONG(NTAPI* customToUnicode)(PVOID, PWCH, ULONG, PULONG, const char*, ULONG);
LONG(NTAPI* unicodeToCustom)(PVOID, PCHAR, ULONG, PULONG, const wchar_t*, ULONG);
ToUnicode realRtlMultiByteToUnicodeN;
ToUnicodeSize realRtlMultiByteToUnicodeSize;
FromUnicode realRtlUnicodeToMultiByteN;
FromUnicodeSize realRtlUnicodeToMultiByteSize;
alignas(8) unsigned char pageTable[128]; // CPTABLEINFO

LONG NTAPI RtlMultiByteToUnicodeNHook(PWCH out, ULONG outBytes, PULONG written, const char* in, ULONG inBytes) {
    return customToUnicode(pageTable, out, outBytes, written, in, inBytes);
}
LONG NTAPI RtlUnicodeToMultiByteNHook(PCHAR out, ULONG outBytes, PULONG written, const wchar_t* in, ULONG inBytes) {
    return unicodeToCustom(pageTable, out, outBytes, written, in, inBytes);
}
LONG NTAPI RtlMultiByteToUnicodeSizeHook(PULONG size, const char* in, ULONG inBytes) {
    *size = inBytes ? realMultiByteToWideChar(kPage, 0, in, static_cast<int>(inBytes), nullptr, 0) * sizeof(wchar_t) : 0;
    return 0;
}
LONG NTAPI RtlUnicodeToMultiByteSizeHook(PULONG size, const wchar_t* in, ULONG inBytes) {
    const int count = static_cast<int>(inBytes / sizeof(wchar_t));
    *size = count ? realWideCharToMultiByte(kPage, 0, in, count, nullptr, 0, nullptr, nullptr) : 0;
    return 0;
}

// Has the conversion built in, so the functions above do not reach it.
struct NtString { USHORT length, capacity; PVOID buffer; };
using AnsiStringToUnicode = LONG(NTAPI*)(NtString*, const NtString*, BOOLEAN);
AnsiStringToUnicode realRtlAnsiStringToUnicodeString;
LONG NTAPI RtlAnsiStringToUnicodeStringHook(NtString* out, const NtString* in, BOOLEAN allocate) {
    const char* text = static_cast<const char*>(in->buffer);
    ULONG bytes = 0;
    RtlMultiByteToUnicodeSizeHook(&bytes, text, in->length);
    if (bytes + sizeof(wchar_t) > 0xFFFE) return static_cast<LONG>(0xC00000F0); // STATUS_INVALID_PARAMETER_2
    if (allocate) {
        out->buffer = HeapAlloc(GetProcessHeap(), 0, bytes + sizeof(wchar_t)); // freed by RtlFreeUnicodeString
        if (!out->buffer) return static_cast<LONG>(0xC0000017); // STATUS_NO_MEMORY
        out->capacity = static_cast<USHORT>(bytes + sizeof(wchar_t));
    } else if (bytes >= out->capacity) return static_cast<LONG>(0x80000005); // STATUS_BUFFER_OVERFLOW
    out->length = static_cast<USHORT>(bytes);
    if (bytes) customToUnicode(pageTable, static_cast<PWCH>(out->buffer), bytes, nullptr, text, in->length);
    static_cast<PWCH>(out->buffer)[bytes / sizeof(wchar_t)] = L'\0';
    return 0;
}

bool LoadPageTable(HMODULE ntdll) {
    const auto section = reinterpret_cast<LONG(NTAPI*)(ULONG, ULONG, PVOID, PVOID*, PULONG)>(GetProcAddress(ntdll, "NtGetNlsSectionPtr"));
    const auto init = reinterpret_cast<void(NTAPI*)(PVOID, PVOID)>(GetProcAddress(ntdll, "RtlInitCodePageTable"));
    customToUnicode = reinterpret_cast<decltype(customToUnicode)>(GetProcAddress(ntdll, "RtlCustomCPToUnicodeN"));
    unicodeToCustom = reinterpret_cast<decltype(unicodeToCustom)>(GetProcAddress(ntdll, "RtlUnicodeToCustomCPN"));
    PVOID page = nullptr;
    ULONG size = 0;
    if (!section || !init || !customToUnicode || !unicodeToCustom || section(11, kPage, nullptr, &page, &size) < 0 || !page) return false; // 11: code page
    init(page, pageTable);
    return true;
}

template <typename T> bool Attach(HMODULE module, HMODULE fallback, const char* name, T& real, T hook) {
    FARPROC target = module ? GetProcAddress(module, name) : nullptr;
    if (!target) target = GetProcAddress(fallback, name);
    real = reinterpret_cast<T>(target);
    return real && DetourAttach(reinterpret_cast<void**>(&real), hook) == NO_ERROR;
}
}

bool NativeCodePage::Install() {
    if (GetACP() == kPage) return true; // Simplified Chinese Windows or Locale Emulator
    if (!IsValidCodePage(kPage)) return false;
    HMODULE kernel32 = GetModuleHandleW(L"kernel32.dll");
    HMODULE base = GetModuleHandleW(L"kernelbase.dll"); // also reaches callers that bypass kernel32
    HMODULE user32 = GetModuleHandleW(L"user32.dll");
    HMODULE ntdll = GetModuleHandleW(L"ntdll.dll");
    if (!LoadPageTable(ntdll)) return false;
    if (DetourTransactionBegin() != NO_ERROR) return false;
    DetourUpdateThread(GetCurrentThread());
#define ATTACH(module, name) Attach(module, kernel32, #name, real##name, &name##Hook)
#define ATTACH_GDI(name) Attach(GetModuleHandleW(L"gdi32full.dll"), GetModuleHandleW(L"gdi32.dll"), #name, real##name, &name##Hook)
    const bool attached =
        ATTACH(base, MultiByteToWideChar) && ATTACH(base, WideCharToMultiByte) && ATTACH(base, GetACP) && ATTACH(base, GetOEMCP) &&
        ATTACH(base, GetCPInfo) && ATTACH(base, IsDBCSLeadByte) && ATTACH(base, IsDBCSLeadByteEx) &&
        ATTACH(base, GetUserDefaultLCID) && ATTACH(base, GetSystemDefaultLCID) &&
        ATTACH(base, GetUserDefaultLangID) && ATTACH(base, GetSystemDefaultLangID) &&
        ATTACH(base, LCMapStringA) && ATTACH(base, CompareStringA) && ATTACH(base, GetStringTypeExA) && ATTACH(base, GetLocaleInfoA) &&
        ATTACH(user32, CreateWindowExA) && ATTACH(user32, DefWindowProcA) && ATTACH(user32, MessageBoxA) &&
        ATTACH_GDI(CreateFontIndirectExW) && ATTACH_GDI(CreateFontIndirectW) && ATTACH_GDI(CreateFontW) &&
        ATTACH(ntdll, RtlMultiByteToUnicodeN) && ATTACH(ntdll, RtlMultiByteToUnicodeSize) &&
        ATTACH(ntdll, RtlUnicodeToMultiByteN) && ATTACH(ntdll, RtlUnicodeToMultiByteSize) &&
        ATTACH(ntdll, RtlAnsiStringToUnicodeString);
#undef ATTACH_GDI
#undef ATTACH
    if (!attached) { DetourTransactionAbort(); return false; }
    return DetourTransactionCommit() == NO_ERROR;
}
