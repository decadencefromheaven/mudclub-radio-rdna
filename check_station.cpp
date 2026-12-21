// SPDX-License-Identifier: GPL-3.0-only
// Exercises the native wheel operation in a synthetic manager with no game code.
#include "mudclub.cpp"
#include <cstdio>

int main() {
    std::array<uint8_t, 0x980> manager{};
    std::array<uint8_t, 0x368> other{}, mud{};
    std::array<uint8_t, 12> other_asset{}, mud_asset{};
    std::array<uint8_t, 48> metadata{};
    const uintptr_t m = reinterpret_cast<uintptr_t>(manager.data());
    const uintptr_t a = reinterpret_cast<uintptr_t>(mud_asset.data());
    const uintptr_t s = reinterpret_cast<uintptr_t>(mud.data());
    const uintptr_t o = reinterpret_cast<uintptr_t>(other.data());
    const uintptr_t meta = reinterpret_cast<uintptr_t>(metadata.data());
    uintptr_t manager_global = m;
    game_base = reinterpret_cast<uintptr_t>(&manager_global) - kManagerGlobal;
    write(m + 0x840, uint32_t{2});
    write(m + 0x964, uint32_t{1});
    write(m + 8, meta);
    write(m + 16, uint16_t{2});
    write(m + 0x40, o);
    write(m + 0x48, s);
    write(o + 0x360, reinterpret_cast<uintptr_t>(other_asset.data()));
    write(s + 0x360, a);
    write(a + 8, kMudClub);
    write(a + 1, uint8_t{0x14});
    write(meta + 24, kMudClub);

    if (!reveal(m) || read<uint32_t>(m + 0x964) != 2 ||
        read<uintptr_t>(m + 0x40) != o || read<uintptr_t>(m + 0x48) != s ||
        read<uint8_t>(a + 1) != 0 || read<uint8_t>(m + 0x978) != 1) return 1;
    // Calling it again must not add another slot or disturb existing order.
    if (!reveal(m) || read<uint32_t>(m + 0x964) != 2) return 2;
    Regs regs{};
    regs.rcx = a;
    regs.rdx = 0x101;
    before_lock(&regs);
    if (regs.rdx != 0x100) return 3;
    regs.rcx = reinterpret_cast<uintptr_t>(other_asset.data());
    regs.rdx = 1;
    before_lock(&regs);
    if (regs.rdx != 1) return 4;
    // Missing metadata and mismatched manager must fail without any writes.
    write(m + 16, uint16_t{1});
    write(a + 1, uint8_t{0x14});
    if (reveal(m) || read<uint8_t>(a + 1) != 0x14) return 5;
    manager_global = 0;
    if (reveal(m)) return 6;
    std::puts("Native station logic: PASS");
    return 0;
}
