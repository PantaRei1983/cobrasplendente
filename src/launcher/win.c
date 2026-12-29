/* win.c -- the launcher's system side on Windows */
#ifdef _WIN32
#include <windows.h>
#include <wininet.h>
#include <commdlg.h>
#include <shlobj.h>
#include <stdio.h>
#include <stdlib.h>
#include <SDL2/SDL.h>
#include "work.h"

static wchar_t *wide(const char *s) { static __thread wchar_t b[4][4096]; static __thread int k; k = (k + 1) & 3; b[k][0] = 0; MultiByteToWideChar(CP_UTF8, 0, s, -1, b[k], 4096); return b[k]; }

bool sys_download(const char *url, const char *to, volatile float *part, char *detail, int dn, volatile bool *stop, char *why, int wn)
{
    static char buf[1 << 16];
    bool ok = false;
    HINTERNET net = InternetOpenW(L"CobraSplendente", INTERNET_OPEN_TYPE_PRECONFIG, NULL, NULL, 0), f = NULL;
    FILE *o = _wfopen(wide(to), L"wb");
    if (net) f = InternetOpenUrlW(net, wide(url), NULL, 0, INTERNET_FLAG_NO_CACHE_WRITE | INTERNET_FLAG_NO_UI | INTERNET_FLAG_RELOAD, 0);
    if (!o) snprintf(why, (size_t)wn, "%s cannot be written.", to);
    if (!f) snprintf(why, (size_t)wn, "The download could not start (Windows error %lu). Check the internet connection and try again.", GetLastError());
    if (f && o) {
        DWORD status = 0, size = 0, n = sizeof status;
        double got = 0;
        HttpQueryInfoW(f, HTTP_QUERY_STATUS_CODE | HTTP_QUERY_FLAG_NUMBER, &status, &n, NULL); n = sizeof size;
        HttpQueryInfoW(f, HTTP_QUERY_CONTENT_LENGTH | HTTP_QUERY_FLAG_NUMBER, &size, &n, NULL);
        ok = status == 200;
        if (!ok) snprintf(why, (size_t)wn, "The download server answered %lu.", status);
        while (ok) {
            if (*stop) { ok = false; snprintf(why, (size_t)wn, "Stopped."); break; }
            if (!InternetReadFile(f, buf, sizeof buf, &n)) { ok = false; snprintf(why, (size_t)wn, "The download was interrupted (Windows error %lu).", GetLastError()); break; }
            if (!n) break;
            if (fwrite(buf, 1, n, o) != n) { ok = false; snprintf(why, (size_t)wn, "The disk is full."); break; }
            got += n;
            if (size) *part = (float)(got / size);
            snprintf(detail, (size_t)dn, size ? "%.0f of %.0f MB" : "%.1f MB", got / 1e6, size / 1e6);
        }
    }
    if (o) fclose(o);
    if (f) InternetCloseHandle(f);
    if (net) InternetCloseHandle(net);
    return ok;
}

int sys_run(const char *cmd, const char *dir, const char *log)
{
    SECURITY_ATTRIBUTES sa = { sizeof sa, NULL, TRUE };
    HANDLE h = CreateFileW(wide(log), FILE_APPEND_DATA, FILE_SHARE_READ | FILE_SHARE_WRITE, &sa, OPEN_ALWAYS, 0, NULL);
    STARTUPINFOW si = { .cb = sizeof si, .dwFlags = STARTF_USESTDHANDLES, .hStdOutput = h, .hStdError = h };
    PROCESS_INFORMATION pi;
    DWORD code = 1;
    wchar_t *c = malloc(65536 * 2);
    if (!c) return -1;
    MultiByteToWideChar(CP_UTF8, 0, cmd, -1, c, 65536);
    const BOOL ok = CreateProcessW(NULL, c, NULL, NULL, TRUE, CREATE_NO_WINDOW | BELOW_NORMAL_PRIORITY_CLASS, NULL, wide(dir), &si, &pi);
    free(c);
    if (h != INVALID_HANDLE_VALUE) CloseHandle(h);
    if (!ok) return -1;
    WaitForSingleObject(pi.hProcess, INFINITE);
    GetExitCodeProcess(pi.hProcess, &code);
    CloseHandle(pi.hThread); CloseHandle(pi.hProcess);
    return (int)code;
}

static HANDLE game_is; static DWORD game_id;             /* what was started last (sys_hand_over) */
bool sys_spawn(const char *exe)
{
    STARTUPINFOW si = { .cb = sizeof si };
    PROCESS_INFORMATION pi;
    if (!CreateProcessW(wide(exe), NULL, NULL, NULL, FALSE, 0, NULL, NULL, &si, &pi)) return false;
    CloseHandle(pi.hThread);
    if (game_is) CloseHandle(game_is);
    game_is = pi.hProcess; game_id = pi.dwProcessId;
    return true;
}

/* the game just started gets the foreground from the launcher, which has it: gone before the game's window is there, it would leave it to the next window
 * (a browser), and Windows may refuse it to the game after that */
static BOOL CALLBACK its_window(HWND h, LPARAM to)
{
    DWORD id = 0; RECT r;
    GetWindowThreadProcessId(h, &id);
    if (id != game_id || !IsWindowVisible(h) || GetWindow(h, GW_OWNER) || !GetClientRect(h, &r) || !r.right) return TRUE;
    *(HWND *)to = h; return FALSE;
}
void sys_hand_over(void)
{
    if (!game_is) return;
    AllowSetForegroundWindow(game_id);
    HWND h = NULL;
    for (int t = 0; t < 750 && !h && WaitForSingleObject(game_is, 20) == WAIT_TIMEOUT && !SDL_HasEvent(SDL_QUIT); t++) { SDL_PumpEvents(); EnumWindows(its_window, (LPARAM)&h); }
    if (h) {
        AllowSetForegroundWindow(game_id); SetForegroundWindow(h);
        for (int t = 0; t < 25 && GetForegroundWindow() != h; t++) { SDL_PumpEvents(); Sleep(20); }
    }
}

int sys_wait(void)
{
    DWORD code = 1;
    if (!game_is) return 1;
    WaitForSingleObject(game_is, INFINITE);
    GetExitCodeProcess(game_is, &code);
    return (int)code;
}
void sys_print(const char *line)
{
    const HANDLE h = GetStdHandle(STD_OUTPUT_HANDLE);
    char b[1300];
    DWORD done;
    const int n = snprintf(b, sizeof b, "%s\n", line);
    if (h && h != INVALID_HANDLE_VALUE) WriteFile(h, b, (DWORD)(n < (int)sizeof b ? n : (int)sizeof b - 1), &done, NULL);
}

bool sys_open_dialog(const char *title, const char *filter, char *path, int n)
{
    wchar_t p[1024] = L"", f[256] = L"";
    MultiByteToWideChar(CP_UTF8, 0, filter, 200, f, 255);                 /* pairs of strings, each ended by a zero */
    OPENFILENAMEW o = { .lStructSize = sizeof o, .lpstrFilter = f, .lpstrFile = p, .nMaxFile = 1024, .lpstrTitle = wide(title), .Flags = OFN_FILEMUSTEXIST | OFN_NOCHANGEDIR | OFN_EXPLORER };
    return GetOpenFileNameW(&o) && WideCharToMultiByte(CP_UTF8, 0, p, -1, path, n, NULL, NULL);
}

void sys_new_icons(void)
{
    wchar_t p[1024], *name;
    if (!GetModuleFileNameW(NULL, p, 1024) || !(name = wcsrchr(p, L'\\'))) return;
    SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, p, NULL);
    for (int g = 0; g < 2; g++) { wcscpy(name + 1, wide(games[g].exe)); SHChangeNotify(SHCNE_UPDATEITEM, SHCNF_PATHW, p, NULL); }
    SHChangeNotify(SHCNE_ASSOCCHANGED, SHCNF_IDLIST | SHCNF_FLUSHNOWAIT, NULL, NULL);
}

void sys_runnable(const char *path) { (void)path; }
bool sys_mkdir(const char *path) { return CreateDirectoryW(wide(path), NULL) || GetLastError() == ERROR_ALREADY_EXISTS; }
bool sys_exists(const char *path) { return GetFileAttributesW(wide(path)) != INVALID_FILE_ATTRIBUTES; }
bool sys_copy(const char *from, const char *to) { return CopyFileW(wide(from), wide(to), FALSE); }
bool sys_move(const char *from, const char *to) { return MoveFileExW(wide(from), wide(to), MOVEFILE_REPLACE_EXISTING); }

static bool walk(const wchar_t *dir, bool del, double *mb)
{
    wchar_t p[2048];
    WIN32_FIND_DATAW f;
    bool ok = true;
    _snwprintf(p, 2048, L"%ls\\*", dir);
    const HANDLE h = FindFirstFileW(p, &f);
    if (h == INVALID_HANDLE_VALUE) return false;
    do {
        if (!wcscmp(f.cFileName, L".") || !wcscmp(f.cFileName, L"..")) continue;
        _snwprintf(p, 2048, L"%ls\\%ls", dir, f.cFileName);
        if (f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) { if (del) ok &= f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY ? RemoveDirectoryW(p) : DeleteFileW(p); }      /* a link: never what it points to */
        else if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) ok &= walk(p, del, mb);
        else { if (mb) *mb += (f.nFileSizeHigh * 4294967296.0 + f.nFileSizeLow) / 1e6; if (del) { if (f.dwFileAttributes & FILE_ATTRIBUTE_READONLY) SetFileAttributesW(p, FILE_ATTRIBUTE_NORMAL); ok &= DeleteFileW(p); } }
    } while (FindNextFileW(h, &f));
    FindClose(h);
    if (del) ok &= RemoveDirectoryW(dir);
    return ok;
}
bool sys_remove_tree(const char *path) { wchar_t w[1024]; wcsncpy(w, wide(path), 1023); w[1023] = 0; return walk(w, true, NULL); }
double sys_tree_mb(const char *path) { double mb = 0; wchar_t w[1024]; wcsncpy(w, wide(path), 1023); w[1023] = 0; walk(w, false, &mb); return mb; }
#endif
