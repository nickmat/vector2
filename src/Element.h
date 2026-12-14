#pragma once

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

template <class T>
std::size_t CountOf(const std::vector<Element>& elements) {
    std::size_t count = 0;
    for (const auto& element : elements) count += As<T>(element) ? 1 : 0;
    return count;
}

}
