#pragma once
#include <optional>
#include <vector>

std::optional<unsigned> dominantColour(const std::vector<unsigned>& pixels);
bool similarColours(unsigned first, unsigned second);
unsigned readableColour(unsigned rgb, bool lightTheme, int seeThrough = 0);

struct SettledColour {
    std::optional<unsigned> shown;
    std::optional<unsigned> candidate;
    const void* window{};
    bool inherited = false;
    bool covered = false;
    static constexpr int kRechecks = 4;
    int rechecks = kRechecks;
    bool follow(const void* next, std::optional<unsigned> known = std::nullopt);
    bool offer(std::optional<unsigned> sample);
    bool cover();
};
