// omc_client.dll - 32 位进程内解密桥接模块（Zero Open Music 客户端协同模式）
//
// 由 OpenQQmusic.exe --client 注入到正在运行的 QQMusic.exe（32 位）中，
// 在客户端进程内调用 QQMusicCommon.dll 的 EncAndDesMediaFile：
//   - 复用客户端已加载的模块与初始化状态（含客户端会话中的密钥表）；
//   - 与离线宿主 OpenQQmusic.exe 使用同一套导出函数与调用方式。
//
// 运行目录协议（模块所在目录，由宿主创建）：
//   jobs.txt    输入任务列表，UTF-8，每行 "src<TAB>dst<TAB>ekey"（ekey 可为空）
//   host.pid    宿主进程号，宿主被结束（用户取消）后本模块在下一个文件前停止
//   ready.txt   模块已加载并准备好
//   results.txt 逐行输出：OK/FAIL/DONE（格式与 OpenQQmusic.exe 离线模式一致）
//   done.txt    全部任务结束

#include <windows.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>

typedef void*          (__thiscall *fn_ctor)(void* self);
typedef void           (__thiscall *fn_dtor)(void* self);
typedef unsigned char  (__thiscall *fn_open)(void* self, const wchar_t* path, int a, int b);
typedef unsigned       (__thiscall *fn_getsize)(void* self);
typedef unsigned       (__thiscall *fn_read)(void* self, unsigned char* buf, unsigned len, __int64 off);
typedef unsigned char  (__thiscall *fn_setekey)(void* self, const char* key, int len);

#define CHUNK (2u * 1024 * 1024)

static HMODULE g_self;
static HANDLE  g_results;
static HANDLE  g_host;
static fn_ctor    p_ctor;
static fn_dtor    p_dtor;
static fn_open    p_open;
static fn_getsize p_getsize;
static fn_read    p_read;
static fn_setekey p_setekey;
static unsigned char* g_buf;
static DWORD g_start;

static void emit(const char* fmt, ...)
{
    if (!g_results || g_results == INVALID_HANDLE_VALUE) return;
    char line[512];
    va_list ap;
    va_start(ap, fmt);
    int n = vsnprintf(line, sizeof(line), fmt, ap);
    va_end(ap);
    if (n <= 0) return;
    if (n > (int)sizeof(line)) n = (int)sizeof(line);
    DWORD written = 0;
    WriteFile(g_results, line, (DWORD)n, &written, NULL);
}

static void join_path(wchar_t* out, size_t cap, const wchar_t* dir, const wchar_t* name)
{
    _snwprintf(out, cap, L"%s\\%s", dir, name);
    out[cap - 1] = 0;
}

static void module_dir(wchar_t* dir, size_t cap)
{
    wchar_t path[MAX_PATH] = { 0 };
    GetModuleFileNameW(g_self, path, MAX_PATH);
    wcscpy_s(dir, cap, path);
    wchar_t* slash = wcsrchr(dir, L'\\');
    if (slash) *slash = 0;
}

static void write_marker(const wchar_t* dir, const wchar_t* name, const char* text)
{
    wchar_t path[MAX_PATH];
    join_path(path, MAX_PATH, dir, name);
    HANDLE h = CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    DWORD written = 0;
    WriteFile(h, text, (DWORD)strlen(text), &written, NULL);
    CloseHandle(h);
}

static int host_alive(void)
{
    if (!g_host) return 1;
    return WaitForSingleObject(g_host, 0) == WAIT_TIMEOUT;
}

static void read_host_pid(const wchar_t* dir)
{
    wchar_t path[MAX_PATH];
    join_path(path, MAX_PATH, dir, L"host.pid");
    HANDLE h = CreateFileW(path, GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                           NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) return;
    char buf[32] = { 0 };
    DWORD got = 0;
    ReadFile(h, buf, sizeof(buf) - 1, &got, NULL);
    CloseHandle(h);
    DWORD pid = (DWORD)strtoul(buf, NULL, 10);
    if (pid != 0) {
        g_host = OpenProcess(SYNCHRONIZE, FALSE, pid);
    }
}

// 返回值 0 表示成功；失败时已输出 FAIL 行。
static int decrypt_one(const wchar_t* in, const wchar_t* out, const char* ekey,
                       int ekey_len, int job_id)
{
    void* obj = HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, 0x28);
    if (!obj) {
        emit("FAIL\t%d\tmemory\n", job_id);
        return 20;
    }
    p_ctor(obj);

    DWORD t_open = GetTickCount();
    if (!p_open(obj, in, 1, 0)) {
        emit("FAIL\t%d\topen\n", job_id);
        p_dtor(obj);
        HeapFree(GetProcessHeap(), 0, obj);
        return 5;
    }
    t_open = GetTickCount() - t_open;

    unsigned total = p_getsize(obj);
    if (!total) {
        emit("FAIL\t%d\tempty\n", job_id);
        p_dtor(obj);
        HeapFree(GetProcessHeap(), 0, obj);
        return 6;
    }

    if (ekey && ekey_len > 0 && p_setekey)
        p_setekey(obj, ekey, ekey_len);

    HANDLE h = CreateFileW(out, GENERIC_WRITE, 0, NULL, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, NULL);
    if (h == INVALID_HANDLE_VALUE) {
        emit("FAIL\t%d\tcreate:%lu\n", job_id, GetLastError());
        p_dtor(obj);
        HeapFree(GetProcessHeap(), 0, obj);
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

    if (rc) {
        emit("FAIL\t%d\trc=%d\n", job_id, rc);
        return rc;
    }
    emit("OK\t%d\t%llu\t%lu\t%lu\t%lu\t%lu\n", job_id, off,
         t_open, ms, t_close, GetTickCount() - g_start);
    return 0;
}

static int run_list(const wchar_t* dir)
{
    wchar_t path[MAX_PATH];
    join_path(path, MAX_PATH, dir, L"jobs.txt");
    FILE* f = _wfopen(path, L"rb");
    if (!f) {
        emit("FATAL\tNO_JOB_LIST\n");
        return 3;
    }
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    char* raw = (char*)malloc((size_t)n + 1);
    if (!raw) { fclose(f); return 3; }
    size_t got = fread(raw, 1, (size_t)n, f);
    raw[got] = 0;
    fclose(f);

    int wlen = MultiByteToWideChar(CP_UTF8, 0, raw, (int)got, NULL, 0);
    wchar_t* txt = (wchar_t*)malloc((size_t)(wlen + 1) * sizeof(wchar_t));
    if (!txt) { free(raw); return 3; }
    MultiByteToWideChar(CP_UTF8, 0, raw, (int)got, txt, wlen);
    txt[wlen] = 0;
    free(raw);

    int failed = 0, total_jobs = 0;
    wchar_t* p = txt;
    while (*p) {
        wchar_t* eol = p;
        while (*eol && *eol != L'\n' && *eol != L'\r') eol++;
        wchar_t save = *eol;
        *eol = 0;
        if (*p) {
            if (!host_alive()) {
                emit("CANCELLED\t0\t0\n");
                free(txt);
                return 0;
            }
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
    emit("DONE\t%d\t%d\n", total_jobs, failed);
    return failed ? 1 : 0;
}

static DWORD WINAPI worker(LPVOID param)
{
    (void)param;
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);

    wchar_t dir[MAX_PATH] = { 0 };
    module_dir(dir, MAX_PATH);

    // 打开结果文件（先于 ready）
    wchar_t resPath[MAX_PATH];
    join_path(resPath, MAX_PATH, dir, L"results.txt");
    g_results = CreateFileW(resPath, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                            NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (g_results == INVALID_HANDLE_VALUE) {
        write_marker(dir, L"done.txt", "1\n");
        FreeLibraryAndExitThread(g_self, 0);
        return 0;
    }

    read_host_pid(dir);
    write_marker(dir, L"ready.txt", "1\n");

    HMODULE mod = GetModuleHandleW(L"QQMusicCommon.dll");
    if (!mod) mod = LoadLibraryW(L"QQMusicCommon.dll");
    if (!mod) {
        emit("FATAL\tNO_DECODER_DLL\n");
        CloseHandle(g_results);
        write_marker(dir, L"done.txt", "1\n");
        Sleep(20);
        FreeLibraryAndExitThread(g_self, 0);
        return 0;
    }

    p_ctor    = (fn_ctor)   GetProcAddress(mod, "??0EncAndDesMediaFile@@QAE@XZ");
    p_dtor    = (fn_dtor)   GetProcAddress(mod, "??1EncAndDesMediaFile@@QAE@XZ");
    p_open    = (fn_open)   GetProcAddress(mod, "?Open@EncAndDesMediaFile@@QAE_NPB_W_N1@Z");
    p_getsize = (fn_getsize)GetProcAddress(mod, "?GetSize@EncAndDesMediaFile@@QAEKXZ");
    p_read    = (fn_read)   GetProcAddress(mod, "?Read@EncAndDesMediaFile@@QAEKPAEK_J@Z");
    p_setekey = (fn_setekey)GetProcAddress(mod, "?SetEkey@EncAndDesMediaFile@@QAE_NPBDH@Z");
    if (!p_ctor || !p_dtor || !p_open || !p_getsize || !p_read) {
        emit("FATAL\tEXPORT_MISMATCH\n");
        CloseHandle(g_results);
        write_marker(dir, L"done.txt", "1\n");
        Sleep(20);
        FreeLibraryAndExitThread(g_self, 0);
        return 0;
    }

    g_buf = (unsigned char*)VirtualAlloc(NULL, CHUNK, MEM_COMMIT, PAGE_READWRITE);
    if (!g_buf) {
        emit("FATAL\tOUT_OF_MEMORY\n");
        CloseHandle(g_results);
        write_marker(dir, L"done.txt", "1\n");
        Sleep(20);
        FreeLibraryAndExitThread(g_self, 0);
        return 0;
    }
    g_start = GetTickCount();
    run_list(dir);

    if (g_buf) VirtualFree(g_buf, 0, MEM_RELEASE);
    if (g_host) CloseHandle(g_host);
    if (g_results && g_results != INVALID_HANDLE_VALUE) CloseHandle(g_results);
    g_results = NULL;
    write_marker(dir, L"done.txt", "1\n");
    Sleep(20);
    FreeLibraryAndExitThread(g_self, 0);
    return 0;
}

BOOL WINAPI DllMain(HINSTANCE hinst, DWORD reason, LPVOID reserved)
{
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        g_self = hinst;
        DisableThreadLibraryCalls(hinst);
        HANDLE th = CreateThread(NULL, 0, worker, NULL, 0, NULL);
        if (th) CloseHandle(th);
    }
    return TRUE;
}