#pragma once

#include "Document.h"

#include <cmath>
#include <functional>
#include <limits>
#include <optional>

namespace vector2 {

inline bool ValidJumpAreaWidth(double width) {
    return std::isfinite(width) && width > 0 && width / 2 > 0;
}

enum class NearestKind { Endpoint, Midpoint };

inline double MidCoordinate(double a, double b) {
    return std::signbit(a) != std::signbit(b) ? (a + b) / 2 : a + (b - a) / 2;
}

inline std::optional<Point> NearestPoint(const Document& document, Point current, double areaWidth, NearestKind kind) {
    if (!FinitePoint(current) || !ValidJumpAreaWidth(areaWidth)) return {};
    const double half = areaWidth / 2;
    double best = std::numeric_limits<double>::infinity();
    double bestScaled = std::numeric_limits<double>::infinity();
    std::optional<Point> result;
    const auto consider = [&](Point point) {
        if (!FinitePoint(point)) return;
        const double dx = point.x - current.x, dy = point.y - current.y;
        if (!std::isfinite(dx) || !std::isfinite(dy) || std::abs(dx) > half || std::abs(dy) > half) return;
        const double distance = std::hypot(dx, dy);
        const double scaled = std::hypot(dx / half, dy / half);
        if (!result || distance < best || (std::isinf(distance) && std::isinf(best) && scaled < bestScaled)) {
            best = distance; bestScaled = scaled; result = point;
        }
    };
    const auto midpoint = [&](Point a, Point b) {
        if (FinitePoint(a) && FinitePoint(b))
            consider({MidCoordinate(a.x, b.x), MidCoordinate(a.y, b.y)});
    };
    const auto vertices = [&](const std::vector<Point>& points, bool closed) {
        if (kind == NearestKind::Endpoint) {
            for (Point point : points) consider(point);
        } else if (points.size() >= 2) {
            for (std::size_t i = 1; i < points.size(); ++i) midpoint(points[i - 1], points[i]);
            if (closed) midpoint(points.back(), points.front());
        }
    };
    std::function<void(const Element&)> visit = [&](const Element& element) {
        if (const auto* line = As<Line>(element)) {
            if (kind == NearestKind::Endpoint) { consider(line->start); consider(line->end); }
            else midpoint(line->start, line->end);
        } else if (const auto* polyline = As<Polyline>(element)) {
            vertices(polyline->points, false);
        } else if (const auto* polygon = As<Polygon>(element)) {
            vertices(polygon->points, true);
        } else if (const auto* group = As<Group>(element)) {
            for (const auto& child : group->children) visit(child);
        } else if (kind == NearestKind::Endpoint) {
            if (const auto* arc = As<CentreArc>(element)) {
                        const auto geometry = Geometry(*arc);
                        if (geometry) {
                            consider(arc->start);
                            consider(ArcPoint(*geometry, geometry->start + geometry->sweep));
                        }
                    } else if (const auto* arc = As<ThreePointArc>(element)) {
                        if (ValidThreePointArc(*arc)) { consider(arc->start); consider(arc->end); }
                    }
                }
            };
    for (const auto& layer : document.layers)
        if (layer.visible) for (const auto& element : layer.elements) visit(element);
    return result;
}

inline std::optional<Point> NearestEndpoint(const Document& document, Point current, double areaWidth) {
    return NearestPoint(document, current, areaWidth, NearestKind::Endpoint);
}

}
