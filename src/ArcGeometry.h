#pragma once

#include <algorithm>
#include <cmath>
#include <optional>

namespace vector2 {

struct Point {
    double x = 0;
    double y = 0;
};

struct CentreArc {
    Point centre;
    Point start;
    Point end;
};

struct ThreePointArc {
    Point start;
    Point end;
    Point middle;
};

struct ArcGeometry {
    Point centre;
    double radius;
    double start;
    double sweep;
};

constexpr double ArcPi = 3.14159265358979323846;
constexpr double ArcTurn = 2 * ArcPi;

inline double PositiveAngle(double angle) {
    angle = std::fmod(angle, ArcTurn);
    return angle < 0 ? angle + ArcTurn : angle;
}

inline bool FinitePoint(Point p) { return std::isfinite(p.x) && std::isfinite(p.y); }

inline bool StraightThreePointArc(const ThreePointArc& arc) {
    if (!FinitePoint(arc.start) || !FinitePoint(arc.end) || !FinitePoint(arc.middle)) return false;
    const double ax = arc.middle.x - arc.start.x, ay = arc.middle.y - arc.start.y;
    const double bx = arc.end.x - arc.start.x, by = arc.end.y - arc.start.y;
    const double scale = std::max({std::abs(ax), std::abs(ay), std::abs(bx), std::abs(by)});
    if (!std::isfinite(scale) || scale < 1e-9) return false;
    return std::abs(2 * ((ax / scale) * (by / scale) - (ay / scale) * (bx / scale))) < 1e-12;
}

inline std::optional<ArcGeometry> Geometry(const CentreArc& arc) {
    if (!FinitePoint(arc.centre) || !FinitePoint(arc.start) || !FinitePoint(arc.end)) return {};
    const double dx = arc.start.x - arc.centre.x, dy = arc.start.y - arc.centre.y;
    const double ex = arc.end.x - arc.centre.x, ey = arc.end.y - arc.centre.y;
    const double radius = std::hypot(dx, dy), endRadius = std::hypot(ex, ey);
    if (!std::isfinite(radius) || !std::isfinite(endRadius) || radius < 1e-9 || endRadius < 1e-9) return {};
    const double start = std::atan2(dy, dx);
    const double sweep = PositiveAngle(std::atan2(ey, ex) - start);
    if (sweep < 1e-12 || ArcTurn - sweep < 1e-12) return {};
    if (!std::isfinite(arc.centre.x - radius) || !std::isfinite(arc.centre.x + radius) ||
        !std::isfinite(arc.centre.y - radius) || !std::isfinite(arc.centre.y + radius)) return {};
    return ArcGeometry{arc.centre, radius, start, sweep};
}

inline std::optional<CentreArc> QuadrantArc(Point centre, Point start) {
    if (!FinitePoint(centre) || !FinitePoint(start)) return {};
    const double dx = start.x - centre.x, dy = start.y - centre.y;
    if (!std::isfinite(dx) || !std::isfinite(dy)) return {};
    CentreArc arc{centre, start, {centre.x - dy, centre.y + dx}};
    const auto geometry = Geometry(arc);
    if (!geometry || std::abs(geometry->sweep - ArcPi / 2) > 1e-10) return {};
    return arc;
}

inline std::optional<ArcGeometry> Geometry(const ThreePointArc& arc) {
    if (!FinitePoint(arc.start) || !FinitePoint(arc.middle) || !FinitePoint(arc.end)) return {};
    const double ax = arc.middle.x - arc.start.x, ay = arc.middle.y - arc.start.y;
    const double bx = arc.end.x - arc.start.x, by = arc.end.y - arc.start.y;
    const double scale = std::max({std::abs(ax), std::abs(ay), std::abs(bx), std::abs(by)});
    if (!std::isfinite(scale) || scale < 1e-9) return {};
    const double x1 = ax / scale, y1 = ay / scale, x2 = bx / scale, y2 = by / scale;
    const double det = 2 * (x1 * y2 - y1 * x2);
    if (std::abs(det) < 1e-12) return {};
    const double a2 = x1 * x1 + y1 * y1, b2 = x2 * x2 + y2 * y2;
    const Point c{arc.start.x + scale * (a2 * y2 - b2 * y1) / det,
                  arc.start.y + scale * (x1 * b2 - x2 * a2) / det};
    const double radius = std::hypot(arc.start.x - c.x, arc.start.y - c.y);
    if (!FinitePoint(c) || !std::isfinite(radius) || radius < 1e-9 ||
        !std::isfinite(c.x - radius) || !std::isfinite(c.x + radius) ||
        !std::isfinite(c.y - radius) || !std::isfinite(c.y + radius)) return {};
    const double start = std::atan2(arc.start.y - c.y, arc.start.x - c.x);
    const double end = PositiveAngle(std::atan2(arc.end.y - c.y, arc.end.x - c.x) - start);
    const double middle = PositiveAngle(std::atan2(arc.middle.y - c.y, arc.middle.x - c.x) - start);
    const double sweep = middle <= end ? end : end - ArcTurn;
    if (std::abs(sweep) < 1e-12 || ArcTurn - std::abs(sweep) < 1e-12) return {};
    return ArcGeometry{c, radius, start, sweep};
}

inline bool ValidThreePointArc(const ThreePointArc& arc) {
    if (Geometry(arc)) return true;
    if (!StraightThreePointArc(arc)) return false;
    const double a = std::hypot(arc.start.x - arc.middle.x, arc.start.y - arc.middle.y);
    const double b = std::hypot(arc.end.x - arc.middle.x, arc.end.y - arc.middle.y);
    const double c = std::hypot(arc.end.x - arc.start.x, arc.end.y - arc.start.y);
    return std::isfinite(a) && std::isfinite(b) && std::isfinite(c) && a >= 1e-9 && b >= 1e-9 && c >= 1e-9;
}

inline Point ArcPoint(const ArcGeometry& arc, double angle) {
    return {arc.centre.x + arc.radius * std::cos(angle), arc.centre.y + arc.radius * std::sin(angle)};
}

inline bool ArcContainsAngle(const ArcGeometry& arc, double angle) {
    return (arc.sweep > 0 ? PositiveAngle(angle - arc.start) : PositiveAngle(arc.start - angle)) <= std::abs(arc.sweep) + 1e-12;
}

inline bool ArcHit(const ArcGeometry& arc, Point p, double tolerance) {
    const double angle = std::atan2(p.y - arc.centre.y, p.x - arc.centre.x);
    if (ArcContainsAngle(arc, angle) && std::abs(std::hypot(p.x - arc.centre.x, p.y - arc.centre.y) - arc.radius) <= tolerance) return true;
    const Point a = ArcPoint(arc, arc.start), b = ArcPoint(arc, arc.start + arc.sweep);
    return std::hypot(p.x - a.x, p.y - a.y) <= tolerance || std::hypot(p.x - b.x, p.y - b.y) <= tolerance;
}

template <class F>
void ArcExtentPoints(const ArcGeometry& arc, F&& visit) {
    visit(ArcPoint(arc, arc.start));
    visit(ArcPoint(arc, arc.start + arc.sweep));
    for (int i = 0; i < 4; ++i) {
        const double angle = i * ArcPi / 2;
        if (ArcContainsAngle(arc, angle)) visit(ArcPoint(arc, angle));
    }
}

inline bool ArcInBox(const ArcGeometry& arc, double minX, double minY, double maxX, double maxY, bool crossing) {
    const auto inside = [&](Point p) { return p.x >= minX && p.x <= maxX && p.y >= minY && p.y <= maxY; };
    bool any = false, all = true;
    ArcExtentPoints(arc, [&](Point p) { any = any || inside(p); all = all && inside(p); });
    if (!crossing) return all;
    if (any) return true;
    const auto intersects = [&](double value, bool vertical) {
        const double delta = (value - (vertical ? arc.centre.x : arc.centre.y)) / arc.radius;
        if (std::abs(delta) > 1) return false;
        const double base = vertical ? std::acos(delta) : std::asin(delta);
        const double angles[2] = {base, vertical ? -base : ArcPi - base};
        for (double angle : angles) {
            if (!ArcContainsAngle(arc, angle)) continue;
            const Point p = ArcPoint(arc, angle);
            const double other = vertical ? p.y : p.x;
            if (other >= (vertical ? minY : minX) && other <= (vertical ? maxY : maxX)) return true;
        }
        return false;
    };
    return intersects(minX, true) || intersects(maxX, true) || intersects(minY, false) || intersects(maxY, false);
}

} // namespace vector2
