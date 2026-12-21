// SPDX-License-Identifier: GPL-3.0-only
// Native Mud Club radio integration adapted from Project Scorpion
// (therealencryptedstudios, commit 1a88bb61e179addeb843c65eb7fc13829306964b)
// and VODKA-RDNA's larp-loader/callhook.rs (Darner-derived, GPL-3.0).
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdint>
#include <cstring>
#include <array>
#include <limits>

namespace {
constexpr uintptr_t kInitCall = 0x5c0f049;
constexpr uintptr_t kInit = 0x1dff060;
constexpr uintptr_t kLockStation = 0x2460ab0;
constexpr uintptr_t kHideStation = 0x2460af0;
constexpr uintptr_t kManagerGlobal = 0xab5cdf8;
constexpr DWORD kImageSize = 0x0b06d000;
constexpr uint32_t kMudClub = 0xfd094486;
constexpr std::array<uint8_t, 5> kInitBytes{0xe8, 0x12, 0, 0x1f, 0xfc};
constexpr std::array<uint8_t, 10> kLockBytes{0x8b, 0x41, 0x01, 0x41, 0x89, 0xc0, 0x41, 0x83, 0xe0, 0x0c};
constexpr std::array<uint8_t, 10> kHideBytes{0x8b, 0x41, 0x01, 0x41, 0x89, 0xc0, 0x41, 0x83, 0xe0, 0x30};
constexpr std::array<uint8_t, 8> kInitTargetBytes{0x41, 0x57, 0x41, 0x56, 0x56, 0x57, 0x53, 0x48};

using LoadImage = HMODULE (WINAPI *)(LPCWSTR, HANDLE, DWORD);
LoadImage original_load = nullptr;
std::array<void**, 16> import_slots{};
size_t import_count = 0;
uintptr_t game_base = 0;
uintptr_t after_stub = 0;
bool installed = false;

struct Regs {
    uint64_t r11, r10, r9, r8, rdx, rcx, rax, flags, ret;
};
static_assert(sizeof(Regs) == 72);
struct Pending { uintptr_t ret, manager; };
thread_local Pending init_stack[16]{};
thread_local size_t init_depth = 0;

void log(const char* line) {
    HANDLE err = GetStdHandle(STD_ERROR_HANDLE);
    if (err && err != INVALID_HANDLE_VALUE) {
        DWORD written{};
        WriteFile(err, line, static_cast<DWORD>(std::strlen(line)), &written, nullptr);
    }
}

bool accessible(uintptr_t address, size_t length, bool write = false) {
    if (!address || !length || address > UINTPTR_MAX - length) return false;
    MEMORY_BASIC_INFORMATION memory{};
    if (!VirtualQuery(reinterpret_cast<const void*>(address), &memory, sizeof(memory))) return false;
    if (memory.State != MEM_COMMIT || memory.Protect & (PAGE_GUARD | PAGE_NOACCESS)) return false;
    const DWORD protect = memory.Protect & 0xff;
    const bool readable = protect == PAGE_READONLY || protect == PAGE_READWRITE ||
        protect == PAGE_WRITECOPY || protect == PAGE_EXECUTE_READ ||
        protect == PAGE_EXECUTE_READWRITE || protect == PAGE_EXECUTE_WRITECOPY;
    const bool writable = protect == PAGE_READWRITE || protect == PAGE_WRITECOPY ||
        protect == PAGE_EXECUTE_READWRITE || protect == PAGE_EXECUTE_WRITECOPY;
    const auto region_end = reinterpret_cast<uintptr_t>(memory.BaseAddress) + memory.RegionSize;
    return readable && (!write || writable) && address + length <= region_end;
}

template<typename T> T read(uintptr_t address) {
    T value{};
    std::memcpy(&value, reinterpret_cast<const void*>(address), sizeof(value));
    return value;
}
template<typename T> void write(uintptr_t address, T value) {
    std::memcpy(reinterpret_cast<void*>(address), &value, sizeof(value));
}

bool reveal(uintptr_t manager) {
    if (!accessible(game_base + kManagerGlobal, sizeof(uintptr_t)) ||
        read<uintptr_t>(game_base + kManagerGlobal) != manager ||
        !accessible(manager, 0x979, true)) {
        log("[mudclub-rdna] Radio manager identity or memory invalid. Skipped.\n");
        return false;
    }
    const size_t count = read<uint32_t>(manager + 0x840);
    size_t wheel = read<uint32_t>(manager + 0x964);
    const uintptr_t metadata = read<uintptr_t>(manager + 8);
    const size_t metadata_count = read<uint16_t>(manager + 16);
    if (count < 1 || count >= 256 || wheel > count || metadata_count < 1 ||
        metadata_count >= 256 || !accessible(metadata, metadata_count * 24)) {
        log("[mudclub-rdna] Invalid native station table. Skipped.\n");
        return false;
    }
    bool has_metadata = false;
    for (size_t i = 0; i < metadata_count; ++i) {
        if (read<uint32_t>(metadata + i * 24) == kMudClub) has_metadata = true;
    }
    if (!has_metadata) {
        log("[mudclub-rdna] Mud Club wheel metadata unavailable. Skipped.\n");
        return false;
    }
    const auto entries = manager + 0x40;
    for (size_t index = 0; index < count; ++index) {
        const auto station = read<uintptr_t>(entries + index * 8);
        if (!accessible(station, 0x368)) continue;
        const auto asset = read<uintptr_t>(station + 0x360);
        if (!accessible(asset, 12, true) || read<uint32_t>(asset + 8) != kMudClub) continue;

        auto flags = read<uint8_t>(asset + 1);
        if ((flags & 0x0c) == 4) flags &= static_cast<uint8_t>(~0x0c);
        if ((flags & 0x30) == 0x10) flags &= static_cast<uint8_t>(~0x30);
        write(asset + 1, flags);
        if (index >= wheel) {
            std::memmove(reinterpret_cast<void*>(entries + (wheel + 1) * 8),
                         reinterpret_cast<void*>(entries + wheel * 8), (index - wheel) * 8);
            write(entries + wheel * 8, station);
            ++wheel;
        }
        write(manager + 0x964, static_cast<uint32_t>(wheel));
        write(manager + 0x978, uint8_t{1});
        log("[mudclub-rdna] Thrillbilly Mud Club Radio now in native radio wheel.\n");
        return true;
    }
    log("[mudclub-rdna] Native Mud Club station was not loaded.\n");
    return false;
}

void before_init(Regs* regs) {
    if (init_depth == std::size(init_stack)) return;
    init_stack[init_depth++] = {regs->ret, regs->rcx};
    regs->ret = after_stub;
}
void after_init(uint64_t, uintptr_t* ret) {
    // The stub is only installed for an entry that successfully recorded its return.
    const Pending pending = init_stack[--init_depth];
    *ret = pending.ret;
    reveal(pending.manager);
}
void before_lock(Regs* regs) {
    if (static_cast<uint8_t>(regs->rdx) != 0 && accessible(regs->rcx, 12) &&
        read<uint32_t>(regs->rcx + 8) == kMudClub) {
        regs->rdx &= ~uint64_t{0xff};
    }
}

// Machine-code templates follow larp-loader/callhook.rs. They preserve the
// title's volatile GPRs, flags, XMM0..5 and the original stack on call entry.
struct Code {
    std::array<uint8_t, 256> bytes{};
    size_t length = 0;
    void add(std::initializer_list<uint8_t> sequence) {
        for (auto byte : sequence) bytes[length++] = byte;
    }
    void add64(uintptr_t immediate) {
        std::memcpy(bytes.data() + length, &immediate, 8);
        length += 8;
    }
};
Code before_code(uintptr_t callback, const uint8_t* replaced, size_t length, uintptr_t resume) {
    Code c;
    c.add({0x9c,0x50,0x51,0x52,0x41,0x50,0x41,0x51,0x41,0x52,0x41,0x53});
    c.add({0x48,0x81,0xec,0x88,0,0,0});
    for (uint8_t x = 0; x < 6; ++x)
        c.add({0xf3,0x0f,0x7f,static_cast<uint8_t>(0x44 | x << 3),0x24,static_cast<uint8_t>(0x20 + 0x10 * x)});
    c.add({0x48,0x8d,0x8c,0x24,0x88,0,0,0,0x48,0xb8});
    c.add64(callback);
    c.add({0xff,0xd0});
    for (uint8_t x = 0; x < 6; ++x)
        c.add({0xf3,0x0f,0x6f,static_cast<uint8_t>(0x44 | x << 3),0x24,static_cast<uint8_t>(0x20 + 0x10 * x)});
    c.add({0x48,0x81,0xc4,0x88,0,0,0,0x41,0x5b,0x41,0x5a,0x41,0x59,0x41,0x58,0x5a,0x59,0x58,0x9d});
    for (size_t i = 0; i < length; ++i) c.add({replaced[i]});
    c.add({0xff,0x25,0,0,0,0});
    c.add64(resume);
    return c;
}
Code after_code() {
    Code c;
    c.add({0x48,0x83,0xec,0x08,0x50,0x48,0x83,0xec,0x30});
    c.add({0xf3,0x0f,0x7f,0x44,0x24,0x20});
    c.add({0x48,0x89,0xc1,0x48,0x8d,0x54,0x24,0x38,0x48,0xb8});
    c.add64(reinterpret_cast<uintptr_t>(after_init));
    c.add({0xff,0xd0,0xf3,0x0f,0x6f,0x44,0x24,0x20,0x48,0x83,0xc4,0x30,0x58,0xc3});
    return c;
}

bool rel32(uintptr_t from_end, uintptr_t to, int32_t& result) {
    const int64_t delta = static_cast<int64_t>(to) - static_cast<int64_t>(from_end);
    if (delta < INT32_MIN || delta > INT32_MAX) return false;
    result = static_cast<int32_t>(delta);
    return true;
}
uintptr_t place(uintptr_t near_to, const Code& code) {
    SYSTEM_INFO info{};
    GetSystemInfo(&info);
    const uintptr_t granularity = info.dwAllocationGranularity;
    const uintptr_t center = near_to & ~(granularity - 1);
    // Search free allocation granules within 2 GB of the call or entry.
    for (uintptr_t gap = granularity; gap < 0x7fff0000; gap += granularity) {
        for (const uintptr_t candidate : {center + gap, center > gap ? center - gap : uintptr_t{0}}) {
            int32_t relative{};
            if (!candidate || !rel32(near_to + 5, candidate, relative)) continue;
            MEMORY_BASIC_INFORMATION mem{};
            if (!VirtualQuery(reinterpret_cast<void*>(candidate), &mem, sizeof(mem)) ||
                mem.State != MEM_FREE) continue;
            void* page = VirtualAlloc(reinterpret_cast<void*>(candidate), 4096,
                                      MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
            if (!page) continue;
            std::memcpy(page, code.bytes.data(), code.length);
            DWORD old{};
            if (!VirtualProtect(page, 4096, PAGE_EXECUTE_READ, &old)) {
                VirtualFree(page, 0, MEM_RELEASE);
                continue;
            }
            FlushInstructionCache(GetCurrentProcess(), page, code.length);
            return reinterpret_cast<uintptr_t>(page);
        }
    }
    return 0;
}

bool patch(uintptr_t address, const uint8_t* data, size_t length) {
    DWORD old{};
    void* target = reinterpret_cast<void*>(address);
    if (!VirtualProtect(target, length, PAGE_EXECUTE_READWRITE, &old)) return false;
    std::memcpy(target, data, length);
    FlushInstructionCache(GetCurrentProcess(), target, length);
    DWORD ignore{};
    VirtualProtect(target, length, old, &ignore);
    return true;
}
template<size_t N> bool matches(uintptr_t base, uintptr_t rva, const std::array<uint8_t,N>& bytes) {
    return rva < kImageSize && N <= kImageSize - rva && accessible(base + rva, N) &&
        std::memcmp(reinterpret_cast<void*>(base + rva), bytes.data(), N) == 0;
}
bool install(uintptr_t base) {
    if (!matches(base, kInitCall, kInitBytes) || !matches(base, kLockStation, kLockBytes) ||
        !matches(base, kHideStation, kHideBytes) ||
        !matches(base, kInit, kInitTargetBytes)) {
        log("[mudclub-rdna] Unsupported or already modified title code. No patches applied.\n");
        return false;
    }
    if (!accessible(base + kManagerGlobal, 8) || read<uintptr_t>(base + kManagerGlobal) != 0) {
        log("[mudclub-rdna] Radio already initialized; refusing late patch.\n");
        return false;
    }
    const uintptr_t post = place(base + kInitCall, after_code());
    const uintptr_t init = place(base + kInitCall, before_code(reinterpret_cast<uintptr_t>(before_init), nullptr, 0, base + kInit));
    const uintptr_t lock = place(base + kLockStation, before_code(reinterpret_cast<uintptr_t>(before_lock), kLockBytes.data(),
                                                                 kLockBytes.size(), base + kLockStation + kLockBytes.size()));
    // The title has a second setter for the 0x30 visibility field. Regional
    // changes can set it to 0x10 even when the 0x0c lock field is clear.
    const uintptr_t hide = place(base + kHideStation, before_code(reinterpret_cast<uintptr_t>(before_lock), kHideBytes.data(),
                                                                 kHideBytes.size(), base + kHideStation + kHideBytes.size()));
    int32_t init_rel{}, lock_rel{}, hide_rel{};
    if (!post || !init || !lock || !hide || !rel32(base + kInitCall + 5, init, init_rel) ||
        !rel32(base + kLockStation + 5, lock, lock_rel) ||
        !rel32(base + kHideStation + 5, hide, hide_rel)) {
        for (auto page : {post, init, lock, hide}) if (page) VirtualFree(reinterpret_cast<void*>(page), 0, MEM_RELEASE);
        log("[mudclub-rdna] Could not allocate relay hooks. No patches applied.\n");
        return false;
    }
    auto call = kInitBytes;
    std::memcpy(call.data() + 1, &init_rel, 4);
    std::array<uint8_t, kLockBytes.size()> jump{};
    jump.fill(0x90);
    jump[0] = 0xe9;
    std::memcpy(jump.data() + 1, &lock_rel, 4);
    auto hide_jump = jump;
    std::memcpy(hide_jump.data() + 1, &hide_rel, 4);
    game_base = base;
    after_stub = post;
    if (!patch(base + kInitCall, call.data(), call.size())) {
        log("[mudclub-rdna] Init hook write failed.\n");
        return false;
    }
    if (!patch(base + kLockStation, jump.data(), jump.size())) {
        patch(base + kInitCall, kInitBytes.data(), kInitBytes.size());
        log("[mudclub-rdna] Lock hook write failed; reverted init hook.\n");
        return false;
    }
    if (!patch(base + kHideStation, hide_jump.data(), hide_jump.size())) {
        patch(base + kLockStation, kLockBytes.data(), kLockBytes.size());
        patch(base + kInitCall, kInitBytes.data(), kInitBytes.size());
        log("[mudclub-rdna] Visibility hook write failed; reverted previous hooks.\n");
        return false;
    }
    log("[mudclub-rdna] All three native station hooks installed.\n");
    return true;
}

const IMAGE_NT_HEADERS64* pe_headers(uintptr_t base) {
    if (!accessible(base, sizeof(IMAGE_DOS_HEADER))) return nullptr;
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    if (dos->e_magic != IMAGE_DOS_SIGNATURE || dos->e_lfanew < 0 ||
        dos->e_lfanew > 0x100000 || !accessible(base + dos->e_lfanew, sizeof(IMAGE_NT_HEADERS64))) return nullptr;
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS64*>(base + dos->e_lfanew);
    if (nt->Signature != IMAGE_NT_SIGNATURE || nt->OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC) return nullptr;
    return nt;
}
bool set_import(void** slot, void* value) {
    DWORD old{};
    if (!VirtualProtect(slot, sizeof(*slot), PAGE_READWRITE, &old)) return false;
    InterlockedExchangePointer(reinterpret_cast<void* volatile*>(slot), value);
    DWORD ignore{};
    VirtualProtect(slot, sizeof(*slot), old, &ignore);
    return true;
}
void restore_imports() {
    for (size_t i = 0; i < import_count; ++i) set_import(import_slots[i], reinterpret_cast<void*>(original_load));
}

HMODULE WINAPI intercept_load(LPCWSTR path, HANDLE file, DWORD flags) {
    HMODULE result = original_load(path, file, flags);
    if (installed || !result || !path || flags != 0) return result;
    const wchar_t* name = wcsrchr(path, L'\\');
    name = name ? name + 1 : path;
    if (_wcsnicmp(name, L"larp-image-", 11) != 0) return result;
    const uintptr_t base = reinterpret_cast<uintptr_t>(result);
    const auto* nt = pe_headers(base);
    if (!nt || nt->OptionalHeader.SizeOfImage != kImageSize) return result;
    // VODKA's synchronous mapping call has returned and the loader has not
    // yet bound imports or started title threads.
    installed = install(base);
    restore_imports();
    return result;
}
bool attach_import_hook() {
    const uintptr_t base = reinterpret_cast<uintptr_t>(GetModuleHandleW(nullptr));
    const auto* nt = pe_headers(base);
    if (!nt) return false;
    const auto imports = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    if (!imports.VirtualAddress || !imports.Size) return false;
    auto* descriptor = reinterpret_cast<const IMAGE_IMPORT_DESCRIPTOR*>(base + imports.VirtualAddress);
    for (size_t d = 0; d < imports.Size / sizeof(*descriptor) && descriptor[d].Name; ++d) {
        const auto& desc = descriptor[d];
        if (!desc.OriginalFirstThunk || !desc.FirstThunk) continue;
        auto* names = reinterpret_cast<const IMAGE_THUNK_DATA64*>(base + desc.OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + desc.FirstThunk);
        for (size_t i = 0; names[i].u1.AddressOfData; ++i) {
            if (IMAGE_SNAP_BY_ORDINAL64(names[i].u1.Ordinal)) continue;
            const auto* symbol = reinterpret_cast<const IMAGE_IMPORT_BY_NAME*>(base + names[i].u1.AddressOfData);
            if (std::strcmp(symbol->Name, "LoadLibraryExW") != 0) continue;
            auto** slot = reinterpret_cast<void**>(&slots[i].u1.Function);
            const auto target = reinterpret_cast<LoadImage>(*slot);
            if (import_count >= import_slots.size() || (original_load && target != original_load)) {
                restore_imports();
                return false;
            }
            original_load = target;
            if (!set_import(slot, reinterpret_cast<void*>(intercept_load))) {
                restore_imports();
                return false;
            }
            import_slots[import_count++] = slot;
        }
    }
    return import_count != 0;
}
}

BOOL WINAPI DllMain(HINSTANCE, DWORD reason, LPVOID) {
    if (reason == DLL_PROCESS_ATTACH) {
        if (attach_import_hook()) log("[mudclub-rdna] Waiting for VODKA's mapped title.\n");
        else log("[mudclub-rdna] Host LoadLibraryExW import not supported. Mod inactive.\n");
    }
    return TRUE;
}
