#include <windows.h>
#include <cstdio>
#include <cstring>
#include <string>
#include "../ezorsia/NativeCodePage.h"

static int failures;
static void Check(const char* name, bool ok) { printf("%s %s\n", ok ? "PASS" : "FAIL", name); if (!ok) ++failures; }

static const char kText[] = "\xE3\x79\xD4\xC2\xC3\xB0\xCF\xD5\xB5\xBA"; // the project name in GBK, first byte pair is a traditional character
static const wchar_t kWide[] = L"\x9280\x6708\x5192\x9669\x5C9B";

static LRESULT CALLBACK Proc(HWND w, UINT m, WPARAM a, LPARAM b) { return DefWindowProcA(w, m, a, b); }
static std::wstring Title(HWND w) { wchar_t t[64] = {}; InternalGetWindowText(w, t, 64); return t; }

int main() {
    printf("system code page %u\n", GetACP());
    Check("install", NativeCodePage::Install());
    Check("GetACP", GetACP() == 936 && GetOEMCP() == 936);
    CPINFO info{}; Check("GetCPInfo", GetCPInfo(CP_ACP, &info) && info.MaxCharSize == 2 && info.LeadByte[0] == 0x81 && info.LeadByte[1] == 0xFE);
    Check("lead bytes", IsDBCSLeadByte(0xB0) && IsDBCSLeadByte(0xE3) && !IsDBCSLeadByte(0x41));
    wchar_t wide[64] = {}; MultiByteToWideChar(CP_ACP, 0, kText, -1, wide, 64); Check("GBK to Unicode", !wcscmp(wide, kWide));
    char back[64] = {}; WideCharToMultiByte(CP_ACP, 0, kWide, -1, back, 64, nullptr, nullptr); Check("Unicode to GBK", !strcmp(back, kText));
    Check("explicit code pages unchanged", MultiByteToWideChar(CP_UTF8, 0, "\xE9\x8A\x80", -1, wide, 64) == 2 && wide[0] == 0x9280
        && MultiByteToWideChar(932, 0, "\x8B\xE2", -1, wide, 64) == 2 && wide[0] == 0x9280);
    Check("locale", GetUserDefaultLCID() == 0x804 && GetSystemDefaultLangID() == 0x804);
    char upper[64] = {}; LCMapStringA(LOCALE_USER_DEFAULT, LCMAP_UPPERCASE, "\xD2\x61" "a", -1, upper, 64); Check("uppercase keeps trail bytes", !strcmp(upper, "\xD2\x61" "A"));
    Check("CharNext", CharNextA(kText) == kText + 2);

    // ntdll conversion: file names given as GBK must reach the disk as Unicode.
    wchar_t dir[MAX_PATH]; GetTempPathW(MAX_PATH, dir); std::wstring file = std::wstring(dir) + kWide + L".tmp";
    char dirA[MAX_PATH]; GetTempPathA(MAX_PATH, dirA); std::string fileA = std::string(dirA) + kText + ".tmp";
    DeleteFileW(file.c_str());
    HANDLE h = CreateFileA(fileA.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    Check("file name", GetFileAttributesW(file.c_str()) != INVALID_FILE_ATTRIBUTES); DeleteFileW(file.c_str()); DeleteFileA(fileA.c_str());

    std::string folderA = std::string(dirA) + kText; char path[MAX_PATH] = {};
    CreateDirectoryA(folderA.c_str(), nullptr); SetCurrentDirectoryA(folderA.c_str());
    GetCurrentDirectoryA(MAX_PATH, path); Check("current folder", folderA == path);
    WIN32_FIND_DATAA found{}; HANDLE search = FindFirstFileA((std::string(dirA) + "\xE3\x79*").c_str(), &found);
    Check("find file", search != INVALID_HANDLE_VALUE && !strcmp(found.cFileName, kText)); FindClose(search);
    SetCurrentDirectoryA(dirA); Check("remove folder", RemoveDirectoryW((std::wstring(dir) + kWide).c_str())); RemoveDirectoryA(folderA.c_str());
    Check("full path", GetFullPathNameA(kText, MAX_PATH, path, nullptr) && strstr(path, kText));

    WNDCLASSA type{}; type.lpfnWndProc = Proc; type.hInstance = GetModuleHandleA(nullptr); type.lpszClassName = "NativeCodePageTest"; RegisterClassA(&type);
    HWND window = CreateWindowExA(0, "NativeCodePageTest", kText, WS_OVERLAPPEDWINDOW, 0, 0, 100, 100, nullptr, nullptr, type.hInstance, nullptr);
    Check("title from CreateWindow", Title(window) == kWide);
    SetWindowTextA(window, "x"); SetWindowTextA(window, kText); Check("title from SetWindowText", Title(window) == kWide);
    char read[64] = {}; GetWindowTextA(window, read, 64); Check("GetWindowText", !strcmp(read, kText));
    HWND edit = CreateWindowExA(0, "EDIT", "", WS_POPUP, 0, 0, 100, 20, nullptr, nullptr, type.hInstance, nullptr);
    SendMessageW(edit, WM_CHAR, 0x9280, 1); memset(read, 0, sizeof read); GetWindowTextA(edit, read, 64); Check("typed character", !strcmp(read, "\xE3\x79"));
    HFONT font = CreateFontW(-12, 0, 0, 0, 400, 0, 0, 0, DEFAULT_CHARSET, 0, 0, 0, 0, L"Arial"); HDC dc = CreateCompatibleDC(nullptr); HGDIOBJ old = SelectObject(dc, font);
    WORD glyphs[2]; GetGlyphIndicesW(dc, L"\x5C9B\x9280", 2, glyphs, GGI_MARK_NONEXISTING_GLYPHS);
    wchar_t face[64] = {}; GetTextFaceW(dc, 64, face); printf("font %ls charset %d glyphs %x %x\n", face, GetTextCharset(dc), glyphs[0], glyphs[1]);
    Check("Chinese font", GetTextCharset(dc) == GB2312_CHARSET && glyphs[0] != 0xFFFF && glyphs[1] != 0xFFFF); SelectObject(dc, old); DeleteDC(dc); DeleteObject(font);
    DestroyWindow(edit); DestroyWindow(window);
    printf(failures ? "%d FAILED\n" : "all passed\n", failures);
    return failures;
}
