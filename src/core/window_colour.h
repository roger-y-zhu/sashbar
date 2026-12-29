#pragma once
#include <optional>
#include <vector>

std::optional<unsigned> dominantColour(const std::vector<unsigned>& pixels);
bool similarColours(unsigned first, unsigned second);
unsigned readableColour(unsigned rgb, bool lightTheme);

struct SettledColour {
    std::optional<unsigned> shown;
    std::optional<unsigned> candidate;
    void offer(unsigned sample);
};
