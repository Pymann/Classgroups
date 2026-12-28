// Runs one ROM for a fixed number of ticks through the public Gameboy interface.
//   harness hash ROM TICKS   serial output on stdout, hashes on stderr
//   harness time ROM TICKS   seconds on stderr
#include "gameboy_prelude.h"

#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <string>

static std::uint64_t mix(std::uint64_t h, std::uint64_t v) { return (h ^ v) * 1099511628211ull; }

int main(int argc, char** argv) {
    if (argc != 4) { std::fprintf(stderr, "usage: harness hash|time ROM TICKS\n"); return 2; }
    const bool hashing = std::string(argv[1]) == "hash";
    const unsigned long long limit = std::strtoull(argv[3], nullptr, 10);
    Options options;
    options.headless = true;
    options.print_serial = hashing;
    Gameboy gameboy(read_bytes(argv[2]), options);

    unsigned long long ticks = 0, frames = 0;
    std::uint64_t picture = 14695981039346656037ull;
    auto closed = [&] { return ticks++ >= limit; };
    auto vblank = [&](const FrameBuffer& buffer) {
        ++frames;
        if (!hashing) return;
        for (uint y = 0; y < GAMEBOY_HEIGHT; ++y)
            for (uint x = 0; x < GAMEBOY_WIDTH; ++x)
                picture = mix(picture, static_cast<std::uint64_t>(buffer.get_pixel(x, y)));
    };
    const auto start = std::chrono::steady_clock::now();
    gameboy.run(closed, vblank);
    const std::chrono::duration<double> took = std::chrono::steady_clock::now() - start;
    if (!hashing) { std::fprintf(stderr, "%.6f\n", took.count()); return 0; }
    std::uint64_t ram = 14695981039346656037ull;
    for (u8 byte : gameboy.get_cartridge_ram()) ram = mix(ram, byte);
    std::fprintf(stderr, "frames=%llu picture=%016llx ram=%016llx sizeof=%zu\n", frames,
                 static_cast<unsigned long long>(picture), static_cast<unsigned long long>(ram),
                 sizeof(Gameboy));
}
