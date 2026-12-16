#pragma once

#include "ArcGeometry.h"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <variant>
#include <vector>

namespace vector2 {

struct Line {
    Point start;
    Point end;
};

struct Polyline {
    std::vector<Point> points;
};

struct Circle {
    Point centre;
    double radius = 0;
};

struct Element;

// A group nests any elements. A symbol is a group copied from a library.
struct Group {
    std::vector<Element> children;
};

struct Element {
    std::variant<Line, Polyline, Group, Circle, CentreArc, ThreePointArc> shape;
};

template <class F>
void ForEachPoint(const Element& element, F&& visit) {
    if (const auto* line = std::get_if<Line>(&element.shape)) {
        visit(line->start);
        visit(line->end);
    } else if (const auto* polyline = std::get_if<Polyline>(&element.shape)) {
        for (const auto& point : polyline->points) visit(point);
    } else if (const auto* circle = std::get_if<Circle>(&element.shape)) {
        visit(circle->centre);
    } else if (const auto* arc = std::get_if<CentreArc>(&element.shape)) {
        visit(arc->centre); visit(arc->start); visit(arc->end);
    } else if (const auto* arc = std::get_if<ThreePointArc>(&element.shape)) {
        visit(arc->start); visit(arc->end); visit(arc->middle);
    } else {
        for (const auto& child : std::get<Group>(element.shape).children) ForEachPoint(child, visit);
    }
}

template <class F>
void ForEachPoint(Element& element, F&& visit) {
    if (auto* line = std::get_if<Line>(&element.shape)) {
        visit(line->start);
        visit(line->end);
    } else if (auto* polyline = std::get_if<Polyline>(&element.shape)) {
        for (auto& point : polyline->points) visit(point);
    } else if (auto* circle = std::get_if<Circle>(&element.shape)) {
        visit(circle->centre);
    } else if (auto* arc = std::get_if<CentreArc>(&element.shape)) {
        visit(arc->centre); visit(arc->start); visit(arc->end);
    } else if (auto* arc = std::get_if<ThreePointArc>(&element.shape)) {
        visit(arc->start); visit(arc->end); visit(arc->middle);
    } else {
        for (auto& child : std::get<Group>(element.shape).children) ForEachPoint(child, visit);
    }
}

template <class T>
const T* As(const Element& element) { return std::get_if<T>(&element.shape); }

inline bool SegmentHit(Point point, Point start, Point end, double tolerance) {
    const double dx = end.x - start.x, dy = end.y - start.y;
    const double length = std::hypot(dx, dy);
    if (length == 0) return std::hypot(point.x - start.x, point.y - start.y) <= tolerance;
    const double ux = dx / length, uy = dy / length;
    const double along = std::clamp((point.x - start.x) * ux + (point.y - start.y) * uy, 0.0, length);
    return std::hypot(point.x - (start.x + along * ux), point.y - (start.y + along * uy)) <= tolerance;
}

inline bool SegmentInBox(Point a, Point b, double minX, double minY, double maxX, double maxY) {
    double first = 0, last = 1;
    const auto clip = [&](double origin, double delta, double low, double high) {
        if (delta == 0) return origin >= low && origin <= high;
        double t1 = (low - origin) / delta, t2 = (high - origin) / delta;
        if (t1 > t2) std::swap(t1, t2);
        first = std::max(first, t1);
        last = std::min(last, t2);
        return first <= last;
    };
    return clip(a.x, b.x - a.x, minX, maxX) && clip(a.y, b.y - a.y, minY, maxY);
}

inline bool HitTest(const Element& element, Point point, double tolerance) {
    if (const auto* line = As<Line>(element))
        return SegmentHit(point, line->start, line->end, tolerance);
    if (const auto* polyline = As<Polyline>(element)) {
        for (std::size_t i = 1; i < polyline->points.size(); ++i)
            if (SegmentHit(point, polyline->points[i - 1], polyline->points[i], tolerance)) return true;
        return false;
    }
    if (const auto* circle = As<Circle>(element))
        return std::abs(std::hypot(point.x - circle->centre.x, point.y - circle->centre.y) - circle->radius) <= tolerance;
    if (const auto* arc = As<CentreArc>(element)) {
        const auto geometry = Geometry(*arc);
        return geometry && ArcHit(*geometry, point, tolerance);
    }
    if (const auto* arc = As<ThreePointArc>(element)) {
        const auto geometry = Geometry(*arc);
        if (geometry) return ArcHit(*geometry, point, tolerance);
        return ValidThreePointArc(*arc) && (SegmentHit(point, arc->start, arc->middle, tolerance) ||
                                           SegmentHit(point, arc->middle, arc->end, tolerance));
    }
    for (const auto& child : std::get<Group>(element.shape).children)
        if (HitTest(child, point, tolerance)) return true;
    return false;
}

template <class F>
void ForEachExtentPoint(const Element& element, F&& visit) {
    if (const auto* circle = As<Circle>(element)) {
        visit(Point{circle->centre.x - circle->radius, circle->centre.y - circle->radius});
        visit(Point{circle->centre.x + circle->radius, circle->centre.y + circle->radius});
    } else if (const auto* arc = As<CentreArc>(element)) {
        if (const auto geometry = Geometry(*arc)) ArcExtentPoints(*geometry, visit);
    } else if (const auto* arc = As<ThreePointArc>(element)) {
        if (const auto geometry = Geometry(*arc)) ArcExtentPoints(*geometry, visit);
        else if (ValidThreePointArc(*arc)) { visit(arc->start); visit(arc->middle); visit(arc->end); }
    } else if (const auto* group = As<Group>(element)) {
        for (const auto& child : group->children) ForEachExtentPoint(child, visit);
    } else {
        ForEachPoint(element, visit);
    }
}

inline bool ElementInBox(const Element& element, double minX, double minY, double maxX, double maxY, bool crossing) {
    if (const auto* circle = As<Circle>(element)) {
        const auto& c = circle->centre;
        const double r = circle->radius;
        if (!crossing)
            return c.x - r >= minX && c.x + r <= maxX && c.y - r >= minY && c.y + r <= maxY;
        const double nearest = std::hypot(c.x - std::clamp(c.x, minX, maxX), c.y - std::clamp(c.y, minY, maxY));
        const double farthest = std::hypot(std::max(std::abs(c.x - minX), std::abs(c.x - maxX)),
                                           std::max(std::abs(c.y - minY), std::abs(c.y - maxY)));
        return nearest <= r && farthest >= r;
    }
    if (const auto* arc = As<CentreArc>(element)) {
        const auto geometry = Geometry(*arc);
        return geometry && ArcInBox(*geometry, minX, minY, maxX, maxY, crossing);
    }
    if (const auto* arc = As<ThreePointArc>(element)) {
        const auto geometry = Geometry(*arc);
        if (geometry) return ArcInBox(*geometry, minX, minY, maxX, maxY, crossing);
        if (!ValidThreePointArc(*arc)) return false;
        if (crossing) return SegmentInBox(arc->start, arc->middle, minX, minY, maxX, maxY) ||
                             SegmentInBox(arc->middle, arc->end, minX, minY, maxX, maxY);
        const auto inside = [&](Point p) { return p.x >= minX && p.x <= maxX && p.y >= minY && p.y <= maxY; };
        return inside(arc->start) && inside(arc->middle) && inside(arc->end);
    }
    if (const auto* group = As<Group>(element)) {
        if (group->children.empty()) return false;
        for (const auto& child : group->children) {
            const bool inside = ElementInBox(child, minX, minY, maxX, maxY, crossing);
            if (crossing && inside) return true;
            if (!crossing && !inside) return false;
        }
        return !crossing;
    }
    bool any = false, all = true, found = false;
    ForEachPoint(element, [&](const Point& p) {
        const bool inside = p.x >= minX && p.x <= maxX && p.y >= minY && p.y <= maxY;
        found = true;
        any = any || inside;
        all = all && inside;
    });
    return found && (crossing ? any : all);
}

template <class T>
std::size_t CountOf(const std::vector<Element>& elements) {
    std::size_t count = 0;
    for (const auto& element : elements) count += As<T>(element) ? 1 : 0;
    return count;
}

}
