#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <stdint.h>
#include "ftr_unicode_slots.h"

static HMODULE system_version;
static HMODULE self_module;
static volatile LONG crash_logged;
__attribute__((used)) static volatile uintptr_t draw_return, measure_return;

/* Marked UTF-8 is opt-in. The return value packs the extra bytes consumed
   in the upper half and the BMP code point in the lower half. */
__attribute__((noinline, used))
unsigned __cdecl decode_glyph(const unsigned char *p, unsigned remaining) {
    unsigned a, b, c, cp;
    if (p[0] != 0x81 || remaining < 4) return p[0];
    a = p[1]; b = p[2]; c = p[3];
    if (a < 0xe0 || a > 0xef || (b & 0xc0) != 0x80 || (c & 0xc0) != 0x80) return p[0];
    cp = ((a & 15) << 12) | ((b & 63) << 6) | (c & 63);
    if (cp < 0x800 || (cp >= 0xd800 && cp <= 0xdfff)) return p[0];
    for (unsigned i = 0; i < sizeof(test_codepoints) / sizeof(test_codepoints[0]); ++i)
        if (cp == test_codepoints[i]) return (3u << 16) | (0x400u + i);
    return p[0];
}

__attribute__((naked, used)) static void draw_hook(void) {
    __asm__(
        "movl 12(%ebp), %eax\n movzbl (%eax,%edi), %esi\n"
        "cmpl $129, %esi\n je 1f\n jmp *_draw_return\n 1:\n"
        "pushl %ecx\n pushl %edx\n"
        "movl 16(%ebp), %ecx\n subl %edi, %ecx\n pushl %ecx\n"
        "movl 12(%ebp), %eax\n addl %edi, %eax\n pushl %eax\n"
        "call _decode_glyph\n addl $8, %esp\n movl %eax, %esi\n"
        "shrl $16, %eax\n addl %eax, %edi\n andl $65535, %esi\n"
        "popl %edx\n popl %ecx\n movl 12(%ebp), %eax\n jmp *_draw_return\n");
}

__attribute__((naked, used)) static void measure_hook(void) {
    __asm__(
        "movl 12(%ebp), %eax\n movzbl (%eax,%esi), %eax\n"
        "cmpl $129, %eax\n je 1f\n jmp *_measure_return\n 1:\n"
        "pushl %ecx\n pushl %edx\n"
        "movl 16(%ebp), %ecx\n subl %esi, %ecx\n pushl %ecx\n"
        "movl 12(%ebp), %eax\n addl %esi, %eax\n pushl %eax\n"
        "call _decode_glyph\n addl $8, %esp\n movl %eax, %ecx\n"
        "shrl $16, %ecx\n addl %ecx, %esi\n andl $65535, %eax\n"
        "popl %edx\n popl %ecx\n jmp *_measure_return\n");
}

static void status(const char *line) {
    HANDLE file = CreateFileW(L"ftr-unicode.log", FILE_APPEND_DATA, FILE_SHARE_READ,
                              NULL, OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written;
        WriteFile(file, line, lstrlenA(line), &written, NULL);
        CloseHandle(file);
    }
}

static void hex8(char *out, DWORD value) {
    for (unsigned i = 0; i < 8; ++i) out[i] = "0123456789ABCDEF"[(value >> (28 - 4 * i)) & 15];
}

static LONG CALLBACK observe_exception(EXCEPTION_POINTERS *info) {
    DWORD code = info->ExceptionRecord->ExceptionCode;
    if (code != EXCEPTION_ACCESS_VIOLATION && code != EXCEPTION_ILLEGAL_INSTRUCTION &&
        code != EXCEPTION_IN_PAGE_ERROR) return EXCEPTION_CONTINUE_SEARCH;
    if (InterlockedExchange(&crash_logged, 1)) return EXCEPTION_CONTINUE_SEARCH;
    char line[80];
    lstrcpyA(line, "Exception 00000000 at 00000000 (game base 00000000, DLL base 00000000).\r\n");
    hex8(line + 10, code);
    hex8(line + 22, (DWORD)(uintptr_t)info->ExceptionRecord->ExceptionAddress);
    hex8(line + 42, (DWORD)(uintptr_t)GetModuleHandleW(NULL));
    hex8(line + 61, (DWORD)(uintptr_t)self_module);
    status(line);
    return EXCEPTION_CONTINUE_SEARCH;
}

static unsigned test_mode(void) {
    HANDLE file = CreateFileW(L"ftr-unicode-mode.txt", GENERIC_READ, FILE_SHARE_READ,
                              NULL, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, NULL);
    if (file == INVALID_HANDLE_VALUE) return 0;
    char mode = 0;
    DWORD count = 0;
    ReadFile(file, &mode, 1, &count, NULL);
    CloseHandle(file);
    return (count == 1 && (mode == '1' || mode == '2')) ? (unsigned)(mode - '0') : 0;
}

static int same(const unsigned char *a, const unsigned char *b) {
    for (int i = 0; i < 7; ++i) if (a[i] != b[i]) return 0;
    return 1;
}

static void redirect(unsigned char *p, void (*destination)(void)) {
    uint32_t displacement = (uint32_t)((uintptr_t)destination - ((uintptr_t)p + 5));
    p[0] = 0xe9;
    for (unsigned i = 0; i < 4; ++i) p[1 + i] = (unsigned char)(displacement >> (8 * i));
    p[5] = p[6] = 0x90;
    FlushInstructionCache(GetCurrentProcess(), p, 7);
}

static void enable(unsigned mode) {
    unsigned char *base = (unsigned char *)GetModuleHandleW(NULL);
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    IMAGE_NT_HEADERS32 *pe = (IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        pe->FileHeader.TimeDateStamp != 0x59827c66 || pe->OptionalHeader.SizeOfImage != 0x7c7000) {
        status("Unsupported executable; Unicode hook not installed.\r\n");
        return;
    }
    unsigned char *draw = base + 0x29f470, *measure = base + 0x29faf0;
    const unsigned char draw_bytes[7] = {0x8b,0x45,0x0c,0x0f,0xb6,0x34,0x07};
    const unsigned char measure_bytes[7] = {0x8b,0x45,0x0c,0x0f,0xb6,0x04,0x06};
    if (!same(draw, draw_bytes) || !same(measure, measure_bytes)) {
        status("Unexpected instructions; Unicode hook not installed.\r\n");
        return;
    }
    DWORD old, ignored;
    if (!VirtualProtect(draw, (SIZE_T)(measure - draw) + 7, PAGE_EXECUTE_READWRITE, &old)) {
        status("Could not enable Unicode hook.\r\n");
        return;
    }
    draw_return = (uintptr_t)draw + 7;
    measure_return = (uintptr_t)measure + 7;
    redirect(draw, draw_hook);
    if (mode == 2) redirect(measure, measure_hook);
    VirtualProtect(draw, (SIZE_T)(measure - draw) + 7, old, &ignored);
    status(mode == 2 ? "Mode 2: draw and measurement hooks installed.\r\n"
                     : "Mode 1: draw hook installed.\r\n");
}


#ifdef FTR_FIRST_RUN
/* Defer child-process creation until the executable entry point, outside
   the Windows loader lock. The supported build starts with a five-byte CALL. */
__attribute__((used)) static uintptr_t entry_address;
static const unsigned char entry_bytes[5] = {0xe8,0xc6,0x06,0x00,0x00};

__attribute__((noinline, used)) static void first_run(void) {
    DWORD old, ignored;
    unsigned char *entry = (unsigned char *)entry_address;
    if (!VirtualProtect(entry, 5, PAGE_EXECUTE_READWRITE, &old))
        ExitProcess(1);
    for (unsigned i = 0; i < 5; ++i) entry[i] = entry_bytes[i];
    FlushInstructionCache(GetCurrentProcess(), entry, 5);
    VirtualProtect(entry, 5, old, &ignored);

    WCHAR folder[MAX_PATH];
    if (!GetModuleFileNameW(self_module, folder, MAX_PATH)) return;
    WCHAR *end = folder + lstrlenW(folder);
    while (end > folder && end[-1] != L'\\') --end;
    if (end == folder) return;
    end[-1] = 0;
    WCHAR marker[MAX_PATH + 40], helper[MAX_PATH + 40], command[MAX_PATH * 2 + 48];
    wsprintfW(marker, L"%s\\ftr-ja-generated-v2", folder);
    wsprintfW(helper, L"%s\\ftr-ja-setup\\ftr-ja-setup.exe", folder);
    if (GetFileAttributesW(marker) != INVALID_FILE_ATTRIBUTES) {
        enable(2);
        return;
    }
    wsprintfW(command, L"\"%s\" \"%s\"", helper, folder);
    STARTUPINFOW start = { sizeof(start) };
    PROCESS_INFORMATION child;
    DWORD result = 1;
    if (CreateProcessW(helper, command, NULL, NULL, FALSE, CREATE_NO_WINDOW,
                       NULL, folder, &start, &child)) {
        CloseHandle(child.hThread);
        if (WaitForSingleObject(child.hProcess, INFINITE) == WAIT_OBJECT_0)
            GetExitCodeProcess(child.hProcess, &result);
        CloseHandle(child.hProcess);
    }
    if (result == 0 && GetFileAttributesW(marker) != INVALID_FILE_ATTRIBUTES) {
        status("First-run generation completed.\r\n");
        enable(2);
    } else {
        status("First-run generation failed. See ftr-ja-setup-error.log.\r\n");
        MessageBoxW(NULL, L"Japanese patch setup failed. See ftr-ja-setup-error.log.",
                    L"Full Throttle Remastered", MB_OK | MB_ICONERROR);
        ExitProcess(1);
    }
}

__attribute__((naked, used)) static void entry_hook(void) {
    __asm__("pushfl\n pushal\n call _first_run\n popal\n popfl\n jmp *_entry_address\n");
}

static void defer_first_run(void) {
    unsigned char *base = (unsigned char *)GetModuleHandleW(NULL);
    IMAGE_DOS_HEADER *dos = (IMAGE_DOS_HEADER *)base;
    if (!base || dos->e_magic != IMAGE_DOS_SIGNATURE) return;
    IMAGE_NT_HEADERS32 *pe = (IMAGE_NT_HEADERS32 *)(base + dos->e_lfanew);
    if (pe->Signature != IMAGE_NT_SIGNATURE || pe->FileHeader.Machine != IMAGE_FILE_MACHINE_I386 ||
        pe->FileHeader.TimeDateStamp != 0x59827c66 || pe->OptionalHeader.SizeOfImage != 0x7c7000 ||
        pe->OptionalHeader.AddressOfEntryPoint != 0x3c4656) return;
    unsigned char *entry = base + pe->OptionalHeader.AddressOfEntryPoint;
    for (unsigned i = 0; i < 5; ++i)
        if (entry[i] != entry_bytes[i]) return;
    DWORD old, ignored;
    if (!VirtualProtect(entry, 5, PAGE_EXECUTE_READWRITE, &old)) return;
    entry_address = (uintptr_t)entry;
    uint32_t delta = (uint32_t)((uintptr_t)entry_hook - ((uintptr_t)entry + 5));
    entry[0] = 0xe9;
    for (unsigned i = 0; i < 4; ++i) entry[i+1] = (unsigned char)(delta >> (8*i));
    FlushInstructionCache(GetCurrentProcess(), entry, 5);
    VirtualProtect(entry, 5, old, &ignored);
}
#endif

BOOL WINAPI DllMain(HINSTANCE dll, DWORD reason, LPVOID reserved) {
    (void)reserved;
    if (reason == DLL_PROCESS_ATTACH) {
        self_module = dll;
        DeleteFileW(L"ftr-unicode.log");
        DisableThreadLibraryCalls(dll);
        AddVectoredExceptionHandler(0, observe_exception);
#ifdef FTR_FIRST_RUN
        defer_first_run();
#else
        unsigned mode = test_mode();
        if (mode) enable(mode);
        else status("Mode 0: version forwarding only. No game code altered.\r\n");
 #endif
    }
    return TRUE;
}

static FARPROC version_export(const char *name) {
    if (!system_version) {
        WCHAR path[MAX_PATH];
        status("Resolving system version.dll.\r\n");
        UINT n = GetSystemWow64DirectoryW(path, MAX_PATH);
        if (!n) n = GetSystemDirectoryW(path, MAX_PATH);
        if (!n || n >= MAX_PATH - 13) return NULL;
        lstrcpyW(path + n, L"\\version.dll");
        HMODULE target = LoadLibraryExW(path, NULL, LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!target || target == self_module) {
            status("Failed to load the separate system version.dll.\r\n");
            return NULL;
        }
        system_version = target;
        status("Resolved system version.dll.\r\n");
    }
    return system_version ? GetProcAddress(system_version, name) : NULL;
}

DWORD WINAPI proxy_size(LPCSTR name, LPDWORD handle) {
    typedef DWORD (WINAPI *Function)(LPCSTR, LPDWORD);
    Function function = (Function)version_export("GetFileVersionInfoSizeA");
    return function ? function(name, handle) : 0;
}
BOOL WINAPI proxy_info(LPCSTR name, DWORD handle, DWORD size, LPVOID output) {
    typedef BOOL (WINAPI *Function)(LPCSTR, DWORD, DWORD, LPVOID);
    Function function = (Function)version_export("GetFileVersionInfoA");
    return function && function(name, handle, size, output);
}
DWORD WINAPI proxy_install_a(DWORD flags, LPCSTR source, LPCSTR destination,
                            LPCSTR source_dir, LPCSTR destination_dir, LPCSTR current_dir,
                            LPSTR temporary, PUINT length) {
    typedef DWORD (WINAPI *Function)(DWORD, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPCSTR, LPSTR, PUINT);
    Function function = (Function)version_export("VerInstallFileA");
    return function ? function(flags, source, destination, source_dir, destination_dir,
                               current_dir, temporary, length) : VIF_CANNOTREADSRC;
}
DWORD WINAPI proxy_install_w(DWORD flags, LPCWSTR source, LPCWSTR destination,
                            LPCWSTR source_dir, LPCWSTR destination_dir, LPCWSTR current_dir,
                            LPWSTR temporary, PUINT length) {
    typedef DWORD (WINAPI *Function)(DWORD, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPCWSTR, LPWSTR, PUINT);
    Function function = (Function)version_export("VerInstallFileW");
    return function ? function(flags, source, destination, source_dir, destination_dir,
                               current_dir, temporary, length) : VIF_CANNOTREADSRC;
}
