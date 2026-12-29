#pragma once
#include <optional>
#include <vector>

std::optional<unsigned> dominantColour(const std::vector<unsigned>& pixels);
bool similarColours(unsigned first, unsigned second);
unsigned readableColour(unsigned rgb, bool lightTheme);

struct SettledColour {
    std::optional<unsigned> shown;
    std::optional<unsigned> candidate;
    const void* window{};
    bool inherited = false;
    static constexpr int kRechecks = 4;
    int rechecks = kRechecks;
    void follow(const void* next);
    bool offer(std::optional<unsigned> sample);
};
