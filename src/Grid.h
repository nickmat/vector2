#pragma once

#include <wx/brush.h>
#include <wx/graphics.h>
#include <wx/pen.h>

#include <algorithm>
#include <cmath>
#include <vector>

namespace vector2 {

enum class GridMode { Hidden, Visible };

constexpr double GridSpacing = 5.0;

inline double GridScreenSpacing(GridMode mode, double pixelsPerUnit, int dotSize = 2) {
    if (mode == GridMode::Hidden || !std::isfinite(pixelsPerUnit) || pixelsPerUnit <= 0 || dotSize <= 0)
        return 0;
    double spacing = GridSpacing * pixelsPerUnit;
    if (!std::isfinite(spacing) || spacing <= 0) return 0;
    while (spacing < std::max(5.0, static_cast<double>(dotSize) + 2)) spacing *= 5;
    return spacing;
}

inline int GridDotSize(double spacing, int minimumSize) {
    if (!std::isfinite(spacing) || spacing <= 0 || minimumSize <= 0) return 0;
    const double maximumSize = static_cast<double>(minimumSize) * 3;
    const double size = std::clamp(spacing * 0.15, static_cast<double>(minimumSize), maximumSize);
    return static_cast<int>(std::round(size));
}

inline std::vector<double> GridPositions(int extent, double offset, double spacing) {
    std::vector<double> positions;
    if (extent <= 0 || !std::isfinite(offset) || !std::isfinite(spacing) || spacing < 5)
        return positions;
    double first = std::fmod(offset, spacing);
    if (first < 0) first += spacing;
    for (double position = first; position < extent; position += spacing)
        positions.push_back(position);
    return positions;
}

inline void DrawGrid(wxGraphicsContext& gc, GridMode mode, int width, int height,
                     double offsetX, double offsetY, double pixelsPerUnit, int minimumDotSize) {
    const double spacing = GridScreenSpacing(mode, pixelsPerUnit, minimumDotSize);
    if (spacing <= 0) return;
    const int dotSize = GridDotSize(spacing, minimumDotSize);
    const auto columns = GridPositions(width, offsetX, spacing);
    const auto rows = GridPositions(height, offsetY, spacing);
    gc.SetPen(*wxTRANSPARENT_PEN);
    gc.SetBrush(wxBrush(wxColour(185, 185, 185)));
    auto draw = [&gc, dotSize](const std::vector<double>& xs, const std::vector<double>& ys) {
        for (double row : ys) {
            for (double column : xs)
                gc.DrawRectangle(std::round(column) - dotSize / 2,
                                 std::round(row) - dotSize / 2, dotSize, dotSize);
        }
    };
    if (GridSpacing * pixelsPerUnit < std::max(5.0, static_cast<double>(minimumDotSize) + 2)) {
        draw(columns, rows);
    } else {
        const auto majorColumns = GridPositions(width, offsetX, spacing * 5);
        const auto majorRows = GridPositions(height, offsetY, spacing * 5);
        draw(columns, majorRows);
        draw(majorColumns, rows);
    }
}

}
