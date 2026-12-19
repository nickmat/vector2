#pragma once

#include "Document.h"

#include <algorithm>
#include <cmath>
#include <vector>

namespace vector2 {

enum class BreakGeometryResult { Unchanged, Broken, Invalid };

inline bool Breakable(const Element& element) {
    return As<Line>(element) || As<Polyline>(element) || As<Polygon>(element) ||
           As<Circle>(element) || As<CentreArc>(element) || As<ThreePointArc>(element);
}

struct BreakLine {
    Point origin;
    Point normal;
};

inline std::optional<BreakLine> MakeBreakLine(Point first, Point second) {
    if (!FinitePoint(first) || !FinitePoint(second)) return {};
    const double dx = second.x - first.x, dy = second.y - first.y;
    const double length = std::hypot(dx, dy);
    if (!std::isfinite(length) || length < 1e-9) return {};
    return BreakLine{first, {-dy / length, dx / length}};
}

inline double BreakDistance(const BreakLine& line, Point point) {
    return (point.x - line.origin.x) * line.normal.x + (point.y - line.origin.y) * line.normal.y;
}

inline BreakGeometryResult BreakPath(const std::vector<Point>& points, bool closed, bool straightArc,
                                     const BreakLine& cutter, std::vector<Element>& out) {
    if (points.size() < 2) return BreakGeometryResult::Invalid;
    struct Vertex { Point point; bool cut; };
    std::vector<Vertex> vertices;
    std::vector<double> distances;
    distances.reserve(points.size());
    for (Point point : points) {
        const double distance = BreakDistance(cutter, point);
        if (!std::isfinite(distance)) return BreakGeometryResult::Invalid;
        distances.push_back(distance);
    }
    const std::size_t edges = closed ? points.size() : points.size() - 1;
    for (std::size_t i = 0; i < edges; ++i) {
        const std::size_t j = (i + 1) % points.size();
        const double a = distances[i], b = distances[j];
        const bool atCut = a == 0 && (closed || i != 0) && distances[(i + points.size() - 1) % points.size()] != 0;
        vertices.push_back({points[i], atCut});
        if ((a < 0 && b > 0) || (a > 0 && b < 0)) {
            const double scale = std::max(std::abs(a), std::abs(b));
            const double t = (a / scale) / (a / scale - b / scale);
            Point p{points[i].x * (1 - t) + points[j].x * t,
                    points[i].y * (1 - t) + points[j].y * t};
            if (!FinitePoint(p)) return BreakGeometryResult::Invalid;
            vertices.push_back({p, true});
        }
    }
    if (!closed) vertices.push_back({points.back(), false});
    const auto firstCut = std::find_if(vertices.begin(), vertices.end(), [](const Vertex& v) { return v.cut; });
    if (firstCut == vertices.end()) return BreakGeometryResult::Unchanged;
    if (closed) {
        std::rotate(vertices.begin(), firstCut, vertices.end());
        vertices.push_back(vertices.front());
    }
    std::vector<Point> part{vertices.front().point};
    const auto append = [&](const std::vector<Point>& path) {
        if (straightArc) {
            if (path.size() == 2) {
                const Point mid{path[0].x / 2 + path[1].x / 2, path[0].y / 2 + path[1].y / 2};
                out.push_back(Element{ThreePointArc{path[0], path[1], mid}});
            } else {
                out.push_back(Element{ThreePointArc{path.front(), path.back(), path[1]}});
            }
        } else if (path.size() == 2) out.push_back(Element{Line{path[0], path[1]}});
        else out.push_back(Element{Polyline{path}});
    };
    for (std::size_t i = 1; i < vertices.size(); ++i) {
        part.push_back(vertices[i].point);
        if (vertices[i].cut || i + 1 == vertices.size()) {
            append(part);
            part = {vertices[i].point};
        }
    }
    for (const auto& element : out) if (!ValidElement(element)) return BreakGeometryResult::Invalid;
    return BreakGeometryResult::Broken;
}

inline BreakGeometryResult BreakElementGeometry(const Element& element, const BreakLine& line,
                                                 std::vector<Element>& out) {
    if (const auto* p = As<Line>(element)) return BreakPath({p->start, p->end}, false, false, line, out);
    if (const auto* p = As<Polyline>(element)) return BreakPath(p->points, false, false, line, out);
    if (const auto* p = As<Polygon>(element)) return BreakPath(p->points, true, false, line, out);
    const auto* circle = As<Circle>(element);
    const auto* centreArc = As<CentreArc>(element);
    const auto* threeArc = As<ThreePointArc>(element);
    if (!circle && !centreArc && !threeArc) return BreakGeometryResult::Unchanged;
    const auto geometry = centreArc ? Geometry(*centreArc) : threeArc ? Geometry(*threeArc) : std::optional<ArcGeometry>{};
    if (threeArc && !geometry) return BreakPath({threeArc->start, threeArc->middle, threeArc->end}, false, true, line, out);
    if (!circle && !geometry) return BreakGeometryResult::Invalid;
    const Point centre = circle ? circle->centre : geometry->centre;
    const double radius = circle ? circle->radius : geometry->radius;
    const double distance = BreakDistance(line, centre);
    if (!std::isfinite(distance) || !std::isfinite(radius) || radius <= 0) return BreakGeometryResult::Invalid;
    if (std::abs(distance) > radius) return BreakGeometryResult::Unchanged;
    const double ratio = distance / radius;
    const double halfChord = radius * std::sqrt(std::max(0.0, (1 - ratio) * (1 + ratio)));
    if (!std::isfinite(halfChord)) return BreakGeometryResult::Invalid;
    if (circle && halfChord <= radius * 1e-12) return BreakGeometryResult::Unchanged;
    const Point foot{centre.x - distance * line.normal.x, centre.y - distance * line.normal.y};
    const Point tangent{-line.normal.y, line.normal.x};
    std::vector<double> cuts;
    for (double sign : {-1.0, 1.0}) {
        const Point point{foot.x + sign * halfChord * tangent.x, foot.y + sign * halfChord * tangent.y};
        if (!FinitePoint(point)) return BreakGeometryResult::Invalid;
        const double angle = std::atan2(point.y - centre.y, point.x - centre.x);
        const double progress = circle ? PositiveAngle(angle) : geometry->sweep > 0
            ? PositiveAngle(angle - geometry->start) : PositiveAngle(geometry->start - angle);
        if (circle || (progress > 1e-10 && progress < std::abs(geometry->sweep) - 1e-10)) cuts.push_back(progress);
    }
    std::sort(cuts.begin(), cuts.end());
    cuts.erase(std::unique(cuts.begin(), cuts.end(), [](double a, double b) { return std::abs(a - b) < 1e-10; }), cuts.end());
    if (cuts.empty() || (circle && cuts.size() < 2)) return BreakGeometryResult::Unchanged;
    ArcGeometry arc = circle ? ArcGeometry{centre, radius, 0, ArcTurn} : *geometry;
    if (circle) cuts.push_back(cuts.front() + ArcTurn);
    else { cuts.insert(cuts.begin(), 0); cuts.push_back(std::abs(arc.sweep)); }
    const double direction = arc.sweep > 0 ? 1 : -1;
    for (std::size_t i = 1; i < cuts.size(); ++i) {
        const double start = arc.start + direction * cuts[i - 1], end = arc.start + direction * cuts[i];
        const Point a = ArcPoint(arc, start), b = ArcPoint(arc, end);
        if (threeArc) out.push_back(Element{ThreePointArc{a, b, ArcPoint(arc, (start + end) / 2)}});
        else out.push_back(Element{CentreArc{centre, a, b}});
        if (!ValidElement(out.back())) return BreakGeometryResult::Invalid;
    }
    return BreakGeometryResult::Broken;
}

} // namespace vector2
