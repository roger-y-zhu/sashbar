#include "core/window_colour.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <map>

namespace {

constexpr int kSimilar = 10;
constexpr double kReadable = 0.18;

int channel(unsigned rgb, int shift) { return static_cast<int>(rgb >> shift & 0xFF); }

double linear(int value) {
    const double part = value / 255.0;
    return part <= 0.04045 ? part / 12.92 : std::pow((part + 0.055) / 1.055, 2.4);
}

double luminance(unsigned rgb) {
    return 0.2126 * linear(channel(rgb, 16)) + 0.7152 * linear(channel(rgb, 8)) + 0.0722 * linear(channel(rgb, 0));
}

unsigned mix(unsigned from, unsigned to, int step) {
    unsigned mixed = 0;
    for (const int shift : {16, 8, 0}) {
        const int value = channel(from, shift) + (channel(to, shift) - channel(from, shift)) * step / 255;
        mixed |= static_cast<unsigned>(value) << shift;
    }
    return mixed;
}

}

std::optional<unsigned> dominantColour(const std::vector<unsigned>& pixels) {
    std::map<unsigned, std::array<unsigned, 4>> groups;
    for (const unsigned pixel : pixels) {
        auto& group = groups[pixel & 0xF0F0F0];
        ++group[0];
        for (int i = 0; i < 3; ++i) group[i + 1] += static_cast<unsigned>(channel(pixel, 16 - 8 * i));
    }
    if (groups.empty()) return std::nullopt;
    const auto& [count, red, green, blue] =
        std::ranges::max_element(groups, {}, [](const auto& entry) { return entry.second[0]; })->second;
    return red / count << 16 | green / count << 8 | blue / count;
}

bool similarColours(unsigned first, unsigned second) {
    return std::ranges::all_of(std::array{16, 8, 0}, [&](int shift) {
        return std::abs(channel(first, shift) - channel(second, shift)) <= kSimilar;
    });
}

unsigned readableColour(unsigned rgb, bool lightTheme, int seeThrough) {
    const unsigned towards = lightTheme ? 0xFFFFFF : 0x000000;
    int step = 0;
    unsigned result = rgb;
    const auto seen = [&] { return luminance(mix(result, rgb, seeThrough * 255 / 100)); };
    while (step < 255 && (lightTheme ? seen() < kReadable : seen() > kReadable)) {
        result = mix(rgb, towards, ++step);
    }
    return result;
}

bool SettledColour::follow(const void* next, std::optional<unsigned> known) {
    if (next == window) return false;
    window = next;
    candidate.reset();
    covered = false;
    if (known) shown = known;
    inherited = !known && shown.has_value();
    rechecks = kRechecks;
    return true;
}

bool SettledColour::offer(std::optional<unsigned> sample) {
    covered = false;
    const auto before = candidate;
    const bool near = sample && shown && similarColours(*sample, *shown);
    if (near) inherited = false;
    if (sample && sample == shown) {
        candidate.reset();
        if (!before) rechecks = kRechecks;
    } else if (sample && candidate && (near ? sample == candidate : similarColours(*sample, *candidate))) {
        shown = sample;
        candidate.reset();
        inherited = false;
        rechecks = kRechecks;
    } else {
        if (inherited && (candidate ? rechecks <= 0 : !sample)) {
            shown.reset();
            inherited = false;
        }
        if (sample) candidate = sample;
    }
    return candidate && (!sample || candidate != before) && rechecks-- > 0;
}

bool SettledColour::cover() {
    candidate.reset();
    rechecks = kRechecks;
    if (!covered) {
        covered = true;
        return shown.has_value();
    }
    shown.reset();
    inherited = false;
    return false;
}
