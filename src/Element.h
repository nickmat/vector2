#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <variant>
#include <vector>

namespace vector2 {

struct Point {
    double x = 0;
    double y = 0;
};

struct Line {
    Point start;
    Point end;
};

struct Polyline {
    std::vector<Point> points;
};

struct Element;

// A group nests any elements. A symbol is a group copied from a library.
struct Group {
    std::vector<Element> children;
};

struct Element {
    std::variant<Line, Polyline, Group> shape;
};

template <class F>
void ForEachPoint(const Element& element, F&& visit) {
    if (const auto* line = std::get_if<Line>(&element.shape)) {
        visit(line->start);
        visit(line->end);
    } else if (const auto* polyline = std::get_if<Polyline>(&element.shape)) {
        for (const auto& point : polyline->points) visit(point);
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

inline bool HitTest(const Element& element, Point point, double tolerance) {
    if (const auto* line = As<Line>(element))
        return SegmentHit(point, line->start, line->end, tolerance);
    if (const auto* polyline = As<Polyline>(element)) {
        for (std::size_t i = 1; i < polyline->points.size(); ++i)
            if (SegmentHit(point, polyline->points[i - 1], polyline->points[i], tolerance)) return true;
        return false;
    }
    for (const auto& child : std::get<Group>(element.shape).children)
        if (HitTest(child, point, tolerance)) return true;
    return false;
}

template <class T>
std::size_t CountOf(const std::vector<Element>& elements) {
    std::size_t count = 0;
    for (const auto& element : elements) count += As<T>(element) ? 1 : 0;
    return count;
}

}
