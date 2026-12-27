// OpenQQmusic - 32-bit driver for QQMusicCommon.dll's EncAndDesMediaFile.
// Decrypts .mflac / .mgg / .mmp4 (and any EncType==2 container).
//
// build (llvm-mingw, i686):
//   clang --target=i686-w64-mingw32 -O3 -municode host.c -o OpenQQmusic.exe -lkernel32 -luser32
//
// usage:
//   OpenQQmusic <in> <out> [ekey]        one file
//   OpenQQmusic @jobs.txt                offline batch: each line "in<TAB>out<TAB>ekey"
//   OpenQQmusic --client @jobs.txt       client-assisted batch: inject omc_client.dll into
//                                        the running 32-bit QQMusic.exe and decrypt inside it
//
// QQMusicCommon.dll + CommonFunction.dll + VMProtectSDK32.dll must sit next to
// the exe: QQMusicCommon loads CommonFunction.dll from the exe directory.

#include <windows.h>
#include <tlhelp32.h>
#include <stdio.h>
#include <stdlib.h>

typedef void*          (__thiscall *fn_ctor)(void* self);
typedef void           (__thiscall *fn_dtor)(void* self);
typedef unsigned char  (__thiscall *fn_open)(void* self, const wchar_t* path, int a, int b);
typedef unsigned       (__thiscall *fn_getsize)(void* self);
typedef unsigned       (__thiscall *fn_read)(void* self, unsigned char* buf, unsigned len, __int64 off);
typedef unsigned char  (__thiscall *fn_setekey)(void* self, const char* key, int len);

#define CHUNK (4u * 1024 * 1024)
#define CLIENT_IDLE_TIMEOUT_MS 120000
#define CLIENT_READY_TIMEOUT_MS 10000

static fn_ctor    p_ctor;
static fn_dtor    p_dtor;
static fn_open    p_open;
static fn_getsize p_getsize;
static fn_read    p_read;
static fn_setekey p_setekey;
static unsigned char* g_buf;
static DWORD g_start;

static int decrypt_one(const wchar_t* in, const wchar_t* out, const char* ekey,
                       int ekey_len, int job_id)
{
    void* obj = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 0x28);
    if (!obj) return 20;
    p_ctor(obj);

    DWORD t_open = GetTickCount();
    if (!p_open(obj, in, 1, 0)) {
        fwprintf(stderr, L"FAIL\t%d\topen\n", job_id);
        p_dtor(obj); HeapFree(GetProcessHeap(), 0, obj);
        return 5;
    }
    t_open = GetTickCount() - t_open;

    unsigned total = p_getsize(obj);
    if (!total) {
        fwprintf(stderr, L"FAIL\t%d\tempty\n", job_id);
        p_dtor(obj); HeapFree(GetProcessHeap(), 0, obj);
        return 6;
    }

    if (ekey && ekey_len > 0 && p_setekey)
        p_setekey(obj, ekey, ekey_len);

    HANDLE h = CreateFileW(out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        fwprintf(stderr, L"FAIL\t%d\tcreate:%lu\n", job_id, GetLastError());
        p_dtor(obj); HeapFree(GetProcessHeap(), 0, obj);
        return 7;
    }

    DWORD t0 = GetTickCount();
    unsigned long long off = 0;
    int rc = 0;
    while (off < total) {
        unsigned want = (unsigned)((total - off) < CHUNK ? (total - off) : CHUNK);
        unsigned got = p_read(obj, g_buf, want, (__int64)off);
        if (!got) { rc = 8; break; }
        DWORD wr = 0;
        if (!WriteFile(h, g_buf, got, &wr, NULL) || wr != got) { rc = 9; break; }
        off += got;
    }
    DWORD ms = GetTickCount() - t0;

    CloseHandle(h);
    DWORD t_close = GetTickCount();
    p_dtor(obj);
    t_close = GetTickCount() - t_close;
    HeapFree(GetProcessHeap(), 0, obj);

    if (rc) { fwprintf(stderr, L"FAIL\t%d\trc=%d\n", job_id, rc); return rc; }
    fwprintf(stderr, L"OK\t%d\t%llu\t%lu\t%lu\t%lu\t%lu\n", job_id, off,
             t_open, ms, t_close, GetTickCount() - g_start);
    return 0;
}

static int resolve_exports(HMODULE mod)
{
    p_ctor    = (fn_ctor)   GetProcAddress(mod, "??0EncAndDesMediaFile@@QAE@XZ");
    p_dtor    = (fn_dtor)   GetProcAddress(mod, "??1EncAndDesMediaFile@@QAE@XZ");
    p_open    = (fn_open)   GetProcAddress(mod, "?Open@EncAndDesMediaFile@@QAE_NPB_W_N1@Z");
    p_getsize = (fn_getsize)GetProcAddress(mod, "?GetSize@EncAndDesMediaFile@@QAEKXZ");
    p_read    = (fn_read)   GetProcAddress(mod, "?Read@EncAndDesMediaFile@@QAEKPAEK_J@Z");
    p_setekey = (fn_setekey)GetProcAddress(mod, "?SetEkey@EncAndDesMediaFile@@QAE_NPBDH@Z");
    return p_ctor && p_dtor && p_open && p_getsize && p_read;
}

// ------------------------------------------------------------------ 离线批量

static int run_list(const wchar_t* listfile)
{
    FILE* f = _wfopen(listfile, L"rb");
    if (!f) { fwprintf(stderr, L"cannot open job list %s\n", listfile); return 3; }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* raw = (char*)malloc(n + 1);
    if (!raw) { fclose(f); return 3; }
    fread(raw, 1, n, f);
    raw[n] = 0;
    fclose(f);

    int utf8 = MultiByteToWideChar(CP_UTF8, 0, raw, n, NULL, 0);
    wchar_t* txt = (wchar_t*)malloc((utf8 + 1) * sizeof(wchar_t));
    MultiByteToWideChar(CP_UTF8, 0, raw, n, txt, utf8);
    txt[utf8] = 0;
    free(raw);

    int failed = 0, total_jobs = 0;
    wchar_t* p = txt;
    while (*p) {
        wchar_t* eol = p;
        while (*eol && *eol != L'\n' && *eol != L'\r') eol++;
        wchar_t save = *eol;
        *eol = 0;
        if (*p) {
            // split on tabs: in \t out \t ekey
            wchar_t* t1 = wcschr(p, L'\t');
            if (t1) {
                *t1 = 0;
                wchar_t* t2 = wcschr(t1 + 1, L'\t');
                wchar_t* ekey = NULL;
                if (t2) { *t2 = 0; ekey = t2 + 1; }
                int ekey_len = 0;
                char ekey_utf8[1024] = { 0 };
                if (ekey && *ekey) {
                    ekey_len = WideCharToMultiByte(CP_UTF8, 0, ekey, -1, ekey_utf8,
                                                   sizeof(ekey_utf8), NULL, NULL) - 1;
                    if (ekey_len < 0) ekey_len = 0;
                }
                const int job_id = total_jobs;
                total_jobs++;
                if (decrypt_one(p, t1 + 1, ekey_len ? ekey_utf8 : NULL, ekey_len,
                                job_id) != 0)
                    failed++;
            }
        }
        *eol = save;
        p = (*eol) ? eol + 1 : eol;
    }
    free(txt);
    fwprintf(stderr, L"DONE\t%d\t%d\n", total_jobs, failed);
    return failed ? 1 : 0;
}

// ------------------------------------------------------------------ 客户端协同模式

typedef struct {
    DWORD pid;
    int found;
} WindowSearch;

static BOOL CALLBACK window_search_cb(HWND hwnd, LPARAM lp)
{
    WindowSearch* ws = (WindowSearch*)lp;
    DWORD pid = 0;
    GetWindowThreadProcessId(hwnd, &pid);
    if (pid == ws->pid && IsWindowVisible(hwnd)) {
        ws->found = 1;
        return FALSE;
    }
    return TRUE;
}

static int pid_has_window(DWORD pid)
{
    WindowSearch ws = { pid, 0 };
    EnumWindows(window_search_cb, (LPARAM)&ws);
    return ws.found;
}

static DWORD find_qqmusic_pid(void)
{
    DWORD first = 0;
    HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
    if (snap == INVALID_HANDLE_VALUE) return 0;
    PROCESSENTRY32W pe;
    ZeroMemory(&pe, sizeof(pe));
    pe.dwSize = sizeof(pe);
    if (Process32FirstW(snap, &pe)) {
        do {
            if (_wcsicmp(pe.szExeFile, L"QQMusic.exe") == 0) {
                if (pid_has_window(pe.th32ProcessID)) {
                    first = pe.th32ProcessID;
                    break;
                }
                if (!first) first = pe.th32ProcessID;
            }
        } while (Process32NextW(snap, &pe));
    }
    CloseHandle(snap);
    return first;
}

static void join_path(wchar_t* out, size_t cap, const wchar_t* dir, const wchar_t* name)
{
    _snwprintf(out, cap, L"%s\\%s", dir, name);
    out[cap - 1] = 0;
}

static int file_exists(const wchar_t* path)
{
    return GetFileAttributesW(path) != INVALID_FILE_ATTRIBUTES;
}

// 找到最后一个路径分隔符（同时兼容 Qt 传来的 '/' 和 Windows 的 '\'）
static wchar_t* last_separator(wchar_t* path)
{
    wchar_t* last = NULL;
    for (wchar_t* p = path; *p; ++p) {
        if (*p == L'\\' || *p == L'/') last = p;
    }
    return last;
}

static void write_host_pid(const wchar_t* dir)
{
    wchar_t path[MAX_PATH];
    join_path(path, MAX_PATH, dir, L"host.pid");
    HANDLE h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ, NULL,
                           CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    char buf[32];
    int n = snprintf(buf, sizeof(buf), "%lu\n", GetCurrentProcessId());
    DWORD written = 0;
    WriteFile(h, buf, (DWORD)n, &written, NULL);
    CloseHandle(h);
}

static void cleanup_bridge_dir(const wchar_t* dir)
{
    static const wchar_t* names[] = {
        L"jobs.txt", L"host.pid", L"ready.txt", L"done.txt", L"results.txt",
        L"omc_client.dll"
    };
    for (int attempt = 0; attempt < 25; ++attempt) {
        for (int i = 0; i < (int)(sizeof(names) / sizeof(names[0])); ++i) {
            wchar_t path[MAX_PATH];
            join_path(path, MAX_PATH, dir, names[i]);
            DeleteFileW(path);
        }
        if (RemoveDirectoryW(dir)) break;
        Sleep(100);
    }
}

static void print_fatal(const char* code)
{
    printf("FATAL\t%s\n", code);
    fflush(stdout);
}

// 把 results.txt 里新追加的内容立即回显给主程序，让进度条能逐文件更新。
static void stream_new_results(const wchar_t* resPath, DWORD* offset)
{
    FILE* rf = _wfopen(resPath, L"rb");
    if (!rf) return;
    if (fseek(rf, (long)*offset, SEEK_SET) != 0) {
        fclose(rf);
        return;
    }
    char buf[2048];
    size_t got;
    int wrote = 0;
    while ((got = fread(buf, 1, sizeof(buf), rf)) > 0) {
        fwrite(buf, 1, got, stdout);
        *offset += (DWORD)got;
        wrote = 1;
    }
    fclose(rf);
    if (wrote) fflush(stdout);
}

static int run_client(const wchar_t* listfile)
{
    wchar_t exePath[MAX_PATH] = { 0 };
    GetModuleFileNameW(NULL, exePath, MAX_PATH);
    wchar_t exeDir[MAX_PATH];
    wcscpy_s(exeDir, MAX_PATH, exePath);
    wchar_t* slash = last_separator(exeDir);
    if (slash) *slash = 0;
    wchar_t clientDll[MAX_PATH];
    join_path(clientDll, MAX_PATH, exeDir, L"omc_client.dll");
    if (!file_exists(clientDll)) {
        print_fatal("MISSING_CLIENT_MODULE");
        return 3;
    }

    DWORD pid = find_qqmusic_pid();
    if (pid == 0) {
        print_fatal("NO_QQMUSIC");
        return 3;
    }

    HANDLE proc = OpenProcess(PROCESS_CREATE_THREAD | PROCESS_QUERY_INFORMATION |
                                  PROCESS_VM_OPERATION | PROCESS_VM_WRITE |
                                  PROCESS_VM_READ | SYNCHRONIZE,
                              FALSE, pid);
    if (!proc) {
        DWORD err = GetLastError();
        print_fatal(err == ERROR_ACCESS_DENIED ? "ACCESS_DENIED" : "OPEN_PROCESS_FAILED");
        return 3;
    }

    BOOL wow = FALSE;
    if (IsWow64Process(proc, &wow) && !wow) {
        CloseHandle(proc);
        print_fatal("NOT_32BIT");
        return 3;
    }

    // 桥接目录：放在任务列表旁边的 _client_bridge
    wchar_t listDir[MAX_PATH];
    wcscpy_s(listDir, MAX_PATH, listfile);
    slash = last_separator(listDir);
    if (slash) *slash = 0;
    wchar_t runDir[MAX_PATH];
    join_path(runDir, MAX_PATH, listDir, L"_client_bridge");
    cleanup_bridge_dir(runDir);
    if (!CreateDirectoryW(runDir, NULL)) {
        if (GetLastError() != ERROR_ALREADY_EXISTS) {
            CloseHandle(proc);
            print_fatal("PREPARE_DIR");
            return 3;
        }
    }

    wchar_t jobsPath[MAX_PATH], dllPath[MAX_PATH], resPath[MAX_PATH], donePath[MAX_PATH], readyPath[MAX_PATH];
    join_path(jobsPath, MAX_PATH, runDir, L"jobs.txt");
    join_path(dllPath, MAX_PATH, runDir, L"omc_client.dll");
    join_path(resPath, MAX_PATH, runDir, L"results.txt");
    join_path(donePath, MAX_PATH, runDir, L"done.txt");
    join_path(readyPath, MAX_PATH, runDir, L"ready.txt");

    if (!CopyFileW(listfile, jobsPath, FALSE)) {
        CloseHandle(proc);
        cleanup_bridge_dir(runDir);
        print_fatal("PREPARE_JOBS");
        return 3;
    }
    if (!CopyFileW(clientDll, dllPath, FALSE)) {
        CloseHandle(proc);
        cleanup_bridge_dir(runDir);
        print_fatal("PREPARE_COPY_DLL");
        return 3;
    }
    write_host_pid(runDir);

    // 注入：32 位宿主进程里的 LoadLibraryW 地址与目标进程一致
    wchar_t dllFull[MAX_PATH * 2];
    GetFullPathNameW(dllPath, MAX_PATH * 2, dllFull, NULL);
    SIZE_T bytes = (wcslen(dllFull) + 1) * sizeof(wchar_t);
    LPVOID remote = VirtualAllocEx(proc, NULL, bytes, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE);
    if (!remote) {
        CloseHandle(proc);
        cleanup_bridge_dir(runDir);
        print_fatal("INJECT_FAILED");
        return 3;
    }
    SIZE_T written = 0;
    WriteProcessMemory(proc, remote, dllFull, bytes, &written);
    HMODULE k32 = GetModuleHandleW(L"kernel32.dll");
    LPTHREAD_START_ROUTINE loadLib =
        (LPTHREAD_START_ROUTINE)GetProcAddress(k32, "LoadLibraryW");
    DWORD tid = 0;
    HANDLE th = CreateRemoteThread(proc, NULL, 0, loadLib, remote, 0, &tid);
    if (!th) {
        VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
        CloseHandle(proc);
        cleanup_bridge_dir(runDir);
        print_fatal("INJECT_FAILED");
        return 3;
    }
    WaitForSingleObject(th, 10000);
    DWORD exitCode = 0;
    GetExitCodeThread(th, &exitCode);
    CloseHandle(th);
    VirtualFreeEx(proc, remote, 0, MEM_RELEASE);
    if (exitCode == 0) {
        CloseHandle(proc);
        cleanup_bridge_dir(runDir);
        print_fatal("INJECT_FAILED");
        return 3;
    }

    // 等待客户端模块完成；同时检测超时 / 宿主结束 / 客户端退出
    ULONGLONG started = GetTickCount64();
    ULONGLONG lastActive = started;
    DWORD lastAttrSizeLow = 0, lastAttrSizeHigh = 0;
    DWORD streamedBytes = 0;
    int sawReady = 0;
    int fatal = 0;
    for (;;) {
        if (file_exists(donePath)) break;
        if (WaitForSingleObject(proc, 0) == WAIT_OBJECT_0) {
            print_fatal("CLIENT_EXITED");
            fatal = 1;
            break;
        }
        WIN32_FILE_ATTRIBUTE_DATA fad;
        if (GetFileAttributesExW(resPath, GetFileExInfoStandard, &fad)) {
            if (fad.nFileSizeLow != lastAttrSizeLow || fad.nFileSizeHigh != lastAttrSizeHigh) {
                lastAttrSizeLow = fad.nFileSizeLow;
                lastAttrSizeHigh = fad.nFileSizeHigh;
                lastActive = GetTickCount64();
                // 立即回显新增的结果行（OK / FAIL / FATAL / DONE）
                stream_new_results(resPath, &streamedBytes);
            }
        }
        ULONGLONG now = GetTickCount64();
        if (!sawReady) {
            if (file_exists(readyPath)) {
                sawReady = 1;
                lastActive = now;
            } else if (now - started > CLIENT_READY_TIMEOUT_MS) {
                print_fatal("MODULE_TIMEOUT");
                fatal = 1;
                break;
            }
        } else if (now - lastActive > CLIENT_IDLE_TIMEOUT_MS) {
            print_fatal("CLIENT_TIMEOUT");
            fatal = 1;
            break;
        }
        Sleep(50);
    }

    if (!fatal) {
        // 等 DLL 刷盘，再把剩余没回显的行输出完
        Sleep(100);
        if (!file_exists(resPath)) {
            print_fatal("NO_RESULTS");
            fatal = 1;
        } else {
            stream_new_results(resPath, &streamedBytes);
        }
    }

    CloseHandle(proc);
    cleanup_bridge_dir(runDir);
    return fatal ? 4 : 0;
}

int wmain(int argc, wchar_t** argv)
{
    g_start = GetTickCount();

    if (argc >= 3 && wcscmp(argv[1], L"--client") == 0) {
        const wchar_t* list = argv[2];
        if (list[0] == L'@') list++;
        int rc = run_client(list);
        fflush(stdout);
        TerminateProcess(GetCurrentProcess(), (UINT)rc);
        return rc;
    }

    HMODULE mod = LoadLibraryW(L"QQMusicCommon.dll");
    if (!mod) { fwprintf(stderr, L"LoadLibrary failed: %lu\n", GetLastError()); return 3; }

    if (!resolve_exports(mod)) {
        fwprintf(stderr, L"missing exports\n");
        return 4;
    }

    g_buf = (unsigned char*)VirtualAlloc(NULL, CHUNK, MEM_COMMIT, PAGE_READWRITE);
    if (!g_buf) return 3;

    int rc;
    if (argc >= 2 && argv[1][0] == L'@') {
        rc = run_list(argv[1] + 1);
    } else if (argc >= 3) {
        int ekey_len = 0;
        char ekey[1024] = { 0 };
        if (argc >= 4) {
            ekey_len = WideCharToMultiByte(CP_UTF8, 0, argv[3], -1, ekey, sizeof(ekey), NULL, NULL) - 1;
            if (ekey_len < 0) ekey_len = 0;
        }
        rc = decrypt_one(argv[1], argv[2], ekey_len ? ekey : NULL, ekey_len, 0);
    } else {
        fwprintf(stderr, L"usage: OpenQQmusic <in> <out> [ekey]\n       OpenQQmusic @jobs.txt\n       OpenQQmusic --client @jobs.txt\n");
        rc = 2;
    }

    VirtualFree(g_buf, 0, MEM_RELEASE);
    fflush(stderr);
    // skip DLL_PROCESS_DETACH: QQMusicCommon's static teardown costs seconds
    TerminateProcess(GetCurrentProcess(), (UINT)rc);
    return rc;
}