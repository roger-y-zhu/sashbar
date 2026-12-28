#pragma once
#include <algorithm>
#include <numeric>
#include <optional>
#include <span>
#include <vector>

struct Span {
    double start;
    double length;
};

struct Packed {
    std::vector<double> shifts;
    double start;
    double end;
};

inline double edgeShift(Span item, double barThickness, double edge) {
    const double before = item.start;
    const double after = barThickness - item.start - item.length;
    return before <= after ? edge - before : after - edge;
}

inline double markerEdge(double barThickness, double marker, double icon, double preferred, double smallest) {
    return std::clamp((barThickness - icon) / 2 - marker, smallest, preferred);
}

inline std::optional<Packed> pack(std::span<const Span> items, double barLength, double edge, bool centred) {
    double total = 0;
    for (const Span& item : items) total += item.length;
    if (items.empty() || total + 2 * edge > barLength) return std::nullopt;

    std::vector<size_t> order(items.size());
    std::iota(order.begin(), order.end(), size_t{0});
    std::ranges::stable_sort(order, {}, [&](size_t i) { return items[i].start; });

    const double start = centred ? (std::max)(edge, (barLength - total) / 2) : edge;
    Packed packed{std::vector<double>(items.size()), start, start + total};
    double next = start;
    for (const size_t i : order) {
        packed.shifts[i] = next - items[i].start;
        next += items[i].length;
    }
    return packed;
}
