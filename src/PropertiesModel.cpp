#include "Properties.h"

namespace vector2 {

bool SameStructure(const Element& a, const Element& b) {
    if (a.shape.index() != b.shape.index()) return false;
    if (const auto* polyline = As<Polyline>(a)) return polyline->points.size() == As<Polyline>(b)->points.size();
    if (const auto* polygon = As<Polygon>(a)) return polygon->points.size() == As<Polygon>(b)->points.size();
    const auto* group = As<Group>(a);
    if (!group) return true;
    const auto& other = std::get<Group>(b.shape);
    if (group->symbol.has_value() != other.symbol.has_value()) return false;
    const auto& children = other.children;
    if (group->children.size() != children.size()) return false;
    for (std::size_t i = 0; i < children.size(); ++i)
        if (!SameStructure(group->children[i], children[i])) return false;
    return true;
}

bool SameElement(const Element& a, const Element& b) {
    if (!SameStructure(a, b)) return false;
    const auto samePoint = [](Point x, Point y) { return x.x == y.x && x.y == y.y; };
    if (const auto* group = As<Group>(a)) {
        const auto& other = std::get<Group>(b.shape);
        if (group->symbol.has_value() != other.symbol.has_value()) return false;
        if (group->symbol && (group->symbol->name != other.symbol->name ||
            group->symbol->reference != other.symbol->reference ||
            !samePoint(group->symbol->hotspot, other.symbol->hotspot))) return false;
        for (std::size_t i = 0; i < other.children.size(); ++i)
            if (!SameElement(group->children[i], other.children[i])) return false;
        return true;
    }
    std::vector<Point> first, second;
    ForEachPoint(a, [&](Point p) { first.push_back(p); });
    ForEachPoint(b, [&](Point p) { second.push_back(p); });
    if (first.size() != second.size()) return false;
    for (std::size_t i = 0; i < first.size(); ++i)
        if (!samePoint(first[i], second[i])) return false;
    if (const auto* circle = As<Circle>(a)) return circle->radius == As<Circle>(b)->radius;
    if (const auto* text = As<Text>(a)) {
        const auto& other = *As<Text>(b);
        return text->content == other.content && text->family == other.family && text->size == other.size &&
               text->width == other.width && text->height == other.height && text->descent == other.descent &&
               text->bold == other.bold && text->italic == other.italic && text->angle == other.angle &&
               text->mirrored == other.mirrored;
    }
    return true;
}

}
