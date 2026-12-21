#pragma once

#include "Document.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <limits>
#include <optional>

namespace vector2 {

inline bool ValidJumpAreaWidth(double width) {
    return std::isfinite(width) && width > 0 && width / 2 > 0;
}

enum class NearestKind { Endpoint, Midpoint, Intersection, Centre, Quadrant, Perpendicular, Tangent };

inline double MidCoordinate(double a, double b) {
    return std::signbit(a) != std::signbit(b) ? (a + b) / 2 : a + (b - a) / 2;
}

inline std::optional<Point> SegmentIntersection(Point a, Point b, Point c, Point d) {
    if (!FinitePoint(a) || !FinitePoint(b) || !FinitePoint(c) || !FinitePoint(d)) return {};
    const auto same = [](Point p, Point q) { return p.x == q.x && p.y == q.y; };
    if (same(a, c) || same(a, d) || same(b, c) || same(b, d)) return {};
    const double rx = b.x - a.x, ry = b.y - a.y;
    const double sx = d.x - c.x, sy = d.y - c.y;
    const double qx = c.x - a.x, qy = c.y - a.y;
    const double scale = std::max({std::abs(rx), std::abs(ry), std::abs(sx), std::abs(sy), std::abs(qx), std::abs(qy)});
    if (!std::isfinite(scale) || scale == 0) return {};
    const double rX = rx / scale, rY = ry / scale, sX = sx / scale, sY = sy / scale;
    const double qX = qx / scale, qY = qy / scale;
    const double denominator = rX * sY - rY * sX;
    if (denominator == 0) return {};
    const double t = (qX * sY - qY * sX) / denominator;
    const double u = (qX * rY - qY * rX) / denominator;
    if (!std::isfinite(t) || !std::isfinite(u) || t < 0 || t > 1 || u < 0 || u > 1) return {};
    const Point point{a.x * (1 - t) + b.x * t, a.y * (1 - t) + b.y * t};
    return FinitePoint(point) ? std::optional<Point>{point} : std::nullopt;
}

inline std::optional<Point> NearestPoint(const Document& document, Point current, double areaWidth, NearestKind kind,
                                         std::optional<Point> last = {}) {
    if (!FinitePoint(current) || !ValidJumpAreaWidth(areaWidth) ||
        ((kind == NearestKind::Perpendicular || kind == NearestKind::Tangent) && (!last || !FinitePoint(*last)))) return {};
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
    std::vector<Line> segments;
    const auto segment = [&](Point a, Point b) {
        if (!FinitePoint(a) || !FinitePoint(b)) return;
        if (kind == NearestKind::Midpoint) {
            consider({MidCoordinate(a.x, b.x), MidCoordinate(a.y, b.y)});
        } else if (kind == NearestKind::Perpendicular) {
            const double dx = b.x - a.x, dy = b.y - a.y;
            const double qx = last->x - a.x, qy = last->y - a.y;
            const double scale = std::max({std::abs(dx), std::abs(dy), std::abs(qx), std::abs(qy)});
            if (!std::isfinite(scale) || scale == 0) return;
            const double x = dx / scale, y = dy / scale;
            const double denominator = x * x + y * y;
            if (denominator == 0) return;
            const double t = ((qx / scale) * x + (qy / scale) * y) / denominator;
            if (std::isfinite(t) && t >= 0 && t <= 1)
                consider({a.x * (1 - t) + b.x * t, a.y * (1 - t) + b.y * t});
        } else if (kind == NearestKind::Intersection &&
                   std::min(a.x, b.x) <= current.x + half && std::max(a.x, b.x) >= current.x - half &&
                   std::min(a.y, b.y) <= current.y + half && std::max(a.y, b.y) >= current.y - half) {
            segments.push_back({a, b});
        }
    };
    const auto vertices = [&](const std::vector<Point>& points, bool closed) {
        if (kind == NearestKind::Endpoint) {
            for (Point point : points) consider(point);
        } else if (points.size() >= 2) {
            for (std::size_t i = 1; i < points.size(); ++i) segment(points[i - 1], points[i]);
            if (closed) segment(points.back(), points.front());
        }
    };
    const auto curve = [&](Point centre, double radius, const ArcGeometry* arc) {
        if (!FinitePoint(centre) || !std::isfinite(radius) || radius < 1e-9) return;
        if (kind == NearestKind::Centre) {
            consider(centre);
        } else if (kind == NearestKind::Quadrant) {
            const Point points[] = {{centre.x + radius, centre.y}, {centre.x, centre.y + radius},
                                    {centre.x - radius, centre.y}, {centre.x, centre.y - radius}};
            for (int i = 0; i < 4; ++i) {
                const double angle = i * ArcPi / 2;
                if (!arc || ArcContainsAngle(*arc, angle) ||
                    std::abs(std::remainder(angle - arc->start, ArcTurn)) <= 1e-12) consider(points[i]);
            }
        } else if (kind == NearestKind::Perpendicular || kind == NearestKind::Tangent) {
            const double dx = last->x - centre.x, dy = last->y - centre.y;
            const double scale = std::max(std::abs(dx), std::abs(dy));
            if (!std::isfinite(scale) || scale == 0) return;
            const double x = dx / scale, y = dy / scale;
            const double length = std::hypot(x, y);
            const double ux = x / length, uy = y / length;
            if (kind == NearestKind::Perpendicular) {
                for (double sign : {1.0, -1.0}) {
                    const double angle = std::atan2(sign * uy, sign * ux);
                    if (!arc || ArcContainsAngle(*arc, angle) ||
                        std::abs(std::remainder(angle - arc->start, ArcTurn)) <= 1e-12)
                        consider({centre.x + sign * radius * ux, centre.y + sign * radius * uy});
                }
            } else {
                const double ratio = (radius / scale) / length;
                if (ratio > 1 || !std::isfinite(ratio)) return;
                const double offset = std::sqrt((1 - ratio) * (1 + ratio));
                for (double sign : {1.0, -1.0}) {
                    const double tx = ratio * ux - sign * offset * uy;
                    const double ty = ratio * uy + sign * offset * ux;
                    const double angle = std::atan2(ty, tx);
                    if (!arc || ArcContainsAngle(*arc, angle) ||
                        std::abs(std::remainder(angle - arc->start, ArcTurn)) <= 1e-12)
                        consider({centre.x + radius * tx, centre.y + radius * ty});
                }
            }
        }
    };
    std::function<void(const Element&)> visit = [&](const Element& element) {
        if (const auto* line = As<Line>(element)) {
            if (kind == NearestKind::Endpoint) { consider(line->start); consider(line->end); }
            else segment(line->start, line->end);
        } else if (const auto* polyline = As<Polyline>(element)) {
            vertices(polyline->points, false);
        } else if (const auto* polygon = As<Polygon>(element)) {
            vertices(polygon->points, true);
        } else if (const auto* group = As<Group>(element)) {
            for (const auto& child : group->children) visit(child);
        } else if (const auto* circle = As<Circle>(element)) {
            curve(circle->centre, circle->radius, nullptr);
        } else if (const auto* arc = As<CentreArc>(element)) {
            const auto geometry = Geometry(*arc);
            if (geometry) {
                if (kind == NearestKind::Endpoint) {
                    consider(arc->start);
                    consider(ArcPoint(*geometry, geometry->start + geometry->sweep));
                } else curve(geometry->centre, geometry->radius, &*geometry);
            }
        } else if (const auto* arc = As<ThreePointArc>(element)) {
            if (kind == NearestKind::Endpoint) {
                if (ValidThreePointArc(*arc)) { consider(arc->start); consider(arc->end); }
            } else if (kind == NearestKind::Centre || kind == NearestKind::Quadrant ||
                       kind == NearestKind::Perpendicular || kind == NearestKind::Tangent) {
                const auto geometry = Geometry(*arc);
                if (geometry) curve(geometry->centre, geometry->radius, &*geometry);
                else if (kind == NearestKind::Perpendicular && ValidThreePointArc(*arc)) {
                    segment(arc->start, arc->middle);
                    segment(arc->middle, arc->end);
                }
            }
        }
    };
    for (const auto& layer : document.layers)
        if (layer.visible) for (const auto& element : layer.elements) visit(element);
    for (std::size_t i = 0; i < segments.size(); ++i) {
        for (std::size_t j = i + 1; j < segments.size(); ++j) {
            const auto point = SegmentIntersection(segments[i].start, segments[i].end, segments[j].start, segments[j].end);
            if (point) consider(*point);
        }
    }
    return result;
}

inline std::optional<Point> NearestEndpoint(const Document& document, Point current, double areaWidth) {
    return NearestPoint(document, current, areaWidth, NearestKind::Endpoint);
}

}
