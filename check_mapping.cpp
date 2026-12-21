// SPDX-License-Identifier: GPL-3.0-only
// Isolated smoke test of the loader bridge; the prepared title has no entry point.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <cstdio>
#include <cstdint>
#include <cstring>

int wmain(int argc, wchar_t** argv) {
    if (argc != 3) {
        std::fprintf(stderr, "Usage: check_mapping.exe plugin.dll prepared-larp-image.dll\n");
        return 2;
    }
    if (!LoadLibraryW(argv[1])) {
        std::fprintf(stderr, "Plugin load failed: %lu\n", GetLastError());
        return 3;
    }
    HMODULE image = LoadLibraryExW(argv[2], nullptr, 0);
    if (!image) {
        std::fprintf(stderr, "Prepared image load failed: %lu\n", GetLastError());
        return 4;
    }
    const auto* base = reinterpret_cast<const uint8_t*>(image);
    const uint8_t* init = base + 0x5c0f049;
    const uint8_t* lock = base + 0x2460ab0;
    const uint8_t* hide = base + 0x2460af0;
    const uint8_t original_init[] = {0xe8, 0x12, 0x00, 0x1f, 0xfc};
    const bool patched = init[0] == 0xe8 &&
        std::memcmp(init, original_init, sizeof(original_init)) != 0 &&
        lock[0] == 0xe9 && lock[5] == 0x90 && lock[9] == 0x90 &&
        hide[0] == 0xe9 && hide[5] == 0x90 && hide[9] == 0x90;
    std::printf("Hook signature smoke test: %s\n", patched ? "PASS" : "FAIL");
    bool protected_station = false;
    if (patched) {
        uint8_t asset[16]{};
        const uint32_t mudclub = 0xfd094486;
        std::memcpy(asset + 8, &mudclub, sizeof(mudclub));
        asset[1] = 2;
        using Setter = void (*)(void*, uint8_t);
        reinterpret_cast<Setter>(const_cast<uint8_t*>(lock))(asset, 1);
        reinterpret_cast<Setter>(const_cast<uint8_t*>(hide))(asset, 1);
        protected_station = asset[1] == 2;
        std::printf("Mud Club lock and visibility setters: %s\n",
                    protected_station ? "PASS" : "FAIL");
    }
    FreeLibrary(image);
    return patched && protected_station ? 0 : 5;
}
