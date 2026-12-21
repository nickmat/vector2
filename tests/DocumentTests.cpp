#include "Document.h"
#include "DrawingState.h"
#include "NearestGeometry.h"

#include <wx/file.h>
#include <wx/filename.h>
#include <wx/init.h>

#include <cmath>
#include <iostream>
#include <limits>

namespace {
int failures = 0;
void Check(bool condition, const char* message) {
    if (!condition) {
        std::cerr << "FAIL: " << message << '\n';
        ++failures;
    }
}
std::size_t Lines(const vector2::DrawingState& s) { return vector2::CountOf<vector2::Line>(s.GetDocument()); }
std::size_t Polylines(const vector2::DrawingState& s) { return vector2::CountOf<vector2::Polyline>(s.GetDocument()); }
const vector2::Polyline* PolylineAt(const vector2::Document& d, std::size_t i) {
    const auto& elements = d.layers[0].elements;
    return i < elements.size() ? vector2::As<vector2::Polyline>(elements[i]) : nullptr;
}
}

int main() {
    wxInitializer initializer;
    if (!initializer) {
        std::cerr << "Could not initialize wxWidgets\n";
        return 1;
    }

    {
        using namespace vector2;
        Document doc;
        doc.layers[0].elements.push_back(Element{Line{{0, 0}, {10, 0}}});
        Group nested;
        nested.children.push_back(Element{Line{{20, 0}, {30, 0}}});
        doc.layers[0].elements.push_back(Element{nested});
        DrawingState state;
        state.Reset(doc);
        Check(state.SelectTouch({5, 0}, 0.1) && state.FinishSelection(), "select one element for symbol");
        Check(state.GroupSelection(SymbolInfo{"Door & <frame>", 7, {3, 4}}) == GroupResult::Done,
              "create a single-element symbol");
        const auto* symbol = As<Group>(state.GetDocument().layers[0].elements.back());
        Check(symbol && symbol->symbol && symbol->symbol->reference == 7 && symbol->symbol->hotspot.x == 3,
              "symbol metadata stored with geometry");
        state.Undo();
        Check(state.GetDocument().layers[0].elements.size() == 2 && !As<Group>(state.GetDocument().layers[0].elements[0]),
              "undo symbol creation restores original geometry");
        state.Redo();
        Document created = state.GetDocument();
        Check(state.SelectTouch({5, 0}, 0.1) && state.FinishSelection() &&
              state.GroupSelection() == GroupResult::ContainsSymbol &&
              state.GroupSelection(SymbolInfo{"nested", 8, {0, 0}}) == GroupResult::ContainsSymbol,
              "ordinary groups and symbols cannot contain definitions");
        state.Cancel();
        Check(state.SelectTouch({25, 0}, 0.1) && state.FinishSelection() &&
              state.GroupSelection(SymbolInfo{"duplicate", 7, {0, 0}}) == GroupResult::DuplicateReference,
              "duplicate reference rejected atomically");
        Check(state.GroupSelection(SymbolInfo{"Group symbol", 8, {20, 0}}) == GroupResult::Done,
              "symbol may contain an ordinary group");
        Document two = state.GetDocument();
        Document hidden = two;
        hidden.layers.push_back(Layer{"Hidden", false, {}});
        hidden.layers[1].elements.push_back(hidden.layers[0].elements.back());
        hidden.layers[0].elements.pop_back();
        state.Reset(hidden);
        Check(state.SelectTouch({5, 0}, 0.1) && state.FinishSelection(), "select symbol with hidden reference");
        auto hiddenItems = state.SelectedProperties();
        std::get<Group>(hiddenItems[0].element.shape).symbol->reference = 8;
        Check(state.ApplyProperties(hiddenItems) == PropertiesResult::Invalid, "hidden reference remains reserved");
        state.Reset(two);
        Check(state.SelectTouch({5, 0}, 0.1) && state.FinishSelection(), "select symbol for copy");
        state.MoveClick({0, 0});
        Check(state.CopyTo({10, 20}) == CopyResult::Done, "copy symbol definition");
        const auto* copy = As<Group>(state.GetDocument().layers[0].elements.back());
        Check(copy && copy->symbol && copy->symbol->reference == 1 && copy->symbol->hotspot.x == 13 &&
              copy->symbol->hotspot.y == 24, "copy assigns unused reference and moves hotspot");
        state.Undo();
        Check(state.GetDocument().layers[0].elements.size() == 2, "undo copy restores symbols");
        state.Redo();
        Check(state.GetDocument().layers[0].elements.size() == 3, "redo copy restores reference");
        state.Reset(created);
        state.SelectTouch({5, 0}, 0.1); state.FinishSelection(); state.MoveClick({0, 0});
        Check(state.MoveClick({10, 20}) == MoveResult::Done, "move symbol");
        symbol = As<Group>(state.GetDocument().layers[0].elements.back());
        Check(symbol && symbol->symbol && symbol->symbol->hotspot.x == 13 && symbol->symbol->hotspot.y == 24,
              "move translates hotspot");
        state.Undo();
        state.SelectTouch({3, 4}, 0.1, true); state.FinishSelection(); state.MoveClick({0, 0});
        Check(state.StretchTo({2, 1}) == RotateResult::Done, "stretch symbol hotspot");
        symbol = As<Group>(state.GetDocument().layers[0].elements.back());
        Check(symbol && symbol->symbol && symbol->symbol->hotspot.x == 5 && symbol->symbol->hotspot.y == 5,
              "stretch moves only selected hotspot");
        state.Reset(created);
        Check(state.SelectTouch({5, 0}, 0.1) && state.FinishSelection(), "select symbol for mirror");
        state.MoveClick({0, 0});
        Check(state.MirrorTo({10, 0}) == CopyResult::Done, "mirror symbol");
        copy = As<Group>(state.GetDocument().layers[0].elements.back());
        Check(copy && copy->symbol && copy->symbol->reference == 1 && copy->symbol->hotspot.x == 3 &&
              copy->symbol->hotspot.y == -4, "mirror transforms hotspot and assigns new reference");
        state.Reset(created);
        state.SelectTouch({5, 0}, 0.1); state.FinishSelection(); state.MoveClick({0, 0});
        Check(state.RotateTo({0, 10}) == RotateResult::Done, "rotate symbol");
        symbol = As<Group>(state.GetDocument().layers[0].elements.back());
        Check(symbol && symbol->symbol && std::abs(symbol->symbol->hotspot.x + 4) < 1e-8 &&
              std::abs(symbol->symbol->hotspot.y - 3) < 1e-8, "rotate hotspot");
        state.Reset(created);
        state.SelectTouch({5, 0}, 0.1); state.FinishSelection(); state.MoveClick({0, 0}); state.SetScaleBase({10, 0});
        Check(state.ScaleTo({20, 0}) == RotateResult::Done, "scale symbol");
        symbol = As<Group>(state.GetDocument().layers[0].elements.back());
        Check(symbol && symbol->symbol && symbol->symbol->hotspot.x == 6 && symbol->symbol->hotspot.y == 8,
              "scale hotspot");
        state.Reset(two);
        state.SelectTouch({5, 0}, 0.1); state.FinishSelection();
        auto items = state.SelectedProperties();
        std::get<Group>(items[0].element.shape).symbol->reference = 8;
        Check(state.ApplyProperties(items) == PropertiesResult::Invalid && !state.IsModified(),
              "properties cannot duplicate another reference");
        std::get<Group>(items[0].element.shape).symbol->reference = 9;
        std::get<Group>(items[0].element.shape).symbol->name = "Renamed";
        Check(state.ApplyProperties(items) == PropertiesResult::Done, "properties update symbol metadata");
        state.Undo();
        Check(As<Group>(state.GetDocument().layers[0].elements[0])->symbol->reference == 7,
              "undo metadata changes");
        wxString path = wxFileName::CreateTempFileName("vector2-symbol"), error, svg;
        Document loaded;
        Check(SaveSvg(two, path, error) && LoadSvg(path, loaded, error) &&
              SameElement(two.layers[0].elements[0], loaded.layers[0].elements[0]) &&
              SameElement(two.layers[0].elements[1], loaded.layers[0].elements[1]), "symbol SVG round trip");
        { wxFile file(path); Check(file.ReadAll(&svg), "read symbol SVG"); }
        wxString duplicate = svg;
        Check(duplicate.Replace("v2:symbol-ref=\"8\"", "v2:symbol-ref=\"7\"") == 1, "prepare duplicate fixture");
        { wxFile file(path, wxFile::write); Check(file.Write(duplicate), "write duplicate symbol fixture"); }
        loaded = created;
        Check(!LoadSvg(path, loaded, error) && !error.empty() && loaded.layers[0].elements.size() == 2,
              "duplicate SVG reference rejected without modifying document");
        wxString partial = svg;
        Check(partial.Replace("v2:symbol-ref=\"8\"", "") == 1, "prepare partial metadata fixture");
        { wxFile file(path, wxFile::write); Check(file.Write(partial), "write partial symbol fixture"); }
        Check(!LoadSvg(path, loaded, error) && !error.empty(), "partial symbol metadata rejected");
        wxString nestedSvg = svg;
        const auto start = nestedSvg.find("<g v2:symbol-name=");
        const auto end = start == wxString::npos ? wxString::npos : nestedSvg.find("</g>", start);
        Check(start != wxString::npos && end != wxString::npos, "locate symbol for nested SVG fixture");
        if (start != wxString::npos && end != wxString::npos) {
            nestedSvg.insert(end + 4, "</g>");
            nestedSvg.insert(start, "<g>");
            { wxFile file(path, wxFile::write); Check(file.Write(nestedSvg), "write nested symbol SVG fixture"); }
            Check(!LoadSvg(path, loaded, error) && !error.empty(), "nested symbol SVG rejected");
        }
        Document invalid = created;
        Group wrapper;
        wrapper.children.push_back(invalid.layers[0].elements.back());
        invalid.layers[0].elements.back() = Element{wrapper};
        Check(!SaveSvg(invalid, path, error) && !error.empty(), "nested symbol rejected on save");
        if (!path.empty()) wxRemoveFile(path);
    }

    {
        using namespace vector2;
        Document doc;
        doc.layers[0].elements.push_back(Element{Line{{0, 0}, {10, 0}}});
        Group inner;
        inner.children.push_back(Element{Circle{{20, 20}, 5}});
        Group outer;
        outer.children.push_back(Element{inner});
        outer.children.push_back(Element{Line{{30, 30}, {40, 30}}});
        doc.layers.push_back(Layer{"Top", true, {Element{outer}}});
        DrawingState properties;
        properties.Reset(doc);
        Check(properties.SelectedProperties().empty() && properties.ApplyProperties({}) == PropertiesResult::NotReady,
              "properties require completed selection");
        Check(properties.SelectTouch({5, 0}, 0.1) && properties.SelectTouch({25, 20}, 0.1) && properties.FinishSelection(),
              "select line and nested group for properties");
        auto items = properties.SelectedProperties();
        Check(items.size() == 2 && items[1].layerName == "Top", "property list includes selected layer context");
        Check(properties.ApplyProperties(items) == PropertiesResult::NoChange && !properties.CanUndo(),
              "unchanged properties create no undo entry");
        auto invalid = items;
        std::get<Line>(invalid[0].element.shape).start.x = std::numeric_limits<double>::infinity();
        Check(properties.ApplyProperties(invalid) == PropertiesResult::Invalid && !properties.IsModified(),
              "invalid property edit is atomic");
        invalid = items;
        invalid[0].element = Element{Circle{{0, 0}, 5}};
        Check(properties.ApplyProperties(invalid) == PropertiesResult::Invalid && !properties.IsModified(),
              "property edits cannot replace element types");
        std::get<Line>(items[0].element.shape).end.x = 12;
        auto& changedOuter = std::get<Group>(items[1].element.shape);
        auto& changedInner = std::get<Group>(changedOuter.children[0].shape);
        std::get<Circle>(changedInner.children[0].shape).radius = 7;
        properties.SetLayerVisible(1, false);
        Check(properties.ApplyProperties(items) == PropertiesResult::HiddenLayer && properties.IsModified(),
              "property edits apply atomically to hidden-after-selection nested objects");
        const auto& edited = properties.GetDocument();
        Check(As<Line>(edited.layers[0].elements[0])->end.x == 12 &&
              As<Circle>(As<Group>(As<Group>(edited.layers[1].elements[0])->children[0])->children[0])->radius == 7,
              "property edits preserve layers and nested structure");
        wxString path = wxFileName::CreateTempFileName("vector2-properties"), error;
        Document loaded;
        Check(!path.empty() && SaveSvg(edited, path, error) && LoadSvg(path, loaded, error) &&
              SameElement(loaded.layers[1].elements[0], edited.layers[1].elements[0]), "edited nested properties round-trip SVG");
        if (!path.empty()) wxRemoveFile(path);
        Check(properties.Undo() && !properties.IsModified() && SameElement(properties.GetDocument().layers[0].elements[0], doc.layers[0].elements[0]) &&
              SameElement(properties.GetDocument().layers[1].elements[0], doc.layers[1].elements[0]), "undo restores all properties");
        Check(properties.Redo() && As<Line>(properties.GetDocument().layers[0].elements[0])->end.x == 12,
              "redo reapplies all properties");
    }

    {
        using namespace vector2;
        const auto close = [](const std::optional<Point>& p, double x, double y) {
            return p && std::abs(p->x - x) < 1e-8 && std::abs(p->y - y) < 1e-8;
        };
        Document doc;
        auto& elements = doc.layers[0].elements;
        elements.push_back(Element{Line{{5, 5}, {30, 30}}});
        Check(close(NearestEndpoint(doc, {0, 0}, 10), 5, 5), "nearest includes square corners");
        Check(!NearestEndpoint(doc, {0, 0}, 9.99), "nearest excludes outside square");
        elements.push_back(Element{vector2::Polyline{{{4, 0}, {2, 1}, {20, 20}}}});
        elements.push_back(Element{vector2::Polygon{{{-3, 0}, {-2, -1}, {-4, -4}}}});
        Check(close(NearestEndpoint(doc, {0, 0}, 10), 2, 1), "nearest ranks all vertices by distance");
        Check(close(NearestEndpoint(doc, {-3, 0}, 2), -3, 0), "polygon vertices are endpoints");
        Group inner;
        inner.children.push_back(Element{Line{{0.25, 0.5}, {40, 40}}});
        Group outer;
        outer.children.push_back(Element{inner});
        doc.layers.push_back(Layer{"visible", true, {Element{outer}}});
        doc.layers.push_back(Layer{"hidden", false, {Element{Line{{0, 0}, {1, 0}}}}});
        Check(close(NearestEndpoint(doc, {0, 0}, 10), 0.25, 0.5), "nearest traverses groups but skips hidden layers");
        Document arcs;
        arcs.layers[0].elements.push_back(Element{CentreArc{{0, 0}, {10, 0}, {0, 20}}});
        arcs.layers[0].elements.push_back(Element{ThreePointArc{{30, 0}, {40, 0}, {35, 0}}});
        arcs.layers[0].elements.push_back(Element{Circle{{50, 0}, 5}});
        Text text; text.position = {60, 0};
        arcs.layers[0].elements.push_back(Element{text});
        Check(close(NearestEndpoint(arcs, {0, 10}, 2), 0, 10), "centre arc uses projected drawn endpoint");
        Check(!NearestEndpoint(arcs, {0, 20}, 2), "centre arc direction point is not an endpoint");
        Check(close(NearestEndpoint(arcs, {40, 0}, 2), 40, 0), "collinear three-point arc end is eligible");
        Check(!NearestEndpoint(arcs, {35, 0}, 2) && !NearestEndpoint(arcs, {50, 0}, 2) &&
              !NearestEndpoint(arcs, {60, 0}, 2), "arc middle, circle centre and text anchor are not endpoints");
        Check(!NearestEndpoint(doc, {0, 0}, 0) && !NearestEndpoint(doc, {0, 0}, std::numeric_limits<double>::infinity()) &&
              !NearestEndpoint(doc, {std::numeric_limits<double>::infinity(), 0}, 10), "nearest rejects invalid inputs");
        Check(ValidJumpAreaWidth(10) && !ValidJumpAreaWidth(0) && !ValidJumpAreaWidth(-1) &&
              !ValidJumpAreaWidth(std::numeric_limits<double>::infinity()) &&
              !ValidJumpAreaWidth(std::numeric_limits<double>::quiet_NaN()) &&
              !ValidJumpAreaWidth(std::numeric_limits<double>::denorm_min()), "jump area requires a usable positive finite width");
        Document huge;
        huge.layers[0].elements.push_back(Element{Line{{2, 0}, {1, 0}}});
        Check(close(NearestEndpoint(huge, {0, 0}, std::numeric_limits<double>::max()), 1, 0),
              "nearest ranks small distances in a very large area");
    }

    {
        using namespace vector2;
        const auto midpoint = [](const Document& doc, Point current, double width) {
            return NearestPoint(doc, current, width, NearestKind::Midpoint);
        };
        const auto close = [](const std::optional<Point>& p, double x, double y) {
            return p && std::abs(p->x - x) < 1e-8 && std::abs(p->y - y) < 1e-8;
        };
        Document doc;
        doc.layers[0].elements.push_back(Element{Line{{0, 0}, {10, 10}}});
        Check(close(midpoint(doc, {0, 0}, 10), 5, 5), "midpoint search includes square corners");
        Check(!midpoint(doc, {0, 0}, 9.99), "midpoint search excludes points outside square");
        doc.layers[0].elements.push_back(Element{vector2::Polyline{{{-4, 0}, {0, 0}, {0, 6}}}});
        Check(close(midpoint(doc, {-2, 0}, 1), -2, 0) && close(midpoint(doc, {0, 3}, 1), 0, 3),
              "midpoints include each polyline segment");
        Check(!midpoint(doc, {-2, 3}, 1), "open polyline has no closing edge");
        doc.layers[0].elements.push_back(Element{vector2::Polygon{{{20, 0}, {30, 0}, {30, 10}}}});
        Check(close(midpoint(doc, {25, 5}, 1), 25, 5), "polygon closing edge has a midpoint");
        Group inner;
        inner.children.push_back(Element{Line{{-1, 0}, {1, 0}}});
        Group outer;
        outer.children.push_back(Element{inner});
        doc.layers.push_back(Layer{"visible", true, {Element{outer}}});
        doc.layers.push_back(Layer{"hidden", false, {Element{Line{{-0.1, 0.1}, {0.1, 0.1}}}}});
        Check(close(midpoint(doc, {0, 0.1}, 10), 0, 0), "nearest midpoint searches groups and ignores hidden layers");
        Document curves;
        curves.layers[0].elements.push_back(Element{CentreArc{{0, 0}, {10, 0}, {0, 10}}});
        curves.layers[0].elements.push_back(Element{ThreePointArc{{20, 0}, {30, 0}, {25, 0}}});
        curves.layers[0].elements.push_back(Element{Circle{{40, 0}, 5}});
        Check(!midpoint(curves, {5, 5}, 2) && !midpoint(curves, {25, 0}, 2) && !midpoint(curves, {40, 0}, 2),
              "curves and straight three-point arcs do not provide line midpoints");
        Check(!midpoint(doc, {0, 0}, 0) && !midpoint(doc, {std::numeric_limits<double>::infinity(), 0}, 10),
              "midpoint search rejects invalid inputs");
        const double max = std::numeric_limits<double>::max();
        Document extreme;
        extreme.layers[0].elements.push_back(Element{Line{{max, max}, {max, max}}});
        const auto p = midpoint(extreme, {max, max}, 10);
        Check(p && p->x == max && p->y == max, "midpoint avoids overflow for large coordinates");
    }

    {
        using namespace vector2;
        const auto intersection = [](const Document& doc, Point current, double width) {
            return NearestPoint(doc, current, width, NearestKind::Intersection);
        };
        const auto close = [](const std::optional<Point>& p, double x, double y) {
            return p && std::abs(p->x - x) < 1e-8 && std::abs(p->y - y) < 1e-8;
        };
        Document doc;
        doc.layers[0].elements = {Element{Line{{-5, 5}, {15, 5}}}, Element{Line{{5, -5}, {5, 15}}}};
        Check(close(intersection(doc, {0, 0}, 10), 5, 5), "intersection includes square corner");
        Check(!intersection(doc, {0, 0}, 9.99), "intersection excludes points outside square");
        doc.layers[0].elements.push_back(Element{Line{{2, -5}, {2, 15}}});
        Check(close(intersection(doc, {0, 0}, 12), 2, 5), "intersection selects nearest crossing");
        Document touching;
        touching.layers[0].elements = {Element{Line{{0, 0}, {10, 0}}}, Element{Line{{10, 0}, {10, 10}}}};
        Check(!intersection(touching, {10, 0}, 10), "shared endpoints are not intersections");
        touching.layers[0].elements[1] = Element{Line{{5, 0}, {5, 10}}};
        Check(close(intersection(touching, {5, 0}, 10), 5, 0), "endpoint touching line interior is an intersection");
        touching.layers[0].elements[1] = Element{Line{{5, 0}, {15, 0}}};
        Check(!intersection(touching, {5, 0}, 20), "overlapping collinear segments have no unique intersection");
        touching.layers[0].elements[1] = Element{Line{{11, -1}, {11, 1}}};
        Check(!intersection(touching, {11, 0}, 20), "extended lines do not count as intersections");
        Document oblique;
        oblique.layers[0].elements = {Element{Line{{-20, -20}, {-10, -10}}}, Element{Line{{-20, -10}, {-10, -20}}}};
        Check(close(intersection(oblique, {-15, -15}, 1), -15, -15),
              "oblique segments crossing outside the page are found even when endpoints are outside the area");
        Document paths;
        paths.layers[0].elements.push_back(Element{vector2::Polyline{{{-4, -4}, {4, 4}, {-4, 4}, {4, -4}}}});
        Check(close(intersection(paths, {0, 0}, 2), 0, 0), "self-crossing polyline segments intersect");
        paths.layers[0].elements.clear();
        paths.layers[0].elements.push_back(Element{vector2::Polygon{{{0, 0}, {10, 0}, {10, 10}}}});
        Group inner;
        inner.children.push_back(Element{Line{{0, 5}, {6, 5}}});
        Group outer;
        outer.children.push_back(Element{inner});
        paths.layers.push_back(Layer{"visible", true, {Element{outer}}});
        paths.layers.push_back(Layer{"hidden", false, {Element{Line{{4, 0}, {4, 10}}}}});
        Check(close(intersection(paths, {5, 5}, 2), 5, 5), "polygon closing edge intersects nested visible group");
        paths.layers[1].visible = false;
        Check(!intersection(paths, {5, 5}, 2), "hidden segments are excluded");
        Document curves;
        curves.layers[0].elements = {Element{Line{{-10, 0}, {10, 0}}}, Element{Circle{{0, 0}, 5}},
                                     Element{CentreArc{{0, 0}, {5, 0}, {0, 5}}},
                                     Element{ThreePointArc{{0, -5}, {0, 5}, {0, 1}}}};
        Check(!intersection(curves, {0, 0}, 2) && !intersection(curves, {5, 0}, 2),
              "circles and arcs, including straight three-point arcs, are not considered");
        Check(!intersection(doc, {0, 0}, 0) && !intersection(doc, {std::numeric_limits<double>::infinity(), 0}, 10),
              "intersection rejects invalid search inputs");
    }

    {
        using namespace vector2;
        const auto nearest = [](const Document& doc, Point current, double width, NearestKind kind) {
            return NearestPoint(doc, current, width, kind);
        };
        const auto close = [](const std::optional<Point>& p, double x, double y) {
            return p && std::abs(p->x - x) < 1e-8 && std::abs(p->y - y) < 1e-8;
        };
        Document circle;
        circle.layers[0].elements.push_back(Element{Circle{{2.25, 3.5}, 10}});
        Check(close(nearest(circle, {-2.75, -1.5}, 10, NearestKind::Centre), 2.25, 3.5),
              "circle centre on jump square corner is included");
        Check(!nearest(circle, {-2.75, -1.5}, 9.99, NearestKind::Centre), "centre outside square is excluded");
        for (const Point p : {Point{12.25, 3.5}, Point{2.25, 13.5}, Point{-7.75, 3.5}, Point{2.25, -6.5}}) {
            const auto result = nearest(circle, p, 1, NearestKind::Quadrant);
            Check(result && result->x == p.x && result->y == p.y, "circle has exact cardinal quadrant coordinates");
        }
        Check(close(nearest(circle, {11, 4}, 10, NearestKind::Quadrant), 12.25, 3.5), "nearest quadrant is selected");
        circle.layers[0].elements.push_back(Element{Circle{{4, 3.5}, 2}});
        Check(close(nearest(circle, {4.1, 3.5}, 10, NearestKind::Centre), 4, 3.5) &&
              close(nearest(circle, {6.1, 3.5}, 10, NearestKind::Quadrant), 6, 3.5),
              "nearest centre and quadrant are ranked across circles");
        Document arcs;
        arcs.layers[0].elements.push_back(Element{CentreArc{{0, 0}, {10, 0}, {0, 20}}});
        Check(close(nearest(arcs, {0, 0}, 1, NearestKind::Centre), 0, 0), "centre arc centre is available");
        Check(close(nearest(arcs, {10, 0}, 1, NearestKind::Quadrant), 10, 0) &&
              close(nearest(arcs, {0, 10}, 1, NearestKind::Quadrant), 0, 10), "arc endpoint quadrants are included");
        Check(!nearest(arcs, {-10, 0}, 1, NearestKind::Quadrant) &&
              !nearest(arcs, {0, -10}, 1, NearestKind::Quadrant), "quadrants outside centre arc are excluded");
        arcs.layers[0].elements = {Element{CentreArc{{0, 0}, {1, -1}, {1, 1}}}};
        Check(close(nearest(arcs, {std::sqrt(2.0), 0}, 0.1, NearestKind::Quadrant), std::sqrt(2.0), 0),
              "quadrant inside arc crossing zero angle is included");
        arcs.layers[0].elements = {Element{ThreePointArc{{10, 0}, {-10, 0}, {0, -10}}}};
        Check(close(nearest(arcs, {0, 0}, 1, NearestKind::Centre), 0, 0), "three-point arc centre is computed");
        Check(close(nearest(arcs, {0, -10}, 1, NearestKind::Quadrant), 0, -10) &&
              !nearest(arcs, {0, 10}, 1, NearestKind::Quadrant), "quadrant follows reverse arc sweep");
        arcs.layers[0].elements = {Element{ThreePointArc{{-10, 0}, {10, 0}, {0, 0}}}};
        Check(!nearest(arcs, {0, 0}, 2, NearestKind::Centre) && !nearest(arcs, {10, 0}, 2, NearestKind::Quadrant),
              "collinear three-point arcs have no centre or quadrants");
        Document grouped;
        Group inner;
        inner.children.push_back(Element{Circle{{-20, -20}, 3}});
        Group outer;
        outer.children.push_back(Element{inner});
        grouped.layers[0].elements.push_back(Element{outer});
        grouped.layers.push_back(Layer{"hidden", false, {Element{Circle{{-19, -20}, 4}}}});
        Check(close(nearest(grouped, {-19, -20}, 10, NearestKind::Centre), -20, -20) &&
              close(nearest(grouped, {-17, -20}, 2, NearestKind::Quadrant), -17, -20),
              "nearest centre and quadrant search nested visible groups outside the page");
        grouped.layers[0].visible = false;
        Check(!nearest(grouped, {-19, -20}, 10, NearestKind::Centre), "hidden circles are excluded");
        Document noncurves;
        noncurves.layers[0].elements.push_back(Element{Line{{0, 0}, {10, 0}}});
        Check(!nearest(noncurves, {0, 0}, 10, NearestKind::Centre) &&
              !nearest(noncurves, {0, 0}, 10, NearestKind::Quadrant), "lines do not offer centres or quadrants");
        Check(!nearest(circle, {0, 0}, 0, NearestKind::Centre) &&
              !nearest(circle, {std::numeric_limits<double>::infinity(), 0}, 10, NearestKind::Quadrant),
              "centre and quadrant reject invalid search inputs");
    }

    {
        using namespace vector2;
        const auto perpendicular = [](const Document& doc, Point current, double width, std::optional<Point> last) {
            return NearestPoint(doc, current, width, NearestKind::Perpendicular, last);
        };
        const auto close = [](const std::optional<Point>& p, double x, double y) {
            return p && std::abs(p->x - x) < 1e-8 && std::abs(p->y - y) < 1e-8;
        };
        Document lines;
        lines.layers[0].elements.push_back(Element{Line{{0, 0}, {10, 0}}});
        Check(close(perpendicular(lines, {5, 0}, 2, Point{5, 7}), 5, 0), "perpendicular projects to line segment");
        Check(close(perpendicular(lines, {0, 0}, 2, Point{0, 7}), 0, 0), "perpendicular includes segment endpoints");
        Check(!perpendicular(lines, {10, 0}, 10, Point{11, 7}), "perpendicular excludes line extensions");
        Check(close(perpendicular(lines, {0, -5}, 10, Point{5, 7}), 5, 0) &&
              !perpendicular(lines, {0, -5}, 9.99, Point{5, 7}), "perpendicular uses inclusive square area");
        lines.layers[0].elements = {Element{vector2::Polyline{{{-10, 0}, {0, 0}, {0, 10}}}},
                                   Element{vector2::Polygon{{{20, 0}, {30, 0}, {30, 10}}}}};
        Check(close(perpendicular(lines, {-5, 0}, 2, Point{-5, 4}), -5, 0) &&
              close(perpendicular(lines, {0, 4}, 2, Point{-5, 4}), 0, 4), "perpendicular searches polyline segments");
        Check(close(perpendicular(lines, {25, 5}, 2, Point{20, 10}), 25, 5), "perpendicular searches polygon closing edge");
        Document circle;
        circle.layers[0].elements.push_back(Element{Circle{{10, 20}, 5}});
        Check(close(perpendicular(circle, {15, 20}, 2, Point{30, 20}), 15, 20) &&
              close(perpendicular(circle, {5, 20}, 2, Point{30, 20}), 5, 20), "circle normals include both sides of translated centre");
        Check(close(perpendicular(circle, {5, 20}, 2, Point{12, 20}), 5, 20), "circle normals work from inside");
        Check(close(perpendicular(circle, {13, 24}, 2, Point{16, 28}), 13, 24), "circle normal uses radial direction");
        Check(close(perpendicular(circle, {7, 20}, 30, Point{30, 20}), 5, 20),
              "nearest normal is chosen by current point rather than distance from last");
        Check(!perpendicular(circle, {15, 20}, 2, Point{10, 20}), "normal from circle centre is undefined");
        circle.layers[0].elements.push_back(Element{Line{{9, 21}, {11, 21}}});
        Check(close(perpendicular(circle, {10, 21}, 2, Point{10, 20}), 10, 21),
              "undefined circle normal does not prevent other valid targets");
        Document arcs;
        arcs.layers[0].elements.push_back(Element{CentreArc{{0, 0}, {10, 0}, {0, 10}}});
        Check(close(perpendicular(arcs, {10, 0}, 2, Point{20, 0}), 10, 0), "perpendicular includes arc endpoint");
        Check(!perpendicular(arcs, {-10, 0}, 2, Point{20, 0}), "perpendicular excludes normal outside arc sweep");
        arcs.layers[0].elements = {Element{ThreePointArc{{10, 0}, {-10, 0}, {0, -10}}}};
        Check(close(perpendicular(arcs, {0, -10}, 2, Point{0, 20}), 0, -10) &&
              !perpendicular(arcs, {0, 10}, 2, Point{0, 20}), "normal respects reverse three-point arc sweep");
        arcs.layers[0].elements = {Element{ThreePointArc{{-10, 0}, {10, 0}, {0, 0}}}};
        Check(close(perpendicular(arcs, {5, 0}, 2, Point{5, 5}), 5, 0), "straight three-point arc projects to drawn segments");
        Document grouped;
        Group inner;
        inner.children.push_back(Element{Line{{-30, -20}, {-10, -20}}});
        Group outer;
        outer.children.push_back(Element{inner});
        grouped.layers[0].elements.push_back(Element{outer});
        grouped.layers.push_back(Layer{"hidden", false, {Element{Line{{-30, -19}, {-10, -19}}}}});
        Check(close(perpendicular(grouped, {-20, -19}, 10, Point{-20, -10}), -20, -20), "normal searches visible nested groups outside page");
        grouped.layers[0].visible = false;
        Check(!perpendicular(grouped, {-20, -19}, 10, Point{-20, -10}), "normal excludes hidden layers");
        Check(!perpendicular(lines, {0, 0}, 10, {}) && !perpendicular(lines, {0, 0}, 0, Point{1, 1}) &&
              !perpendicular(lines, {0, 0}, 10, Point{std::numeric_limits<double>::infinity(), 0}), "normal requires valid last point and area");
    }

    {
        using namespace vector2;
        const auto tangent = [](const Document& doc, Point current, double width, std::optional<Point> last) {
            return NearestPoint(doc, current, width, NearestKind::Tangent, last);
        };
        const auto close = [](const std::optional<Point>& p, double x, double y) {
            return p && std::abs(p->x - x) < 1e-8 && std::abs(p->y - y) < 1e-8;
        };
        Document circle;
        circle.layers[0].elements.push_back(Element{Circle{{10, 20}, 5}});
        const double tx = 10 + 25.0 / 13, ty = 60.0 / 13;
        Check(close(tangent(circle, {tx, 20 + ty}, 2, Point{23, 20}), tx, 20 + ty) &&
              close(tangent(circle, {tx, 20 - ty}, 2, Point{23, 20}), tx, 20 - ty),
              "both tangent points of translated circle are selectable");
        Check(close(tangent(circle, {tx, 20 - ty}, 30, Point{23, 20}), tx, 20 - ty),
              "tangent selects closest point to current rather than last");
        const Point rotatedLast{16, 28};
        const auto rotated = tangent(circle, {10, 25}, 30, rotatedLast);
        Check(rotated && std::abs(std::hypot(rotated->x - 10, rotated->y - 20) - 5) < 1e-8 &&
              std::abs((rotated->x - 10) * (rotatedLast.x - rotated->x) +
                       (rotated->y - 20) * (rotatedLast.y - rotated->y)) < 1e-8,
              "oblique tangent lies on circle and meets its radius at right angles");
        Check(close(tangent(circle, {15, 20}, 2, Point{15, 20}), 15, 20) &&
              close(tangent(circle, {13, 24}, 2, Point{13, 24}), 13, 24), "last on circle has one contact point");
        Check(!tangent(circle, {15, 20}, 20, Point{14, 20}) && !tangent(circle, {15, 20}, 20, Point{10, 20}),
              "last inside circle has no tangent");
        Check(!tangent(circle, {tx + 2, 20 + ty}, 1, Point{23, 20}) &&
              !tangent(circle, {tx, 20 + ty}, 2, {}) &&
              !tangent(circle, {tx, 20 + ty}, 0, Point{23, 20}) &&
              !tangent(circle, {tx, 20 + ty}, 2, Point{std::numeric_limits<double>::infinity(), 0}),
              "tangent respects jump area and rejects missing or invalid last");
        Document arcs;
        arcs.layers[0].elements.push_back(Element{CentreArc{{0, 0}, {5, 0}, {0, 5}}});
        Check(close(tangent(arcs, {25.0 / 13, 60.0 / 13}, 1, Point{13, 0}), 25.0 / 13, 60.0 / 13) &&
              !tangent(arcs, {25.0 / 13, -60.0 / 13}, 1, Point{13, 0}), "centre arc restricts tangents to its sweep");
        Check(close(tangent(arcs, {5, 0}, 1, Point{5, 0}), 5, 0), "tangent at arc endpoint is included");
        arcs.layers[0].elements = {Element{ThreePointArc{{5, 0}, {-5, 0}, {0, -5}}}};
        Check(close(tangent(arcs, {25.0 / 13, -60.0 / 13}, 1, Point{13, 0}), 25.0 / 13, -60.0 / 13) &&
              !tangent(arcs, {25.0 / 13, 60.0 / 13}, 1, Point{13, 0}), "three-point arc respects reverse sweep");
        arcs.layers[0].elements = {Element{ThreePointArc{{-5, 0}, {5, 0}, {0, 0}}}};
        Check(!tangent(arcs, {0, 0}, 20, Point{13, 0}), "collinear three-point arc has no circular tangent");
        Document grouped;
        Group inner;
        inner.children.push_back(Element{Circle{{-20, -20}, 5}});
        Group outer;
        outer.children.push_back(Element{inner});
        grouped.layers[0].elements.push_back(Element{outer});
        grouped.layers.push_back(Layer{"hidden", false, {Element{Circle{{-19, -20}, 5}}}});
        Check(close(tangent(grouped, {-20 + 25.0 / 13, -20 + 60.0 / 13}, 2, Point{-7, -20}),
                    -20 + 25.0 / 13, -20 + 60.0 / 13), "tangent searches nested visible groups outside page");
        grouped.layers[0].visible = false;
        Check(!tangent(grouped, {-20 + 25.0 / 13, -20 + 60.0 / 13}, 0.1, Point{-7, -20}),
              "tangent ignores hidden layers");
        Document line;
        line.layers[0].elements.push_back(Element{Line{{0, 0}, {10, 0}}});
        Check(!tangent(line, {5, 0}, 20, Point{5, 10}), "lines have no circular tangent targets");
    }

    vector2::DrawingState state;
    Check(!state.IsModified(), "new document is clean");
    Check(state.ConfirmPoint({10, 20}), "accept start point");
    Check(!state.IsModified() && state.PendingPoint().has_value(), "start is only a preview");
    Check(!state.ConfirmPoint({10, 20}), "reject zero-length line");
    Check(state.ConfirmPoint({30, 40}), "accept endpoint");
    Check(Lines(state) == 1 && state.IsModified(), "commit line and mark dirty");
    Check(state.LastPoint() && state.LastPoint()->x == 30, "remember endpoint");
    state.MarkSaved();
    state.Undo();
    Check(Lines(state) == 0 && state.IsModified(), "undo saved line");
    state.Redo();
    Check(Lines(state) == 1 && !state.IsModified(), "redo reaches saved state");
    state.Undo();
    state.ConfirmPoint({1, 2});
    state.ConfirmPoint({3, 4});
    Check(!state.CanRedo() && state.IsModified(), "new edit invalidates saved redo branch");
    state.ConfirmPoint({5, 6});
    state.Cancel();
    Check(!state.PendingPoint() && state.LastPoint()->x == 5, "cancel retains last confirmed position");

    state.MarkSaved();
    Check(state.ConfirmPolylinePoint({10, 20}), "accept polyline start");
    Check(!state.FinishPolyline() && !state.IsModified(), "one-point polyline cannot finish or modify document");
    Check(!state.ConfirmPolylinePoint({10, 20}), "reject duplicate consecutive polyline point");
    Check(state.ConfirmPolylinePoint({20, 30}) && state.ConfirmPolylinePoint({40, 50}), "accept polyline vertices");
    Check(Polylines(state) == 0 && !state.IsModified(), "polyline remains a preview until finished");
    Check(state.FinishPolyline() && Polylines(state) == 1 && state.IsModified(), "finish one polyline");
    Check(PolylineAt(state.GetDocument(), 1) && PolylineAt(state.GetDocument(), 1)->points.size() == 3 && state.LastPoint()->x == 40, "retain all vertices and last point");
    state.Undo();
    Check(Polylines(state) == 0 && !state.IsModified() && Lines(state) == 1, "undo whole polyline, preserving line");
    state.Redo();
    Check(Polylines(state) == 1 && PolylineAt(state.GetDocument(), 1)->points.size() == 3, "redo whole polyline");
    state.MarkSaved();
    state.Undo();
    state.ConfirmPolylinePoint({1, 1});
    state.ConfirmPolylinePoint({2, 2});
    state.FinishPolyline();
    Check(!state.CanRedo() && state.IsModified(), "polyline invalidates saved redo branch");
    state.ConfirmPolylinePoint({3, 3});
    state.Cancel();
    Check(state.PendingPolyline().empty() && state.LastPoint()->x == 3, "cancel polyline retains last point");

    {
        vector2::DrawingState polygon;
        Check(polygon.ConfirmPolylinePoint({0, 0}) && !polygon.FinishPolyline(true) && !polygon.IsModified(),
              "polygon requires two points and remains pending");
        Check(polygon.ConfirmPolylinePoint({20, 0}) && polygon.ConfirmPolylinePoint({20, 20}), "add polygon vertices");
        polygon.SetLayerVisible(0, false);
        Check(!polygon.FinishPolyline(true) && polygon.PendingPolyline().size() == 3, "hidden layer retains unfinished polygon");
        polygon.SetLayerVisible(0, true);
        Check(polygon.FinishPolyline(true) && vector2::CountOf<vector2::Polygon>(polygon.GetDocument()) == 1,
              "finish polygon as one distinct element");
        const auto* shape = vector2::As<vector2::Polygon>(polygon.GetDocument().layers[0].elements[0]);
        Check(shape && shape->points.size() == 3 && vector2::HitTest(vector2::Element{*shape}, {10, 10}, 0.01),
              "polygon closing edge is selectable without adding a duplicate vertex");
        Check(polygon.SelectTouch({10, 10}, 0.01) && polygon.SelectedPoints().size() == 3 && polygon.FinishSelection(),
              "select the polygon by its closing edge");
        polygon.MoveClick({0, 0}); polygon.MoveClick({2, 3});
        shape = vector2::As<vector2::Polygon>(polygon.GetDocument().layers[0].elements[0]);
        Check(shape && shape->points[0].x == 2 && shape->points[2].y == 23, "move translates all polygon vertices");
        polygon.Undo(); polygon.Undo();
        Check(polygon.GetDocument().layers[0].elements.empty(), "undo removes polygon creation");
        polygon.Redo();
        Check(vector2::CountOf<vector2::Polygon>(polygon.GetDocument()) == 1, "redo restores polygon");
        const vector2::Element element{vector2::Polygon{{{0, 0}, {20, 0}, {20, 20}}}};
        const vector2::Element group{vector2::Group{{element}}};
        Check(vector2::HitTest(group, {10, 10}, 0.01) &&
              vector2::ElementInBox(group, -1, -1, 21, 21, false) &&
              vector2::ElementInBox(group, 19, -1, 21, 1, true) &&
              !vector2::ElementInBox(group, 9, 9, 11, 11, true),
              "grouped polygon obeys vertex-based box selection and closing-edge hit testing");
        vector2::Document groupDoc;
        groupDoc.layers[0].elements = {element, vector2::Element{vector2::Line{{30, 0}, {40, 0}}}};
        vector2::DrawingState grouping;
        grouping.Reset(groupDoc);
        Check(grouping.SelectTouch({10, 10}, 0.01) && grouping.SelectTouch({35, 0}, 0.01) &&
              grouping.FinishSelection() && grouping.GroupSelection() == vector2::GroupResult::Done,
              "group a polygon with another element");
        Check(grouping.SelectTouch({10, 10}, 0.01) && grouping.FinishSelection() &&
              grouping.UngroupSelection() == vector2::GroupResult::Done &&
              vector2::As<vector2::Polygon>(grouping.GetDocument().layers[0].elements[0]), "ungroup preserves polygon type");
        vector2::DrawingState pair;
        Check(pair.ConfirmPolylinePoint({1, 1}) && pair.ConfirmPolylinePoint({2, 2}) && pair.FinishPolyline(true),
              "two-point polygon finishes like a polyline");
        wxString path = wxFileName::CreateTempFileName("vector2-polygon");
        Check(!path.empty(), "create polygon SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document doc;
            doc.layers[0].elements.push_back(group);
            doc.layers[0].elements.push_back(vector2::Element{vector2::Polygon{{{1, 1}, {2, 2}}}});
            vector2::Document loaded;
            Check(vector2::SaveSvg(doc, path, error) && vector2::LoadSvg(path, loaded, error), "round-trip grouped and two-point polygons");
            const auto* restoredGroup = loaded.layers[0].elements.empty() ? nullptr : vector2::As<vector2::Group>(loaded.layers[0].elements[0]);
            const auto* restored = restoredGroup && !restoredGroup->children.empty() ? vector2::As<vector2::Polygon>(restoredGroup->children[0]) : nullptr;
            Check(restored && restored->points.size() == 3 && vector2::HitTest(restoredGroup->children[0], {10, 10}, 0.01),
                  "SVG preserves grouped polygon vertices and closure");
            wxString svg;
            wxFile saved(path);
            Check(saved.IsOpened() && saved.ReadAll(&svg), "read polygon SVG");
            saved.Close();
            Check(svg.Contains("<polygon") && svg.Contains("fill=\"none\""), "SVG polygon remains unfilled");
            Check(svg.Replace("0,0 20,0 20,20", "0,0", false) == 1, "make polygon invalid");
            wxFile bad(path, wxFile::write);
            Check(bad.IsOpened() && bad.Write(svg), "write invalid polygon SVG");
            bad.Close();
            Check(!vector2::LoadSvg(path, loaded, error) && !error.empty(), "reject one-point SVG polygon");
            doc.layers[0].elements.push_back(vector2::Element{vector2::Polygon{{{0, 0}, {1, std::numeric_limits<double>::infinity()}}}});
            Check(!vector2::SaveSvg(doc, path, error) && !error.empty(), "reject non-finite polygon on save");
            Check(wxRemoveFile(path), "remove polygon SVG fixture");
        }
    }

    {
        const vector2::Point oppositeCorners[] = {{20, 30}, {-20, 30}, {-20, -30}, {20, -30}};
        for (const auto& opposite : oppositeCorners) {
            vector2::DrawingState box;
            Check(box.ConfirmBoxPoint({0, 0}) && !box.IsModified(), "first box corner starts a preview");
            Check(box.ConfirmBoxPoint(opposite) && box.GetDocument().layers[0].elements.size() == 1,
                  "opposite corner completes box in any direction");
            const auto* shape = vector2::As<vector2::Polygon>(box.GetDocument().layers[0].elements[0]);
            Check(shape && shape->points.size() == 4 && shape->points[0].x == 0 && shape->points[0].y == 0 &&
                  shape->points[1].x == opposite.x && shape->points[1].y == 0 &&
                  shape->points[2].x == opposite.x && shape->points[2].y == opposite.y &&
                  shape->points[3].x == 0 && shape->points[3].y == opposite.y,
                  "box is a polygon with four ordered corners");
            Check(box.LastPoint() && box.LastPoint()->x == opposite.x && box.LastPoint()->y == opposite.y,
                  "box records the opposite corner as the last point");
            Check(box.SelectTouch({0, opposite.y / 2}, 0.01) && box.SelectedPoints().size() == 4 && box.FinishSelection(),
                  "select box polygon on closing edge");
            box.MoveClick({0, 0}); box.MoveClick({2, 3});
            shape = vector2::As<vector2::Polygon>(box.GetDocument().layers[0].elements[0]);
            Check(shape && shape->points[0].x == 2 && shape->points[2].y == opposite.y + 3,
                  "move translates box as a polygon");
            box.Undo(); box.Undo();
            Check(box.GetDocument().layers[0].elements.empty(), "undo removes box in one creation step");
            box.Redo();
            Check(vector2::CountOf<vector2::Polygon>(box.GetDocument()) == 1, "redo restores box polygon");
        }
        vector2::DrawingState box;
        Check(!box.ConfirmBoxPoint({std::numeric_limits<double>::infinity(), 0}) && !box.PendingPoint(),
              "reject non-finite first corner");
        Check(box.AddLayer("Boxes") && box.ConfirmBoxPoint({10, 20}), "begin box on active layer");
        box.SetActiveLayer(0);
        Check(!box.ConfirmBoxPoint({10, 30}) && !box.ConfirmBoxPoint({20, 20}) &&
              !box.ConfirmBoxPoint({20, std::numeric_limits<double>::infinity()}) && box.PendingPoint(),
              "zero width, zero height and non-finite corners keep box pending");
        box.SetLayerVisible(1, false);
        Check(!box.ConfirmBoxPoint({30, 40}) && box.PendingPoint(), "hidden initial layer blocks box completion");
        box.SetLayerVisible(1, true);
        Check(box.ConfirmBoxPoint({30, 40}) && box.GetDocument().layers[0].elements.empty() &&
              vector2::CountOf<vector2::Polygon>(box.GetDocument().layers[1].elements) == 1,
              "box completes on its original layer");
        const auto& boxElement = box.GetDocument().layers[1].elements[0];
        Check(vector2::ElementInBox(boxElement, 9, 19, 31, 41, false) &&
              !vector2::ElementInBox(boxElement, 9, 19, 15, 25, false) &&
              vector2::ElementInBox(boxElement, 9, 19, 15, 25, true),
              "box uses polygon window and crossing selection");
        vector2::Document groupDoc;
        groupDoc.layers[0].elements = {boxElement, vector2::Element{vector2::Line{{50, 20}, {60, 20}}}};
        vector2::DrawingState grouping;
        grouping.Reset(groupDoc);
        Check(grouping.SelectTouch({10, 30}, 0.01) && grouping.SelectTouch({55, 20}, 0.01) &&
              grouping.FinishSelection() && grouping.GroupSelection() == vector2::GroupResult::Done,
              "box polygon can be grouped");
        Check(grouping.SelectTouch({10, 30}, 0.01) && grouping.FinishSelection() &&
              grouping.UngroupSelection() == vector2::GroupResult::Done &&
              vector2::As<vector2::Polygon>(grouping.GetDocument().layers[0].elements[0]),
              "ungroup preserves box polygon");
        wxString path = wxFileName::CreateTempFileName("vector2-box");
        Check(!path.empty(), "create box SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document loaded;
            Check(vector2::SaveSvg(box.GetDocument(), path, error) && vector2::LoadSvg(path, loaded, error),
                  "round-trip box polygon in SVG");
            const auto* shape = loaded.layers.size() > 1 && !loaded.layers[1].elements.empty()
                ? vector2::As<vector2::Polygon>(loaded.layers[1].elements[0]) : nullptr;
            Check(shape && shape->points.size() == 4 && shape->points[2].x == 30 && shape->points[2].y == 40,
                  "SVG preserves box as ordinary polygon");
            wxString svg;
            wxFile saved(path);
            Check(saved.IsOpened() && saved.ReadAll(&svg), "read box SVG");
            saved.Close();
            Check(svg.Contains("<polygon") && svg.Contains("10,20 30,20 30,40 10,40"),
                  "SVG box uses polygon representation");
            Check(wxRemoveFile(path), "remove box SVG fixture");
        }
        Check(box.ConfirmBoxPoint({1, 2}), "begin another box");
        box.Cancel();
        Check(!box.PendingPoint(), "cancel discards box preview");
    }

    {
        vector2::DrawingState layers;
        layers.MarkSaved();
        Check(layers.AddLayer("Notes") && layers.GetDocument().layers.size() == 2 && layers.ActiveLayer() == 1 &&
              layers.IsModified(), "add layer makes it active and modifies");
        Check(!layers.AddLayer("Notes") && !layers.AddLayer(""), "reject duplicate or empty layer name");
        Check(layers.ConfirmPoint({0, 0}) && layers.ConfirmPoint({10, 0}) &&
              vector2::CountOf<vector2::Line>(layers.GetDocument().layers[1].elements) == 1, "draw into active layer");

        // The layer is fixed at the first point, so visibility and active layer changes mid-draw are safe.
        layers.ConfirmPoint({20, 0});
        layers.SetActiveLayer(0);
        layers.SetLayerVisible(1, false);
        Check(layers.PendingPoint() && layers.DrawingLayer() == 1 && layers.DrawingLayerHidden(), "pending element keeps its layer");
        Check(!layers.ConfirmPoint({30, 0}) && layers.PendingPoint(), "hidden layer blocks commit but keeps the preview");
        layers.SetLayerVisible(1, true);
        Check(layers.ConfirmPoint({30, 0}) && vector2::CountOf<vector2::Line>(layers.GetDocument().layers[1].elements) == 2 &&
              vector2::CountOf<vector2::Line>(layers.GetDocument().layers[0].elements) == 0, "commit goes to the layer the element started on");

        layers.MarkSaved();
        layers.SetLayerVisible(1, false);
        Check(!layers.IsModified(), "visibility is not a modification");
        layers.SetActiveLayer(0);
        Check(layers.ConfirmPoint({0, 5}), "visible active layer accepts a line start");
        layers.Cancel();
        Check(layers.ConfirmPolylinePoint({1, 1}), "visible active layer accepts a polyline start");
        layers.Cancel();
        layers.SetActiveLayer(1);
        Check(!layers.ConfirmPoint({0, 5}) && !layers.ConfirmPolylinePoint({1, 1}) && !layers.PendingPoint(),
              "cannot start drawing on a hidden layer");
        Check(layers.Undo() && vector2::CountOf<vector2::Line>(layers.GetDocument().layers[1].elements) == 1,
              "undo on a hidden layer reports it");
        Check(layers.Redo(), "redo on a hidden layer reports it");
        layers.SetLayerVisible(1, true);

        Check(layers.RenameLayer(1, "Walls") && layers.GetDocument().layers[1].name == "Walls", "rename layer");
        Check(!layers.RenameLayer(1, "Layer 1"), "reject renaming onto an existing name");
        Check(layers.MoveLayer(1, 0) && layers.GetDocument().layers[0].name == "Walls" && layers.ActiveLayer() == 0,
              "move layer; active layer follows it");
        Check(layers.RemoveLayer(0) && layers.GetDocument().layers.size() == 1 && !layers.RemoveLayer(0),
              "delete layer but never the last one");
        Check(layers.GetDocument().layers[0].name == "Layer 1" && layers.ActiveLayer() == 0, "active layer stays valid after delete");
        layers.Undo();
        Check(layers.GetDocument().layers.size() == 2 && layers.GetDocument().layers[0].name == "Walls" &&
              vector2::CountOf<vector2::Line>(layers.GetDocument().layers[0].elements) == 2, "undo delete restores layer and its elements");
        layers.Undo();
        Check(layers.GetDocument().layers[1].name == "Walls", "undo move");
        layers.Undo();
        Check(layers.GetDocument().layers[1].name == "Notes", "undo rename");
        while (layers.CanUndo()) layers.Undo();
        Check(layers.GetDocument().layers.size() == 1 && !layers.CanUndo() && layers.CanRedo(), "undo all layer edits");
        while (layers.CanRedo()) layers.Redo();
        Check(layers.GetDocument().layers.size() == 1 && vector2::CountOf<vector2::Line>(layers.GetDocument()) == 0,
              "redo all layer edits");
    }

    {
        using vector2::MoveResult;
        using vector2::MoveStage;
        auto line = [](const vector2::DrawingState& s, std::size_t layer, std::size_t index) {
            return std::get<vector2::Line>(s.GetDocument().layers[layer].elements[index].shape);
        };
        auto makeState = [] {
            vector2::DrawingState s;
            s.ConfirmPoint({0, 0}); s.ConfirmPoint({10, 0});   // A
            s.ConfirmPoint({10, 5}); s.ConfirmPoint({10, 15}); // B
            s.MarkSaved();
            return s;
        };

        // Window (drag right): only fully contained elements move, as a whole.
        vector2::DrawingState win = makeState();
        Check(win.GetMoveStage() == MoveStage::BoxFirst, "move starts at the first box corner");
        Check(win.MoveClick({-1, -1}) == MoveResult::Accepted && win.GetMoveStage() == MoveStage::BoxSecond, "first corner");
        Check(win.MoveClick({-1, 3}) == MoveResult::Rejected, "reject a zero-width box");
        Check(win.MoveClick({11, 1}) == MoveResult::Accepted && win.GetMoveStage() == MoveStage::From, "window box accepted");
        Check(win.SelectedPoints().size() == 2, "window selects only fully contained elements");
        Check(win.MoveClick({0, 0}) == MoveResult::Accepted && win.GetMoveStage() == MoveStage::To, "from point");
        Check(win.MoveClick({0, 0}) == MoveResult::Rejected, "reject a zero-length move");
        Check(!win.IsModified(), "selection alone does not modify the document");
        Check(win.MoveClick({0.1, 5}) == MoveResult::Done && win.GetMoveStage() == MoveStage::BoxFirst, "move completes");
        Check(win.IsModified() && line(win, 0, 0).start.y == 5 && line(win, 0, 0).end.x == 10.1 &&
              line(win, 0, 1).start.x == 10, "window move translates whole elements only");
        win.Undo();
        Check(!win.IsModified() && line(win, 0, 0).start.x == 0 && line(win, 0, 0).end.x == 10 && line(win, 0, 0).end.y == 0,
              "undo restores exact coordinates");
        win.Redo();
        Check(line(win, 0, 0).end.x == 10.1, "redo repeats the move");

        // Crossing (drag left): an element with any point inside moves as a whole.
        vector2::DrawingState cross = makeState();
        cross.MoveClick({11, 1});
        Check(cross.MoveClick({5, -1}) == MoveResult::Accepted && cross.SelectedPoints().size() == 2, "crossing selects the whole line");
        const auto preview = cross.MovedPreview({0, 3});
        const auto* previewLine = preview.empty() ? nullptr : vector2::As<vector2::Line>(preview[0]);
        Check(preview.size() == 1 && previewLine && previewLine->start.y == 3 && previewLine->end.y == 3,
              "crossing preview translates both endpoints");
        cross.MoveClick({10, 0});
        Check(cross.MoveClick({10, 3}) == MoveResult::Done &&
              line(cross, 0, 0).start.y == 3 && line(cross, 0, 0).end.y == 3 && line(cross, 0, 1).start.y == 5,
              "crossing move translates the whole line and leaves unselected lines alone");
        cross.Undo();
        Check(line(cross, 0, 0).start.y == 0 && line(cross, 0, 0).end.y == 0, "undo crossing move restores both endpoints");
        cross.Redo();
        Check(line(cross, 0, 0).start.y == 3 && line(cross, 0, 0).end.y == 3, "redo crossing move translates both endpoints");

        // A crossing box that takes in a shared endpoint selects both whole elements.
        vector2::DrawingState shared;
        shared.ConfirmPoint({0, 0}); shared.ConfirmPoint({10, 0});
        shared.ConfirmPoint({10, 0}); shared.ConfirmPoint({10, 10});
        shared.MoveClick({12, 2}); shared.MoveClick({8, -2});
        shared.MoveClick({10, 0}); shared.MoveClick({20, 0});
        Check(line(shared, 0, 0).start.x == 10 && line(shared, 0, 0).end.x == 20 &&
              line(shared, 0, 1).start.x == 20 && line(shared, 0, 1).end.x == 20,
              "whole elements sharing an enclosed endpoint move together");

        vector2::DrawingState polyline;
        polyline.ConfirmPolylinePoint({0, 0}); polyline.ConfirmPolylinePoint({10, 0});
        polyline.ConfirmPolylinePoint({20, 10}); polyline.FinishPolyline();
        polyline.MarkSaved();
        polyline.MoveClick({10, 1});
        Check(polyline.MoveClick({9, -1}) == MoveResult::Accepted && polyline.SelectedPoints().size() == 3,
              "crossing selects every polyline point when a vertex is on the box boundary");
        polyline.MoveClick({0, 0}); polyline.MoveClick({5, 5});
        const auto* movedPolyline = PolylineAt(polyline.GetDocument(), 0);
        Check(movedPolyline && movedPolyline->points[0].x == 5 && movedPolyline->points[1].x == 15 &&
              movedPolyline->points[2].x == 25 && movedPolyline->points[2].y == 15,
              "crossing moves the entire polyline without deformation");
        polyline.Undo();
        const auto* restoredPolyline = PolylineAt(polyline.GetDocument(), 0);
        Check(!polyline.IsModified() && restoredPolyline && restoredPolyline->points[0].x == 0 &&
              restoredPolyline->points[1].x == 10 && restoredPolyline->points[2].y == 10,
              "undo restores the entire polyline");
        polyline.Redo();
        movedPolyline = PolylineAt(polyline.GetDocument(), 0);
        Check(movedPolyline && movedPolyline->points[0].x == 5 && movedPolyline->points[2].x == 25,
              "redo translates the entire polyline");

        vector2::DrawingState segment = makeState();
        segment.MoveClick({6, 1});
        Check(segment.MoveClick({4, -1}) == MoveResult::EmptySelection,
              "crossing geometry without an enclosed point does not select the line");

        // Nothing selected, cancel, hidden layers.
        vector2::DrawingState empty = makeState();
        empty.MoveClick({5, -1});
        Check(empty.MoveClick({11, 1}) == MoveResult::EmptySelection && empty.GetMoveStage() == MoveStage::BoxFirst,
              "a window that fully contains nothing selects nothing");
        empty.MoveClick({1, 1});
        empty.Cancel();
        Check(empty.GetMoveStage() == MoveStage::BoxFirst && !empty.BoxStart(), "cancel discards the move");

        vector2::DrawingState hidden = makeState();
        hidden.SetLayerVisible(0, false);
        hidden.MoveClick({-1, -1});
        Check(hidden.MoveClick({11, 1}) == MoveResult::EmptySelection, "hidden layers cannot be selected");
        hidden.SetLayerVisible(0, true);
        hidden.MoveClick({-1, -1});
        hidden.MoveClick({11, 1});
        hidden.SetLayerVisible(0, false);
        Check(hidden.SelectedPoints().size() == 2, "selection is fixed once the box is complete");
        hidden.MoveClick({0, 0});
        Check(hidden.MoveClick({0, 4}) == MoveResult::Done && line(hidden, 0, 0).start.y == 4, "selected elements still move if hidden between steps");

        // Moves apply to the right layer after layer edits.
        vector2::DrawingState layered = makeState();
        layered.AddLayer("Top");
        layered.ConfirmPoint({50, 50}); layered.ConfirmPoint({60, 50});
        layered.MoveClick({49, 49}); layered.MoveClick({61, 51});
        layered.MoveClick({50, 50}); layered.MoveClick({50, 60});
        Check(line(layered, 1, 0).start.y == 60 && line(layered, 0, 0).start.y == 0, "move affects only selected points across layers");
        layered.Undo();
        layered.Undo();
        layered.Undo();
        Check(layered.GetDocument().layers.size() == 1 && line(layered, 0, 1).end.y == 15, "undo through a layer edit");
    }

    {
        using namespace vector2;
        const auto cutter = MakeBreakLine({5, 50}, {5, 51});
        Check(cutter.has_value(), "valid infinite break line");
        const auto check = [&](Element element, std::size_t count, const char* message) {
            std::vector<Element> pieces;
            const auto result = BreakElementGeometry(element, *cutter, pieces);
            Check(result == BreakGeometryResult::Broken && pieces.size() == count, message);
            return pieces;
        };
        auto pieces = check(Element{Line{{0, 0}, {10, 0}}}, 2, "line splits beyond guide endpoints");
        Check(pieces.size() == 2 && As<Line>(pieces[0])->end.x == 5 && As<Line>(pieces[1])->start.x == 5,
              "line pieces meet at intersection");
        pieces = check(Element{vector2::Polyline{{{0, 0}, {5, 1}, {10, 0}, {0, 2}}}}, 3, "polyline splits at vertex and later crossing");
        pieces = check(Element{vector2::Polygon{{{0, 0}, {10, 0}, {10, 10}, {0, 10}}}}, 2, "polygon opens and splits at both crossings");
        Check(pieces.size() == 2 && As<vector2::Polyline>(pieces[0]) && As<vector2::Polyline>(pieces[1]), "broken polygon pieces are open polylines");
        pieces = check(Element{Circle{{5, 0}, 5}}, 2, "circle splits into two centre arcs");
        Check(pieces.size() == 2 && As<CentreArc>(pieces[0]) && As<CentreArc>(pieces[1]), "circle pieces preserve centre arc representation");
        pieces = check(Element{CentreArc{{0, 0}, {10, 0}, {-10, 0}}}, 2, "centre arc is split");
        Check(pieces.size() == 2 && As<CentreArc>(pieces[0]) && As<CentreArc>(pieces[1]), "centre arc type preserved");
        pieces = check(Element{ThreePointArc{{10, 0}, {-10, 0}, {0, 10}}}, 2, "three-point arc is split");
        Check(pieces.size() == 2 && As<ThreePointArc>(pieces[0]) && As<ThreePointArc>(pieces[1]), "three-point arc type preserved");
        pieces = check(Element{ThreePointArc{{-10, 0}, {10, 0}, {0, 10}}}, 2, "counterclockwise three-point arc splits");
        Check(pieces.size() == 2 && Geometry(*As<ThreePointArc>(pieces[0]))->sweep < 0 &&
              Geometry(*As<ThreePointArc>(pieces[1]))->sweep < 0, "three-point arc sweep direction preserved");
        const auto horizontal = MakeBreakLine({-1, 0}, {1, 0});
        std::vector<Element> longArcPieces;
        Check(BreakElementGeometry(Element{CentreArc{{0, 0}, {0, -10}, {-10, -10}}}, *horizontal, longArcPieces) == BreakGeometryResult::Broken &&
              longArcPieces.size() == 3, "long centre arc splits at both circle intersections");
        pieces = check(Element{ThreePointArc{{0, 0}, {10, 0}, {3, 0}}}, 2, "straight three-point arc splits");
        Check(pieces.size() == 2 && As<ThreePointArc>(pieces[0]) && As<ThreePointArc>(pieces[1]), "straight pieces retain arc type");
        std::vector<Element> none;
        Check(BreakElementGeometry(Element{Line{{5, 0}, {10, 0}}}, *cutter, none) == BreakGeometryResult::Unchanged,
              "line endpoint is not split");
        Check(BreakElementGeometry(Element{vector2::Polyline{{{5, 0}, {5, 5}, {5, 10}}}}, *cutter, none) == BreakGeometryResult::Unchanged,
              "a polyline coincident with the cutter is not split");
        const auto tangent = MakeBreakLine({0, 5}, {1, 5});
        Check(BreakElementGeometry(Element{Circle{{0, 0}, 5}}, *tangent, none) == BreakGeometryResult::Unchanged,
              "tangent circle is unchanged");
        Check(BreakElementGeometry(Element{CentreArc{{0, 0}, {5, 0}, {0, 5}}}, *tangent, none) == BreakGeometryResult::Unchanged,
              "arc endpoint intersection does not split");
        Group nested; nested.children.push_back(Element{Line{{0, 5}, {10, 5}}});
        Group outer; outer.children.push_back(Element{nested});
        DrawingState grouped; Document groupDoc; groupDoc.layers[0].elements.push_back(Element{outer}); grouped.Reset(groupDoc);
        Check(!grouped.SelectTouch({5, 5}, 0.1, false, true) &&
              grouped.MoveClick({-1, 0}, false, true) == MoveResult::Accepted &&
              grouped.MoveClick({11, 10}, false, true) == MoveResult::EmptySelection,
              "nested groups cannot be selected by touch or box for break");
        Document document;
        document.layers[0].elements = {Element{Line{{0, 0}, {10, 0}}}, Element{Text{{0, 0}, "A", "Test", 5, 5, 6, 1}}};
        Group group; group.children.push_back(Element{Line{{0, 5}, {10, 5}}});
        document.layers.push_back(Layer{"Top", true, {Element{group}, Element{Circle{{5, 10}, 3}}}});
        DrawingState state; state.Reset(document);
        Check(!state.SelectTouch({2, 5}, 0.1, false, true), "break ignores group members");
        Check(!state.SelectTouch({2, -2}, 0.1, false, true), "break ignores text");
        Check(state.MoveClick({-1, -3}, false, true) == MoveResult::Accepted &&
              state.MoveClick({12, 14}, false, true) == MoveResult::Accepted && state.SelectedPoints().size() == 3,
              "break box selects eligible elements and excludes groups and text");
        Check(state.MoveClick({5, 50}, false, true) == MoveResult::Accepted &&
              state.BreakTo({5, 50}) == BreakResult::InvalidLine && state.GetMoveStage() == MoveStage::To,
              "coincident cutting points are rejected");
        state.SetLayerVisible(1, false);
        Check(state.BreakTo({5, 51}) == BreakResult::HiddenLayer && state.GetDocument().layers[0].elements.size() == 3 &&
              state.GetDocument().layers[1].elements.size() == 3, "break replaces selected shapes on their own layers");
        Check(state.Undo() && !state.IsModified() && state.Redo(), "break is one undoable edit including hidden layer");
        wxString path = wxFileName::CreateTempFileName("vector2-break");
        Check(!path.empty(), "create break SVG fixture");
        if (!path.empty()) {
            wxString error; Document loaded;
            Check(SaveSvg(state.GetDocument(), path, error) && LoadSvg(path, loaded, error) &&
                  loaded.layers[1].elements.size() == 3, "broken shapes round-trip in SVG");
            Check(wxRemoveFile(path), "remove break fixture");
        }
        state.Undo(); state.SetLayerVisible(1, true);
        Check(state.SelectTouch({2, 0}, 0.1, false, true) && state.FinishSelection() &&
              state.MoveClick({20, 0}, false, true) == MoveResult::Accepted &&
              state.BreakTo({20, 1}) == BreakResult::NoIntersection && !state.IsModified(),
              "nonintersecting cutter creates no edit");
    }

    {
        vector2::Document document;
        document.layers[0].elements.push_back(vector2::Element{vector2::Line{{0, 0}, {10, 0}}});
        document.layers[0].elements.push_back(vector2::Element{vector2::Polyline{{{10, 0}, {15, 5}, {20, 0}}}});
        vector2::Group group;
        group.children.push_back(vector2::Element{vector2::Polygon{{{10, 0}, {12, 4}, {8, 4}}}});
        group.children.push_back(vector2::Element{vector2::Circle{{10, 0}, 3}});
        group.children.push_back(vector2::Element{vector2::Text{{10, 0}, "A", "Test Font", 5, 4, 6, 1, false, false}});
        document.layers.push_back(vector2::Layer{"Top", true, {vector2::Element{group}}});
        vector2::DrawingState stretch;
        stretch.Reset(document);
        Check(!stretch.SelectTouch({5, 0}, 0.1, true) && stretch.SelectTouch({10, 0}, 0.1, true) &&
              stretch.SelectedPoints().size() == 5, "touch selects only coincident defining points across groups and layers");
        Check(stretch.FinishSelection() && stretch.MoveClick({0, 0}, true) == vector2::MoveResult::Accepted,
              "point selection proceeds to from and to points");
        const auto preview = stretch.StretchedPreview({2, 3});
        const auto* previewLine = preview.empty() ? nullptr : vector2::As<vector2::Line>(preview[0]);
        Check(preview.size() == 3 && previewLine && previewLine->start.x == 0 && previewLine->end.x == 12 && previewLine->end.y == 3,
              "stretch preview moves only selected points");
        stretch.SetLayerVisible(1, false);
        Check(stretch.VisibleSelectedPoints().size() == 2 && stretch.StretchTo({2, 3}) == vector2::RotateResult::HiddenLayer,
              "stretch hides point markers on hidden layers but still changes their selected points");
        const auto* line = vector2::As<vector2::Line>(stretch.GetDocument().layers[0].elements[0]);
        const auto* polyline = vector2::As<vector2::Polyline>(stretch.GetDocument().layers[0].elements[1]);
        const auto* movedGroup = vector2::As<vector2::Group>(stretch.GetDocument().layers[1].elements[0]);
        const auto* polygon = movedGroup ? vector2::As<vector2::Polygon>(movedGroup->children[0]) : nullptr;
        const auto* circle = movedGroup ? vector2::As<vector2::Circle>(movedGroup->children[1]) : nullptr;
        const auto* text = movedGroup ? vector2::As<vector2::Text>(movedGroup->children[2]) : nullptr;
        Check(line && line->start.x == 0 && line->end.x == 12 && line->end.y == 3 &&
              polyline && polyline->points[0].x == 12 && polyline->points[1].x == 15 &&
              polygon && polygon->points[0].y == 3 && polygon->points[1].y == 4 &&
              circle && circle->centre.x == 12 && circle->radius == 3 && text && text->position.x == 12 && text->size == 5,
              "stretch deforms points within grouped and ungrouped shapes without resizing circles or text");
        Check(stretch.Undo() && !stretch.IsModified() && stretch.Redo(), "stretch undo and redo report hidden layer");
        stretch.Undo();
        stretch.SetLayerVisible(1, true);
        stretch.MoveClick({9, -1}, true);
        Check(stretch.MoveClick({11, 1}, true) == vector2::MoveResult::Accepted && stretch.SelectedPoints().size() == 5,
              "rightward stretch box selects contained points only");
        stretch.Cancel();
        stretch.MoveClick({11, 1}, true);
        Check(stretch.MoveClick({9, -1}, true) == vector2::MoveResult::Accepted && stretch.SelectedPoints().size() == 5,
              "leftward stretch box selects the same points");
        stretch.Cancel();
        stretch.MoveClick({6, -1}, true);
        Check(stretch.MoveClick({4, 1}, true) == vector2::MoveResult::EmptySelection,
              "stretch box crossing a line without containing endpoints selects nothing");
        document.layers[0].elements = {vector2::Element{vector2::CentreArc{{0, 0}, {10, 0}, {0, 10}}}};
        document.layers.resize(1);
        stretch.Reset(document);
        Check(stretch.SelectTouch({10, 0}, 0.1, true) && stretch.FinishSelection() &&
              stretch.MoveClick({0, 0}, true) == vector2::MoveResult::Accepted &&
              stretch.StretchedPreview({-10, 0}).empty() &&
              stretch.StretchTo({-10, 0}) == vector2::RotateResult::InvalidGeometry && !stretch.IsModified() &&
              stretch.GetMoveStage() == vector2::MoveStage::To, "invalid stretched arc is rejected atomically");
        Check(stretch.StretchTo({0, 0}) == vector2::RotateResult::NoChange &&
              stretch.GetMoveStage() == vector2::MoveStage::To, "zero-distance stretch remains pending");
        Check(stretch.StretchTo({0, 5}) == vector2::RotateResult::Done && stretch.IsModified(),
              "valid arc stretch succeeds after rejection");
        wxString path = wxFileName::CreateTempFileName("vector2-stretch");
        Check(!path.empty(), "create stretch SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document loaded;
            Check(vector2::SaveSvg(stretch.GetDocument(), path, error) && vector2::LoadSvg(path, loaded, error) &&
                  vector2::As<vector2::CentreArc>(loaded.layers[0].elements[0]), "stretched arc round-trips through SVG");
            Check(wxRemoveFile(path), "remove stretch SVG fixture");
        }
    }

    {
        vector2::Document document;
        document.layers[0].elements.push_back(vector2::Element{vector2::Line{{10, 0}, {20, 0}}});
        vector2::Group group;
        group.children.push_back(vector2::Element{vector2::CentreArc{{0, 20}, {10, 20}, {0, 30}}});
        group.children.push_back(vector2::Element{vector2::Circle{{20, 20}, 3}});
        group.children.push_back(vector2::Element{vector2::Text{{30, 20}, "hello", "Test Font", 5, 10, 6, 1, false, false}});
        document.layers.push_back(vector2::Layer{"Top", true, {vector2::Element{group}}});
        vector2::DrawingState rotate;
        rotate.Reset(document);
        Check(rotate.RotateTo({1, 0}) == vector2::RotateResult::NotReady, "rotation requires a selection and centre");
        Check(rotate.SelectTouch({15, 0}, 0.1) && rotate.SelectTouch({10, 20}, 0.1) && rotate.FinishSelection() &&
              rotate.MoveClick({0, 0}) == vector2::MoveResult::Accepted, "prepare multi-layer rotation");
        Check(rotate.RotateTo({0, 0}) == vector2::RotateResult::InvalidGeometry &&
              rotate.GetMoveStage() == vector2::MoveStage::To && !rotate.IsModified(), "zero-length guide is rejected");
        const auto rotationPreview = rotate.RotatedPreview({0, 10});
        const auto* previewLine = rotationPreview.empty() ? nullptr : vector2::As<vector2::Line>(rotationPreview[0]);
        Check(rotationPreview.size() == 2 && previewLine && std::abs(previewLine->start.y - 10) < 1e-10,
              "rotation preview uses the same angle and centre as the edit");
        rotate.SetLayerVisible(1, false);
        Check(rotate.RotateTo({0, 10}) == vector2::RotateResult::HiddenLayer && rotate.IsModified(),
              "rotation applies across selected layers and reports hidden layer");
        const auto* line = vector2::As<vector2::Line>(rotate.GetDocument().layers[0].elements[0]);
        const auto* turned = vector2::As<vector2::Group>(rotate.GetDocument().layers[1].elements[0]);
        const auto* arc = turned ? vector2::As<vector2::CentreArc>(turned->children[0]) : nullptr;
        const auto* circle = turned ? vector2::As<vector2::Circle>(turned->children[1]) : nullptr;
        const auto* text = turned ? vector2::As<vector2::Text>(turned->children[2]) : nullptr;
        Check(line && std::abs(line->start.x) < 1e-10 && std::abs(line->start.y - 10) < 1e-10 &&
              arc && std::abs(arc->centre.x + 20) < 1e-10 && vector2::Geometry(*arc) &&
              circle && circle->radius == 3 && text && std::abs(text->angle - vector2::ArcPi / 2) < 1e-10 &&
              std::abs(text->position.x + 20) < 1e-10 && std::abs(text->position.y - 30) < 1e-10,
              "south guide rotates clockwise 90 degrees including arcs, circles, and text");
        if (text) {
            vector2::Element e{*text};
            Check(vector2::HitTest(e, {-20, 35}, 0) && !vector2::HitTest(e, {-20, 45}, 0) &&
                  vector2::ElementInBox(e, -20.5, 34, -19.5, 35, true) &&
                  !vector2::ElementInBox(e, -20.5, 34, -19.5, 35, false) &&
                  vector2::ElementInBox(e, -22, 29, -14, 41, false),
                  "rotated text selection follows its oriented bounds");
        }
        wxString path = wxFileName::CreateTempFileName("vector2-rotate");
        Check(!path.empty(), "create rotated SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document loaded;
            Check(vector2::SaveSvg(rotate.GetDocument(), path, error) && vector2::LoadSvg(path, loaded, error),
                  "rotated text SVG round-trip");
            const auto* loadedGroup = loaded.layers.size() > 1 && !loaded.layers[1].elements.empty()
                ? vector2::As<vector2::Group>(loaded.layers[1].elements[0]) : nullptr;
            const auto* loadedText = loadedGroup && loadedGroup->children.size() > 2
                ? vector2::As<vector2::Text>(loadedGroup->children[2]) : nullptr;
            Check(loadedText && std::abs(loadedText->angle - vector2::ArcPi / 2) < 1e-10,
                  "SVG preserves rotated text angle");
            wxString svg;
            wxFile saved(path);
            Check(saved.IsOpened() && saved.ReadAll(&svg) && svg.Contains("transform=\"rotate("), "SVG exposes text rotation");
            saved.Close();
            Check(svg.Replace("rotate(90 ", "rotate(91 ") == 1, "alter rotated SVG transform");
            wxFile changed(path, wxFile::write);
            Check(changed.IsOpened() && changed.Write(svg), "write inconsistent rotated SVG");
            changed.Close();
            Check(!vector2::LoadSvg(path, loaded, error) && !error.empty(), "reject inconsistent text rotation");
            Check(wxRemoveFile(path), "remove rotated SVG fixture");
        }
        Check(rotate.Undo() && !rotate.IsModified() && rotate.Redo(), "rotation undo and redo report hidden layer");
        rotate.SetLayerVisible(1, true);
        Check(rotate.SelectTouch({-20, 35}, 0.1) && rotate.FinishSelection() &&
              rotate.MoveClick({0, 0}) == vector2::MoveResult::Accepted &&
              rotate.CopyTo({5, 0}) == vector2::CopyResult::Done, "copy a group containing rotated text");
        const auto* copiedGroup = vector2::As<vector2::Group>(rotate.GetDocument().layers[1].elements[1]);
        const auto* copiedText = copiedGroup ? vector2::As<vector2::Text>(copiedGroup->children[2]) : nullptr;
        Check(copiedText && std::abs(copiedText->angle - vector2::ArcPi / 2) < 1e-10 &&
              std::abs(copiedText->position.x + 15) < 1e-10, "copy preserves text orientation");
        rotate.Undo();
        rotate.Undo();
        rotate.SetLayerVisible(1, true);
        Check(rotate.SelectTouch({15, 0}, 0.1) && rotate.FinishSelection() &&
              rotate.MoveClick({0, 0}) == vector2::MoveResult::Accepted &&
              rotate.RotateTo({10, 0}) == vector2::RotateResult::NoChange && !rotate.IsModified(),
              "east is zero rotation and creates no edit");
        Check(rotate.SelectTouch({15, 0}, 0.1) && rotate.FinishSelection() &&
              rotate.MoveClick({0, 0}) == vector2::MoveResult::Accepted &&
              rotate.RotateTo({0, -10}) == vector2::RotateResult::Done, "north guide rotates counterclockwise");
        line = vector2::As<vector2::Line>(rotate.GetDocument().layers[0].elements[0]);
        Check(line && std::abs(line->start.y + 10) < 1e-10, "north guide rotates line upward");
        rotate.Undo();
        Check(rotate.SelectTouch({15, 0}, 0.1) && rotate.FinishSelection() &&
              rotate.MoveClick({0, 0}) == vector2::MoveResult::Accepted, "start rotation before cancel");
        rotate.Cancel();
        Check(!rotate.IsModified() && rotate.GetMoveStage() == vector2::MoveStage::BoxFirst, "cancel rotation without edit");
    }

    {
        vector2::Document document;
        document.layers[0].elements.push_back(vector2::Element{vector2::Line{{10, 0}, {20, 0}}});
        vector2::Group group;
        group.children.push_back(vector2::Element{vector2::CentreArc{{0, 20}, {10, 20}, {0, 30}}});
        group.children.push_back(vector2::Element{vector2::ThreePointArc{{10, 30}, {20, 30}, {15, 35}}});
        group.children.push_back(vector2::Element{vector2::Circle{{30, 20}, 3}});
        group.children.push_back(vector2::Element{vector2::Polygon{{{40, 20}, {42, 20}, {42, 22}}}});
        group.children.push_back(vector2::Element{vector2::Polyline{{{45, 20}, {46, 22}}}});
        group.children.push_back(vector2::Element{vector2::Text{{50, 20}, "Text", "Test Font", 5, 10, 6, 1, true, false, 0.5, true}});
        document.layers.push_back(vector2::Layer{"Top", true, {vector2::Element{group}}});
        vector2::DrawingState scale;
        scale.Reset(document);
        Check(scale.ScaleTo({2, 0}) == vector2::RotateResult::NotReady && !scale.SetScaleBase({1, 0}),
              "scale requires a selection and centre");
        Check(scale.SelectTouch({15, 0}, 0.1) && scale.SelectTouch({10, 20}, 0.1) && scale.FinishSelection() &&
              scale.MoveClick({0, 0}) == vector2::MoveResult::Accepted, "prepare multi-layer scale");
        Check(!scale.SetScaleBase({0, 0}) && !scale.SetScaleBase({std::numeric_limits<double>::infinity(), 0}) &&
              scale.SetScaleBase({10, 0}) && !scale.SetScaleBase({20, 0}), "base must be finite and distinct from centre");
        Check(scale.ScaleTo({0, 0}) == vector2::RotateResult::InvalidGeometry &&
              scale.ScaleTo({std::numeric_limits<double>::infinity(), 0}) == vector2::RotateResult::InvalidGeometry &&
              scale.ScaleBase() && !scale.IsModified(), "invalid scale point retains pending operation");
        const auto preview = scale.ScaledPreview({0, 20});
        const auto* previewLine = preview.empty() ? nullptr : vector2::As<vector2::Line>(preview[0]);
        Check(preview.size() == 2 && previewLine && previewLine->start.x == 20 && previewLine->start.y == 0,
              "preview scales by distance without rotating");
        scale.SetLayerVisible(1, false);
        Check(scale.ScaleTo({0, 20}) == vector2::RotateResult::HiddenLayer && scale.IsModified(),
              "scaling changes selected elements including hidden layers");
        const auto* line = vector2::As<vector2::Line>(scale.GetDocument().layers[0].elements[0]);
        const auto* scaled = vector2::As<vector2::Group>(scale.GetDocument().layers[1].elements[0]);
        const auto* arc = scaled ? vector2::As<vector2::CentreArc>(scaled->children[0]) : nullptr;
        const auto* three = scaled ? vector2::As<vector2::ThreePointArc>(scaled->children[1]) : nullptr;
        const auto* circle = scaled ? vector2::As<vector2::Circle>(scaled->children[2]) : nullptr;
        const auto* polygon = scaled ? vector2::As<vector2::Polygon>(scaled->children[3]) : nullptr;
        const auto* polyline = scaled ? vector2::As<vector2::Polyline>(scaled->children[4]) : nullptr;
        const auto* text = scaled ? vector2::As<vector2::Text>(scaled->children[5]) : nullptr;
        Check(line && line->start.x == 20 && line->end.x == 40 && arc && vector2::Geometry(*arc) &&
              arc->centre.y == 40 && three && three->middle.y == 70 && circle && circle->radius == 6 &&
              polygon && polygon->points[1].x == 84 && polyline && polyline->points[1].y == 44 &&
              text && text->position.x == 100 && text->size == 10 && text->width == 20 && text->height == 12 &&
              text->descent == 2 && text->angle == 0.5 && text->mirrored && text->bold,
              "scale transforms all grouped geometry and preserves text orientation");
        wxString path = wxFileName::CreateTempFileName("vector2-scale");
        Check(!path.empty(), "create scale SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document loaded;
            Check(vector2::SaveSvg(scale.GetDocument(), path, error) && vector2::LoadSvg(path, loaded, error),
                  "scaled geometry round-trips through SVG");
            const auto* loadedGroup = loaded.layers.size() > 1 ? vector2::As<vector2::Group>(loaded.layers[1].elements[0]) : nullptr;
            const auto* loadedText = loadedGroup ? vector2::As<vector2::Text>(loadedGroup->children[5]) : nullptr;
            Check(loadedText && loadedText->size == 10 && loadedText->mirrored, "SVG retains scaled mirrored text");
            Check(wxRemoveFile(path), "remove scale SVG fixture");
        }
        Check(scale.Undo() && !scale.IsModified() && scale.Redo(), "scale is one undoable edit and reports hidden layers");
        scale.Undo();
        scale.SetLayerVisible(1, true);
        Check(scale.SelectTouch({15, 0}, 0.1) && scale.FinishSelection() &&
              scale.MoveClick({0, 0}) == vector2::MoveResult::Accepted && scale.SetScaleBase({10, 0}) &&
              scale.ScaleTo({0, 10}) == vector2::RotateResult::NoChange && !scale.IsModified(), "unit factor makes no edit");
        Check(scale.SelectTouch({15, 0}, 0.1) && scale.FinishSelection() &&
              scale.MoveClick({0, 0}) == vector2::MoveResult::Accepted && scale.SetScaleBase({10, 0}) &&
              scale.ScaleTo({5, 0}) == vector2::RotateResult::Done, "scale down succeeds");
        line = vector2::As<vector2::Line>(scale.GetDocument().layers[0].elements[0]);
        Check(line && line->start.x == 5 && line->end.x == 10, "half scale preserves centre");
        scale.Undo();
        Check(scale.SelectTouch({15, 0}, 0.1) && scale.FinishSelection() &&
              scale.MoveClick({0, 0}) == vector2::MoveResult::Accepted && scale.SetScaleBase({10, 0}) &&
              scale.ScaleTo({1e308, 0}) == vector2::RotateResult::InvalidGeometry && !scale.IsModified(),
              "overflowing geometry is rejected atomically");
        scale.Cancel();
        Check(!scale.ScaleBase() && scale.GetMoveStage() == vector2::MoveStage::BoxFirst, "cancel clears scale state");
    }

    {
        vector2::Document document;
        document.layers[0].elements.push_back(vector2::Element{vector2::Line{{1, 2}, {4, 2}}});
        vector2::Group group;
        group.children.push_back(vector2::Element{vector2::CentreArc{{0, 0}, {10, 0}, {0, 20}}});
        group.children.push_back(vector2::Element{vector2::ThreePointArc{{1, 1}, {3, 1}, {2, 2}}});
        group.children.push_back(vector2::Element{vector2::Circle{{5, 5}, 2}});
        group.children.push_back(vector2::Element{vector2::Polygon{{{2, 2}, {3, 4}, {5, 3}}}});
        group.children.push_back(vector2::Element{vector2::Polyline{{{6, 2}, {7, 4}}}});
        group.children.push_back(vector2::Element{vector2::Text{{12, 4}, "Mirror", "Test Font", 5, 10, 6, 1, false, false, vector2::ArcPi / 4}});
        document.layers.push_back(vector2::Layer{"Top", true, {vector2::Element{group}}});
        vector2::DrawingState mirror;
        mirror.Reset(document);
        Check(mirror.MirrorTo({1, 0}) == vector2::CopyResult::NotReady, "mirror requires selection and first point");
        Check(mirror.SelectTouch({2, 2}, 0.1) && mirror.SelectTouch({10, 0}, 0.1) && mirror.FinishSelection() &&
              mirror.MoveClick({0, 0}) == vector2::MoveResult::Accepted, "prepare multi-layer mirror");
        Check(mirror.MirrorTo({0, 0}) == vector2::CopyResult::InvalidGeometry &&
              mirror.MirrorTo({std::numeric_limits<double>::infinity(), 0}) == vector2::CopyResult::InvalidGeometry &&
              mirror.GetMoveStage() == vector2::MoveStage::To && !mirror.IsModified(), "invalid mirror guide retains selection");
        const auto preview = mirror.MirroredPreview({1, 0});
        const auto* previewLine = preview.empty() ? nullptr : vector2::As<vector2::Line>(preview[0]);
        Check(preview.size() == 2 && previewLine && previewLine->start.x == 1 && previewLine->start.y == -2,
              "mirror preview reflects across the chosen line");
        mirror.SetLayerVisible(1, false);
        Check(mirror.MirrorTo({1, 0}) == vector2::CopyResult::HiddenLayer &&
              mirror.GetDocument().layers[0].elements.size() == 2 && mirror.GetDocument().layers[1].elements.size() == 2,
              "mirror copies selected objects to their original layers including hidden layers");
        const auto* line = vector2::As<vector2::Line>(mirror.GetDocument().layers[0].elements[1]);
        const auto* reflected = vector2::As<vector2::Group>(mirror.GetDocument().layers[1].elements[1]);
        const auto* arc = reflected ? vector2::As<vector2::CentreArc>(reflected->children[0]) : nullptr;
        const auto* three = reflected ? vector2::As<vector2::ThreePointArc>(reflected->children[1]) : nullptr;
        const auto* circle = reflected ? vector2::As<vector2::Circle>(reflected->children[2]) : nullptr;
        const auto* polygon = reflected ? vector2::As<vector2::Polygon>(reflected->children[3]) : nullptr;
        const auto* polyline = reflected ? vector2::As<vector2::Polyline>(reflected->children[4]) : nullptr;
        const auto* text = reflected ? vector2::As<vector2::Text>(reflected->children[5]) : nullptr;
        const auto geometry = arc ? vector2::Geometry(*arc) : std::optional<vector2::ArcGeometry>{};
        Check(line && line->start.y == -2 && arc && geometry && std::abs(geometry->radius - 10) < 1e-10 &&
              std::abs(geometry->sweep - vector2::ArcPi / 2) < 1e-10 &&
              three && three->middle.y == -2 && circle && circle->centre.y == -5 && circle->radius == 2 &&
              polygon && polygon->points[1].y == -4 && polyline && polyline->points[1].y == -4 &&
              text && text->mirrored && std::abs(text->angle - 7 * vector2::ArcPi / 4) < 1e-10,
              "mirror preserves arc sweep and reflects all grouped element types");
        if (text) {
            const vector2::Point p = vector2::TextPoint(*text, 3, -2);
            const vector2::Point original = vector2::TextPoint(*vector2::As<vector2::Text>(group.children[5]), 3, -2);
            Check(std::abs(p.x - original.x) < 1e-10 && std::abs(p.y + original.y) < 1e-10 &&
                  vector2::HitTest(vector2::Element{*text}, p, 0.001), "reflected text bounds and hit testing match its geometry");
        }
        wxString path = wxFileName::CreateTempFileName("vector2-mirror");
        Check(!path.empty(), "create mirrored SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document loaded;
            Check(vector2::SaveSvg(mirror.GetDocument(), path, error) && vector2::LoadSvg(path, loaded, error),
                  "mirrored elements round-trip through SVG");
            const auto* loadedGroup = loaded.layers.size() > 1 && loaded.layers[1].elements.size() > 1
                ? vector2::As<vector2::Group>(loaded.layers[1].elements[1]) : nullptr;
            const auto* loadedText = loadedGroup ? vector2::As<vector2::Text>(loadedGroup->children[5]) : nullptr;
            Check(loadedText && loadedText->mirrored && std::abs(loadedText->angle - 7 * vector2::ArcPi / 4) < 1e-10,
                  "SVG preserves reflected text orientation");
            wxString svg;
            wxFile saved(path);
            Check(saved.IsOpened() && saved.ReadAll(&svg) && svg.Contains("scale(1 -1)"), "SVG exposes reflected text transform");
            saved.Close();
            Check(svg.Replace("scale(1 -1)", "scale(1 1)") == 1, "alter reflected text transform");
            wxFile changed(path, wxFile::write);
            Check(changed.IsOpened() && changed.Write(svg), "write inconsistent reflected SVG");
            changed.Close();
            Check(!vector2::LoadSvg(path, loaded, error) && !error.empty(), "reject inconsistent reflected text transform");
            Check(wxRemoveFile(path), "remove mirrored SVG fixture");
        }
        Check(mirror.Undo() && !mirror.IsModified() && mirror.GetDocument().layers[0].elements.size() == 1 &&
              mirror.Redo() && mirror.GetDocument().layers[1].elements.size() == 2, "mirror is one undoable edit");
        mirror.Undo();
        mirror.SetLayerVisible(1, true);
        Check(mirror.SelectTouch({2, 2}, 0.1) && mirror.FinishSelection() && mirror.MoveClick({0, 0}) == vector2::MoveResult::Accepted &&
              mirror.MirrorTo({1, 1}) == vector2::CopyResult::Done, "diagonal mirror succeeds");
        line = vector2::As<vector2::Line>(mirror.GetDocument().layers[0].elements[1]);
        Check(line && std::abs(line->start.x - 2) < 1e-10 && std::abs(line->start.y - 1) < 1e-10,
              "diagonal mirror exchanges coordinates");
    }

    {
        vector2::Document document;
        document.layers[0].elements.push_back(vector2::Element{vector2::Text{{20, 20}, "Text", "Test Font", 5, 10, 6, 1, false, false}});
        vector2::DrawingState mirror;
        mirror.Reset(document);
        Check(mirror.SelectTouch({22, 18}, 0.1) && mirror.FinishSelection() &&
              mirror.MoveClick({0, 0}) == vector2::MoveResult::Accepted && mirror.MirrorTo({1, 0}) == vector2::CopyResult::Done,
              "mirror unrotated text");
        wxString path = wxFileName::CreateTempFileName("vector2-mirror-zero");
        Check(!path.empty(), "create unrotated mirrored text SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document loaded;
            Check(vector2::SaveSvg(mirror.GetDocument(), path, error) && vector2::LoadSvg(path, loaded, error),
                  "round-trip mirrored text with zero angle");
            const auto* text = loaded.layers[0].elements.size() > 1 ? vector2::As<vector2::Text>(loaded.layers[0].elements[1]) : nullptr;
            Check(text && text->mirrored && text->angle == 0, "zero-angle reflected text metadata retained");
            Check(wxRemoveFile(path), "remove unrotated mirrored SVG fixture");
        }
        Check(mirror.SelectTouch({22, -18}, 0.1) && mirror.FinishSelection() &&
              mirror.MoveClick({0, 0}) == vector2::MoveResult::Accepted && mirror.MirrorTo({1, 0}) == vector2::CopyResult::Done,
              "reflect already mirrored text");
        const auto* restored = vector2::As<vector2::Text>(mirror.GetDocument().layers[0].elements.back());
        Check(restored && !restored->mirrored && restored->angle == 0 && restored->position.y == 20,
              "two reflections restore text orientation and position");
    }

    {
        vector2::Document document;
        document.layers[0].elements.push_back(vector2::Element{vector2::Line{{0, 0}, {10, 0}}});
        document.layers[0].elements.push_back(vector2::Element{vector2::Circle{{30, 30}, 5}});
        vector2::Group nested;
        nested.children.push_back(vector2::Element{vector2::CentreArc{{0, 20}, {10, 20}, {0, 30}}});
        nested.children.push_back(vector2::Element{vector2::Text{{20, 20}, "Text", "Test Font", 5, 10, 6, 1, true, false}});
        document.layers.push_back(vector2::Layer{"Top", true, {vector2::Element{std::move(nested)}}});
        vector2::DrawingState copy;
        copy.Reset(document);
        Check(copy.CopyTo({0, 0}) == vector2::CopyResult::NotReady && !copy.IsModified(), "copy requires selection and from point");
        Check(copy.SelectTouch({5, 0}, 0.1) && copy.SelectTouch({10, 20}, 0.1) && copy.FinishSelection(),
              "select line and group across layers for copy");
        Check(copy.MoveClick({0, 0}) == vector2::MoveResult::Accepted, "choose copy from point");
        const auto preview = copy.MovedPreview({4, 6});
        Check(preview.size() == 2 && vector2::As<vector2::Line>(preview[0])->start.x == 4,
              "copy preview translates selected elements");
        copy.SetLayerVisible(1, false);
        Check(copy.CopyTo({4, 6}) == vector2::CopyResult::HiddenLayer && copy.IsModified() &&
              copy.GetDocument().layers[0].elements.size() == 3 && copy.GetDocument().layers[1].elements.size() == 2,
              "copy preserves layers and includes objects hidden after selection");
        const auto* original = vector2::As<vector2::Line>(copy.GetDocument().layers[0].elements[0]);
        const auto* duplicate = vector2::As<vector2::Line>(copy.GetDocument().layers[0].elements[2]);
        const auto* group = vector2::As<vector2::Group>(copy.GetDocument().layers[1].elements[1]);
        const auto* arc = group ? vector2::As<vector2::CentreArc>(group->children[0]) : nullptr;
        const auto* text = group ? vector2::As<vector2::Text>(group->children[1]) : nullptr;
        Check(original && original->start.x == 0 && duplicate && duplicate->start.x == 4 && duplicate->start.y == 6 &&
              arc && arc->centre.x == 4 && arc->centre.y == 26 && text && text->position.x == 24 &&
              text->position.y == 26 && text->content == "Text" && text->bold,
              "copy leaves originals and translates group children while preserving metadata");
        Check(copy.Undo() && !copy.IsModified() && copy.GetDocument().layers[0].elements.size() == 2 &&
              copy.GetDocument().layers[1].elements.size() == 1, "one undo removes copies and reports hidden layer");
        Check(copy.Redo() && copy.GetDocument().layers[1].elements.size() == 2, "redo restores multi-layer copies");
        wxString path = wxFileName::CreateTempFileName("vector2-copy");
        Check(!path.empty(), "create copy SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document loaded;
            Check(vector2::SaveSvg(copy.GetDocument(), path, error) && vector2::LoadSvg(path, loaded, error) &&
                  loaded.layers[0].elements.size() == 3 && loaded.layers[1].elements.size() == 2 &&
                  vector2::As<vector2::Group>(loaded.layers[1].elements[1]), "copies survive SVG round-trip");
            Check(wxRemoveFile(path), "remove copy SVG fixture");
        }
        copy.Undo();
        copy.SetLayerVisible(1, true);
        Check(copy.SelectTouch({5, 0}, 0.1) && copy.FinishSelection() &&
              copy.MoveClick({0, 0}) == vector2::MoveResult::Accepted &&
              copy.CopyTo({0, 0}) == vector2::CopyResult::Done && !copy.CanRedo(), "zero-distance copy creates a new undoable duplicate");
        Check(copy.SelectTouch({5, 0}, 0.1) && copy.SelectedPoints().size() == 4,
              "touch selection picks both coincident copies");
        copy.Cancel();
        copy.MoveClick({-1, -1}); copy.MoveClick({11, 1});
        Check(copy.SelectedPoints().size() == 4, "box selection also picks coincident copies");
        copy.Cancel();
        copy.Undo();
        Check(copy.GetDocument().layers[0].elements.size() == 2 && !copy.IsModified(), "undo removes in-place duplicate");
        Check(copy.SelectTouch({5, 0}, 0.1) && copy.FinishSelection() && copy.MoveClick({0, 0}) == vector2::MoveResult::Accepted,
              "prepare invalid copy");
        Check(copy.CopyTo({std::numeric_limits<double>::infinity(), 0}) == vector2::CopyResult::InvalidGeometry &&
              copy.GetMoveStage() == vector2::MoveStage::To && !copy.IsModified(), "invalid destination retains pending copy");
        copy.Cancel();
        Check(copy.GetMoveStage() == vector2::MoveStage::BoxFirst && !copy.IsModified(), "cancel copy without editing");
    }

    {
        vector2::Document document;
        document.layers[0].elements.push_back(vector2::Element{vector2::Line{{0, 0}, {10, 0}}});
        document.layers[0].elements.push_back(vector2::Element{vector2::Line{{0, 10}, {10, 10}}});
        document.layers[0].elements.push_back(vector2::Element{vector2::Circle{{30, 30}, 5}});
        vector2::Group inner;
        inner.children.push_back(vector2::Element{vector2::Line{{0, 20}, {10, 20}}});
        vector2::Group outer;
        outer.children.push_back(vector2::Element{std::move(inner)});
        outer.children.push_back(vector2::Element{vector2::Line{{0, 25}, {10, 25}}});
        document.layers.push_back(vector2::Layer{"Top", true, {vector2::Element{std::move(outer)}}});
        document.layers.push_back(vector2::Layer{"Hidden", false, {vector2::Element{vector2::Line{{0, 0}, {10, 0}}}}});
        vector2::DrawingState deletion;
        deletion.Reset(document);
        Check(deletion.DeleteSelection() == vector2::DeleteResult::EmptySelection && !deletion.CanUndo() && !deletion.IsModified(),
              "empty deletion creates no edit");
        Check(deletion.SelectTouch({5, 0}, 0.1) && deletion.SelectTouch({5, 20}, 0.1) &&
              deletion.DeleteSelection() == vector2::DeleteResult::EmptySelection,
              "delete requires a completed selection");
        Check(deletion.FinishSelection(), "finish multi-layer delete selection");
        deletion.Cancel();
        Check(!deletion.IsModified() && deletion.GetDocument().layers[0].elements.size() == 3 &&
              deletion.GetDocument().layers[1].elements.size() == 1, "cancel retains selected objects");
        Check(deletion.SelectTouch({5, 0}, 0.1) && deletion.SelectTouch({5, 20}, 0.1) && deletion.FinishSelection(),
              "reselect line and nested group for deletion");
        deletion.SetLayerVisible(1, false);
        Check(deletion.DeleteSelection() == vector2::DeleteResult::HiddenLayer && deletion.IsModified() &&
              deletion.GetDocument().layers[0].elements.size() == 2 && deletion.GetDocument().layers[1].elements.empty() &&
              deletion.GetDocument().layers[2].elements.size() == 1 && deletion.GetMoveStage() == vector2::MoveStage::BoxFirst,
              "delete removes whole selected objects across layers including hidden-after-selection groups");
        Check(deletion.Undo() && !deletion.IsModified() && deletion.GetDocument().layers[0].elements.size() == 3 &&
              deletion.GetDocument().layers[1].elements.size() == 1 && !deletion.GetDocument().layers[1].visible,
              "undo restores deletion and reports affected hidden layer");
        const auto* restoredGroup = vector2::As<vector2::Group>(deletion.GetDocument().layers[1].elements[0]);
        const auto* first = vector2::As<vector2::Line>(deletion.GetDocument().layers[0].elements[0]);
        const auto* second = vector2::As<vector2::Line>(deletion.GetDocument().layers[0].elements[1]);
        Check(first && first->start.y == 0 && second && second->start.y == 10 && restoredGroup &&
              restoredGroup->children.size() == 2 && vector2::As<vector2::Group>(restoredGroup->children[0]),
              "undo restores original ordering and nested groups");
        Check(deletion.Redo() && deletion.GetDocument().layers[0].elements.size() == 2 &&
              deletion.GetDocument().layers[1].elements.empty(), "redo deletes the same objects and reports hidden layer");
        deletion.Undo();
        deletion.SetLayerVisible(1, true);
        deletion.MoveClick({-1, 9});
        Check(deletion.MoveClick({11, 11}) == vector2::MoveResult::Accepted &&
              deletion.DeleteSelection() == vector2::DeleteResult::Done &&
              deletion.GetDocument().layers[0].elements.size() == 2 && !deletion.CanRedo(),
              "box deletion is one new edit and discards the old redo branch");
        deletion.Undo();
        Check(!deletion.IsModified() && deletion.GetDocument().layers[0].elements.size() == 3,
              "undo box deletion returns to saved state");
    }

    {
        vector2::DrawingState groups;
        groups.ConfirmPoint({0, 0}); groups.ConfirmPoint({10, 0});
        groups.ConfirmPoint({100, 0}); groups.ConfirmPoint({110, 0});
        groups.AddLayer("Top");
        groups.ConfirmPoint({0, 10}); groups.ConfirmPoint({10, 10});
        groups.MarkSaved();
        groups.MoveClick({-1, -1}); groups.MoveClick({11, 11});
        Check(groups.GroupSelection() == vector2::GroupResult::Done, "group objects from multiple layers");
        const auto& grouped = groups.GetDocument();
        Check(grouped.layers[0].elements.size() == 1 && grouped.layers[1].elements.size() == 1,
              "group transfers selected objects to active layer");
        const auto* group = vector2::As<vector2::Group>(grouped.layers[1].elements[0]);
        Check(group && group->children.size() == 2 &&
              std::get<vector2::Line>(group->children[0].shape).start.y == 0 &&
              std::get<vector2::Line>(group->children[1].shape).start.y == 10,
              "group retains selected elements in drawing order");
        groups.SetLayerVisible(1, false);
        Check(groups.Undo(), "undo grouping reports affected hidden layer");
        Check(!groups.IsModified() && groups.GetDocument().layers[0].elements.size() == 2 &&
              groups.GetDocument().layers[1].elements.size() == 1 && !groups.GetDocument().layers[1].visible,
              "undo restores source layers without changing visibility or clean state");
        Check(groups.Redo(), "redo grouping reports affected hidden layer");
        groups.SetLayerVisible(1, true);
        groups.MoveClick({11, 1}); groups.MoveClick({9, -1});
        Check(groups.SelectedPoints().size() == 4, "crossing selection picks entire group");
        groups.MoveClick({10, 0}); groups.MoveClick({20, 0});
        const auto* moved = vector2::As<vector2::Group>(groups.GetDocument().layers[1].elements[0]);
        Check(moved && std::get<vector2::Line>(moved->children[0].shape).start.x == 10 &&
              std::get<vector2::Line>(moved->children[1].shape).end.x == 20, "move translates the whole group");
        groups.Undo();
        groups.MoveClick({11, 1}); groups.MoveClick({9, -1});
        Check(groups.UngroupSelection() == vector2::GroupResult::Done &&
              groups.GetDocument().layers[1].elements.size() == 2, "ungroup restores children on group layer");
        groups.Undo();
        Check(vector2::As<vector2::Group>(groups.GetDocument().layers[1].elements[0]) != nullptr, "undo ungroup");
        groups.Redo();
        Check(groups.GetDocument().layers[1].elements.size() == 2, "redo ungroup");
        groups.MoveClick({-1, -1}); groups.MoveClick({11, 11});
        groups.SetLayerVisible(1, false);
        Check(groups.GroupSelection() == vector2::GroupResult::HiddenTarget, "hidden target prevents grouping");
        groups.Cancel();
        groups.SetLayerVisible(1, true);
        groups.MoveClick({-1, -1}); groups.MoveClick({11, 11});
        Check(groups.GroupSelection() == vector2::GroupResult::Done, "regroup children");
        groups.SetActiveLayer(0);
        groups.MoveClick({-1, -1}); groups.MoveClick({111, 11});
        Check(groups.GroupSelection() == vector2::GroupResult::Done, "group can contain another group");
        const auto* outerGroup = vector2::As<vector2::Group>(groups.GetDocument().layers[0].elements[0]);
        Check(outerGroup && outerGroup->children.size() == 2 &&
              vector2::As<vector2::Group>(outerGroup->children[1]), "nested group structure retained");
        const wxString groupPath = wxFileName::CreateTempFileName("vector2-groups");
        wxString groupError;
        vector2::Document restored;
        Check(!groupPath.empty() && vector2::SaveSvg(groups.GetDocument(), groupPath, groupError) &&
              vector2::LoadSvg(groupPath, restored, groupError) &&
              vector2::As<vector2::Group>(restored.layers[0].elements[0]), "created nested group survives SVG round trip");
        if (!groupPath.empty()) Check(wxRemoveFile(groupPath), "remove group SVG fixture");
        groups.MoveClick({-1, -1}); groups.MoveClick({111, 11});
        Check(groups.UngroupSelection() == vector2::GroupResult::Done &&
              groups.GetDocument().layers[0].elements.size() == 2 &&
              vector2::As<vector2::Group>(groups.GetDocument().layers[0].elements[1]), "ungroup removes one level only");
    }

    {
        vector2::Document document;
        document.layers[0].elements.push_back(vector2::Element{vector2::Line{{0, 0}, {20, 0}}});
        document.layers[0].elements.push_back(vector2::Element{vector2::Polyline{{{0, 1}, {20, 1}, {20, 10}}}});
        vector2::Group inner;
        inner.children.push_back(vector2::Element{vector2::Line{{0, 20}, {20, 20}}});
        vector2::Group outer;
        outer.children.push_back(vector2::Element{std::move(inner)});
        outer.children.push_back(vector2::Element{vector2::Line{{0, 30}, {20, 30}}});
        document.layers[0].elements.push_back(vector2::Element{std::move(outer)});
        document.layers.push_back(vector2::Layer{"Hidden", false, {vector2::Element{vector2::Line{{0, 0}, {20, 0}}}}});
        vector2::DrawingState touch;
        touch.Reset(document);
        touch.MoveClick({10, 0});
        Check(touch.SelectTouch({10, 0.5}, 0.5) && touch.SelectedPoints().size() == 5 && !touch.IsModified(),
              "touch selects all visible segments within tolerance, including polyline interiors");
        Check(touch.GetMoveStage() == vector2::MoveStage::BoxFirst && !touch.BoxStart() && !touch.BoxEnd() &&
              touch.SelectTouch({10, 0.5}, 0.5) && touch.SelectedPoints().size() == 5,
              "touch keeps selection open and repeated touches do not duplicate points");
        Check(touch.FinishSelection() && touch.GetMoveStage() == vector2::MoveStage::From &&
              !touch.SelectTouch({10, 20}, 1) && !touch.FinishSelection(),
              "finishing touch selection advances once and prevents replacement");
        touch.MoveClick({0, 0}); touch.MoveClick({5, 5});
        const auto* movedLine = vector2::As<vector2::Line>(touch.GetDocument().layers[0].elements[0]);
        const auto* movedPolyline = vector2::As<vector2::Polyline>(touch.GetDocument().layers[0].elements[1]);
        Check(movedLine && movedLine->start.x == 5 && movedLine->end.x == 25 &&
              movedPolyline && movedPolyline->points[2].x == 25 &&
              vector2::As<vector2::Line>(touch.GetDocument().layers[1].elements[0])->start.x == 0,
              "touch move translates whole visible hits but not hidden geometry");
        touch.Undo();
        Check(!touch.IsModified() && vector2::As<vector2::Line>(touch.GetDocument().layers[0].elements[0])->start.x == 0,
              "touch move undo restores the document");
        touch.Redo();
        Check(vector2::As<vector2::Line>(touch.GetDocument().layers[0].elements[0])->start.x == 5,
              "touch move redo restores the translation");
        touch.Cancel();
        touch.MoveClick({10, 20});
        Check(touch.SelectTouch({10, 20}, 0.1) && touch.SelectedPoints().size() == 4,
              "touch inside a nested group selects the whole outer group");
        touch.Cancel();
        touch.MoveClick({10, 15});
        Check(!touch.SelectTouch({10, 15}, 1) && touch.GetMoveStage() == vector2::MoveStage::BoxSecond,
              "a miss leaves the first selection-box corner anchored");
        touch.Cancel();
        Check(touch.SelectTouch({10, 20}, 0.1) && touch.SelectTouch({10, 5}, 0.1) &&
              touch.SelectedPoints().size() == 6, "separate touches accumulate complete elements in document order");
        touch.MoveClick({26, 7});
        Check(!touch.FinishSelection() && touch.MoveClick({4, 4}) == vector2::MoveResult::Accepted &&
              touch.SelectedPoints().size() == 9 && touch.GetMoveStage() == vector2::MoveStage::From,
              "box adds to existing selection without duplicates and completes selection");
        touch.Cancel();
        Check(!touch.FinishSelection() && touch.SelectedPoints().empty(), "cancel clears an open or finished selection");
        Check(touch.SelectTouch({10, 5}, 0.1), "select before changing visibility");
        touch.SetLayerVisible(0, false);
        Check(!touch.SelectTouch({10, 20}, 0.1) && touch.SelectedPoints().size() == 2,
              "hidden geometry cannot be added but previous selection is retained");
        touch.SetLayerVisible(0, true);
        touch.MoveClick({50, 50});
        Check(touch.MoveClick({60, 60}) == vector2::MoveResult::Accepted && touch.SelectedPoints().size() == 2 &&
              touch.GetMoveStage() == vector2::MoveStage::From, "empty box completes the existing selection");
        touch.Cancel();
        Check(!vector2::SegmentHit({21, 0}, {0, 0}, {20, 0}, 0.5) &&
              vector2::SegmentHit({20.5, 0}, {0, 0}, {20, 0}, 0.5) &&
              vector2::SegmentHit({1, 1}, {1, 1}, {1, 1}, 0),
              "segment hit test handles endpoints and zero-length geometry");
    }

    {
        vector2::DrawingState circles;
        Check(circles.ConfirmCirclePoint({10, 20}) && circles.PendingPoint() && !circles.IsModified(),
              "circle centre begins an uncommitted preview");
        Check(!circles.ConfirmCirclePoint({10, 20}) && circles.PendingPoint() && !circles.IsModified(),
              "zero radius is rejected without discarding the centre");
        Check(circles.ConfirmCirclePoint({13, 24}) && !circles.PendingPoint() && circles.IsModified(),
              "radius point creates circle in one edit");
        const auto* circle = vector2::As<vector2::Circle>(circles.GetDocument().layers[0].elements[0]);
        Check(circle && circle->centre.x == 10 && circle->centre.y == 20 && circle->radius == 5,
              "circle preserves centre and Euclidean radius");
        circles.Undo();
        Check(circles.GetDocument().layers[0].elements.empty() && !circles.IsModified(), "undo circle creation");
        circles.Redo();
        Check(vector2::As<vector2::Circle>(circles.GetDocument().layers[0].elements[0])->radius == 5, "redo circle creation");
        Check(!circles.SelectTouch({10, 20}, 0.1) && circles.SelectTouch({13, 24}, 0.1) && circles.FinishSelection(),
              "touch selects circumference but not empty interior");
        circles.MoveClick({0, 0});
        const auto preview = circles.MovedPreview({2, 3});
        const auto* previewCircle = preview.empty() ? nullptr : vector2::As<vector2::Circle>(preview[0]);
        Check(previewCircle && previewCircle->centre.x == 12 && previewCircle->centre.y == 23 && previewCircle->radius == 5,
              "move preview translates circle without changing radius");
        Check(circles.MoveClick({2, 3}) == vector2::MoveResult::Done, "move circle");
        circle = vector2::As<vector2::Circle>(circles.GetDocument().layers[0].elements[0]);
        Check(circle && circle->centre.x == 12 && circle->centre.y == 23 && circle->radius == 5, "move preserves radius");
        circles.Undo();
        Check(vector2::As<vector2::Circle>(circles.GetDocument().layers[0].elements[0])->centre.x == 10, "undo circle move");
        circles.Redo();
        Check(vector2::As<vector2::Circle>(circles.GetDocument().layers[0].elements[0])->centre.x == 12, "redo circle move");
        circles.Cancel();
        circles.MoveClick({8, 19});
        Check(circles.MoveClick({16, 27}) == vector2::MoveResult::EmptySelection, "window containing centre but not whole circle misses");
        circles.MoveClick({7, 18});
        Check(circles.MoveClick({17, 28}) == vector2::MoveResult::Accepted, "window touching circle bounds selects circle");
        circles.Cancel();
        circles.MoveClick({13, 24});
        Check(circles.MoveClick({11, 22}) == vector2::MoveResult::EmptySelection, "crossing box inside circle misses circumference");
        circles.MoveClick({18, 24});
        Check(circles.MoveClick({16, 22}) == vector2::MoveResult::Accepted, "crossing box touching circumference selects circle");
        circles.Cancel();
        circles.SetLayerVisible(0, false);
        Check(!circles.SelectTouch({17, 23}, 1) && !circles.ConfirmCirclePoint({1, 1}), "hidden layer cannot be selected or drawn");
        circles.SetLayerVisible(0, true);
        circles.ConfirmCirclePoint({1, 1});
        circles.SetLayerVisible(0, false);
        Check(!circles.ConfirmCirclePoint({2, 1}) && circles.PendingPoint(), "hidden drawing layer keeps pending centre");
        circles.SetLayerVisible(0, true);
        circles.Cancel();
        Check(!circles.PendingPoint(), "cancel discards circle centre");
        circles.AddLayer("Top");
        Check(circles.ConfirmCirclePoint({40, 40}), "start circle on top layer");
        circles.SetActiveLayer(0);
        Check(circles.ConfirmCirclePoint({43, 40}) && circles.GetDocument().layers[1].elements.size() == 1 &&
              vector2::As<vector2::Circle>(circles.GetDocument().layers[1].elements[0]),
              "circle stays on the layer where its centre was set");

        vector2::Document grouped;
        vector2::Group group;
        group.children.push_back(vector2::Element{vector2::Circle{{10, 20}, 5}});
        group.children.push_back(vector2::Element{vector2::Line{{30, 20}, {40, 20}}});
        grouped.layers[0].elements.push_back(vector2::Element{std::move(group)});
        circles.Reset(grouped);
        Check(circles.SelectTouch({15, 20}, 0.01) && circles.SelectedPoints().size() == 3 && circles.FinishSelection(),
              "touching a circle selects the entire group");
        Check(circles.UngroupSelection() == vector2::GroupResult::Done && circles.GetDocument().layers[0].elements.size() == 2,
              "ungroup preserves circle geometry");
        circles.MoveClick({5, 15});
        circles.MoveClick({40, 25});
        Check(circles.GroupSelection() == vector2::GroupResult::Done &&
              vector2::As<vector2::Group>(circles.GetDocument().layers[0].elements[0]),
              "group circle and line together");
        Check(circles.SelectTouch({15, 20}, 0.1) && circles.FinishSelection(), "select circle within newly created group");
        circles.MoveClick({0, 0});
        circles.MoveClick({2, 3});
        const auto* movedGroup = vector2::As<vector2::Group>(circles.GetDocument().layers[0].elements[0]);
        const auto* groupedCircle = movedGroup ? vector2::As<vector2::Circle>(movedGroup->children[0]) : nullptr;
        Check(groupedCircle && groupedCircle->centre.x == 12 && groupedCircle->centre.y == 23 && groupedCircle->radius == 5,
              "moving a group translates its circle without changing radius");
        circles.Undo();
        circles.Undo();
        circles.Undo();
        circles.MoveClick({16, 21});
        Check(circles.MoveClick({14, 19}) == vector2::MoveResult::Accepted && circles.SelectedPoints().size() == 3,
              "crossing box touching grouped circle selects whole group");
        circles.Cancel();
        circles.MoveClick({9, 19});
        Check(circles.MoveClick({41, 21}) == vector2::MoveResult::EmptySelection,
              "window cannot select a group with a partially enclosed circle");

        wxString circlePath = wxFileName::CreateTempFileName("vector2-circle");
        Check(!circlePath.empty(), "create circle SVG fixture");
        if (!circlePath.empty()) {
            wxString error;
            vector2::Document loaded;
            Check(vector2::SaveSvg(grouped, circlePath, error) && vector2::LoadSvg(circlePath, loaded, error), "round-trip nested circle SVG");
            const auto* loadedGroup = loaded.layers[0].elements.empty() ? nullptr : vector2::As<vector2::Group>(loaded.layers[0].elements[0]);
            const auto* loadedCircle = loadedGroup && !loadedGroup->children.empty() ? vector2::As<vector2::Circle>(loadedGroup->children[0]) : nullptr;
            Check(loadedCircle && loadedCircle->centre.x == 10 && loadedCircle->centre.y == 20 && loadedCircle->radius == 5,
                  "round-trip preserves nested circle values");
            wxString svg;
            wxFile saved(circlePath);
            Check(saved.IsOpened() && saved.ReadAll(&svg), "read circle SVG fixture");
            saved.Close();
            Check(svg.Contains("<circle") && svg.Contains("fill=\"none\""), "SVG circle is unfilled");
            wxString invalidSvg = svg;
            Check(invalidSvg.Replace("r=\"5\"", "r=\"0\"") == 1, "replace circle radius in fixture");
            wxFile bad(circlePath, wxFile::write);
            Check(bad.IsOpened() && bad.Write(invalidSvg), "write invalid circle SVG");
            bad.Close();
            Check(!vector2::LoadSvg(circlePath, loaded, error) && !error.empty(), "reject zero-radius SVG circle");
            vector2::Document invalid = grouped;
            std::get<vector2::Circle>(std::get<vector2::Group>(invalid.layers[0].elements[0].shape).children[0].shape).radius = -1;
            Check(!vector2::SaveSvg(invalid, circlePath, error) && !error.empty(), "reject invalid circle on save");
            Check(wxRemoveFile(circlePath), "remove circle SVG fixture");
        }
    }

    {
        const vector2::Point starts[] = {{10, 0}, {0, 10}, {-10, 0}, {0, -10}, {3, 4}};
        const vector2::Point ends[] = {{0, 10}, {-10, 0}, {0, -10}, {10, 0}, {-4, 3}};
        for (std::size_t i = 0; i < 5; ++i) {
            const auto arc = vector2::QuadrantArc({0, 0}, starts[i]);
            const auto geometry = arc ? vector2::Geometry(*arc) : std::nullopt;
            Check(arc && geometry && arc->end.x == ends[i].x && arc->end.y == ends[i].y &&
                  std::abs(geometry->sweep - vector2::ArcPi / 2) < 1e-10,
                  "quadrant rotates start clockwise by 90 degrees");
        }
        vector2::DrawingState quadrants;
        Check(!quadrants.ConfirmQuadrantPoint({std::numeric_limits<double>::infinity(), 0}) && !quadrants.PendingPoint(),
              "reject non-finite quadrant centre");
        Check(quadrants.AddLayer("Quadrants") && quadrants.ConfirmQuadrantPoint({10, 20}), "begin quadrant on active layer");
        quadrants.SetActiveLayer(0);
        Check(!quadrants.ConfirmQuadrantPoint({10, 20}) &&
              !quadrants.ConfirmQuadrantPoint({std::numeric_limits<double>::infinity(), 20}) && quadrants.PendingPoint(),
              "invalid radius leaves quadrant pending");
        quadrants.SetLayerVisible(1, false);
        Check(!quadrants.ConfirmQuadrantPoint({13, 24}) && quadrants.PendingPoint(), "hidden initial layer retains quadrant");
        quadrants.SetLayerVisible(1, true);
        Check(quadrants.ConfirmQuadrantPoint({13, 24}) && !quadrants.PendingPoint() &&
              quadrants.GetDocument().layers[0].elements.empty(), "quadrant commits to initial layer");
        const auto* arc = vector2::As<vector2::CentreArc>(quadrants.GetDocument().layers[1].elements[0]);
        Check(arc && arc->centre.x == 10 && arc->centre.y == 20 && arc->start.x == 13 && arc->start.y == 24 &&
              arc->end.x == 6 && arc->end.y == 23, "quadrant is an ordinary centre arc");
        quadrants.Undo();
        Check(quadrants.GetDocument().layers[1].elements.empty(), "undo quadrant in one step");
        quadrants.Redo();
        Check(quadrants.GetDocument().layers[1].elements.size() == 1, "redo quadrant");
        Check(quadrants.SelectTouch({13, 24}, 0.1) && quadrants.FinishSelection(), "select quadrant by its curve");
        quadrants.MoveClick({0, 0}); quadrants.MoveClick({2, 3});
        arc = vector2::As<vector2::CentreArc>(quadrants.GetDocument().layers[1].elements[0]);
        Check(arc && arc->centre.x == 12 && arc->centre.y == 23 && arc->end.x == 8 && arc->end.y == 26,
              "move translates quadrant as a centre arc");
        quadrants.Undo();
        wxString path = wxFileName::CreateTempFileName("vector2-quadrant");
        Check(!path.empty(), "create quadrant SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document loaded;
            Check(vector2::SaveSvg(quadrants.GetDocument(), path, error) && vector2::LoadSvg(path, loaded, error),
                  "round-trip quadrant SVG");
            const auto* loadedArc = loaded.layers.size() > 1 && !loaded.layers[1].elements.empty()
                ? vector2::As<vector2::CentreArc>(loaded.layers[1].elements[0]) : nullptr;
            Check(loadedArc && loadedArc->start.x == 13 && loadedArc->end.x == 6 && loadedArc->end.y == 23,
                  "SVG preserves quadrant as centre arc");
            Check(wxRemoveFile(path), "remove quadrant SVG fixture");
        }
        Check(quadrants.ConfirmQuadrantPoint({0, 0}), "start another quadrant");
        quadrants.Cancel();
        Check(!quadrants.PendingPoint(), "cancel pending quadrant");
        Check(quadrants.ConfirmQuadrantPoint({30, 20}) && quadrants.ConfirmQuadrantPoint({35, 20}) &&
              quadrants.SelectTouch({13, 24}, 0.1) && quadrants.SelectTouch({35, 20}, 0.1) &&
              quadrants.FinishSelection() && quadrants.GroupSelection() == vector2::GroupResult::Done,
              "group quadrants as ordinary centre arcs");
        const auto* group = vector2::As<vector2::Group>(quadrants.GetDocument().layers[0].elements[0]);
        Check(group && group->children.size() == 2 && vector2::As<vector2::CentreArc>(group->children[0]) &&
              vector2::As<vector2::CentreArc>(group->children[1]), "group preserves centre arc types");
    }

    {
        vector2::DrawingState arcs;
        Check(arcs.ConfirmArcPoint({0, 0}, true) && !arcs.ConfirmArcPoint({0, 0}, true) &&
              arcs.ConfirmArcPoint({10, 0}, true) && !arcs.IsModified(),
              "centre arc rejects zero radius and keeps first two steps pending");
        arcs.SetLayerVisible(0, false);
        Check(!arcs.ConfirmArcPoint({0, 20}, true) && arcs.PendingArcSecond(), "hidden layer retains unfinished arc");
        arcs.SetLayerVisible(0, true);
        Check(!arcs.ConfirmArcPoint({20, 0}, true) && arcs.PendingArcSecond(), "identical arc angles are rejected");
        Check(arcs.ConfirmArcPoint({0, 20}, true) && arcs.IsModified(), "centre arc commits at end angle");
        const auto* centred = vector2::As<vector2::CentreArc>(arcs.GetDocument().layers[0].elements[0]);
        auto geometry = centred ? vector2::Geometry(*centred) : std::nullopt;
        Check(geometry && std::abs(geometry->radius - 10) < 1e-10 && std::abs(geometry->sweep - vector2::ArcPi / 2) < 1e-10 &&
              centred->end.y == 10, "centre arc uses fixed radius and clockwise end direction");
        arcs.Undo();
        Check(arcs.GetDocument().layers[0].elements.empty() && !arcs.IsModified(), "undo centre arc creation");
        arcs.Redo();
        Check(arcs.ConfirmArcPoint({10, 0}, false) && arcs.ConfirmArcPoint({-10, 0}, false), "three-point arc begins with endpoints");
        Check(!arcs.ConfirmArcPoint({10, 0}, false) && arcs.PendingArcSecond(), "coincident middle point is rejected");
        Check(arcs.ConfirmArcPoint({0, -10}, false), "three-point arc finishes with middle point");
        const auto* three = vector2::As<vector2::ThreePointArc>(arcs.GetDocument().layers[0].elements[1]);
        geometry = three ? vector2::Geometry(*three) : std::nullopt;
        Check(geometry && geometry->sweep < 0 && vector2::ArcContainsAngle(*geometry, -vector2::ArcPi / 2),
              "three-point arc passes through middle in the appropriate direction");
        const auto longArc = vector2::Geometry(vector2::ThreePointArc{{10, 0}, {0, 10}, {-10, 0}});
        Check(longArc && longArc->sweep < -vector2::ArcPi && vector2::ArcHit(*longArc, {-10, 0}, 0.01) &&
              !vector2::ArcHit(*longArc, {7, 7}, 0.01), "three-point arc supports major sweep and excludes other quadrant");
        arcs.SetLayerVisible(0, false);
        Check(!arcs.SelectTouch({0, -10}, 1), "hidden arcs cannot be selected");
        arcs.SetLayerVisible(0, true);
        Check(arcs.SelectTouch({0, 10}, 0.1) && arcs.SelectedPoints().size() == 3, "direct hits target only visible arc geometry");
        arcs.Cancel();
        Check(arcs.SelectTouch({0, -10}, 0.1) && arcs.SelectedPoints().size() == 3 && arcs.FinishSelection(), "select three-point arc on curve");
        arcs.MoveClick({0, 0}); arcs.MoveClick({2, 3});
        three = vector2::As<vector2::ThreePointArc>(arcs.GetDocument().layers[0].elements[1]);
        Check(three && three->start.x == 12 && three->end.x == -8 && three->middle.y == -7, "move translates all three arc points");
        arcs.Undo();
        three = vector2::As<vector2::ThreePointArc>(arcs.GetDocument().layers[0].elements[1]);
        Check(three && three->middle.y == -10, "undo restores arc points");
        arcs.Redo();
        three = vector2::As<vector2::ThreePointArc>(arcs.GetDocument().layers[0].elements[1]);
        Check(three && three->middle.y == -7, "redo restores moved arc");
        arcs.Undo();
        arcs.MoveClick({11, 11});
        Check(arcs.MoveClick({-1, 9}) == vector2::MoveResult::Accepted && arcs.SelectedPoints().size() == 3,
              "crossing box hits centre arc circumference");
        arcs.Cancel();
        arcs.MoveClick({-1, -1});
        Check(arcs.MoveClick({11, 11}) == vector2::MoveResult::Accepted && arcs.SelectedPoints().size() == 3,
              "window selects only fully enclosed arc");
        arcs.Cancel();
        Check(arcs.SelectTouch({0, 10}, 0.1) && arcs.SelectTouch({0, -10}, 0.1) && arcs.FinishSelection() &&
              arcs.GroupSelection() == vector2::GroupResult::Done, "group both arc types");
        Check(arcs.SelectTouch({0, 10}, 0.1) && arcs.FinishSelection(), "select group through an arc");
        arcs.MoveClick({0, 0});
        const auto groupPreview = arcs.MovedPreview({2, 3});
        const auto* previewGroup = groupPreview.empty() ? nullptr : vector2::As<vector2::Group>(groupPreview[0]);
        const auto* previewArc = previewGroup ? vector2::As<vector2::CentreArc>(previewGroup->children[0]) : nullptr;
        Check(previewArc && previewArc->centre.x == 2 && previewArc->start.y == 3, "group move preview translates centre arc");
        arcs.MoveClick({2, 3});
        const auto* movedGroup = vector2::As<vector2::Group>(arcs.GetDocument().layers[0].elements[0]);
        const auto* movedCentre = movedGroup ? vector2::As<vector2::CentreArc>(movedGroup->children[0]) : nullptr;
        Check(movedCentre && movedCentre->centre.x == 2 && movedCentre->start.y == 3, "move translates grouped centre arc");
        arcs.Undo();
        wxString path = wxFileName::CreateTempFileName("vector2-arc");
        Check(!path.empty(), "create arc SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document loaded;
            Check(vector2::SaveSvg(arcs.GetDocument(), path, error) && vector2::LoadSvg(path, loaded, error), "round-trip grouped arcs");
            const auto* group = loaded.layers[0].elements.empty() ? nullptr : vector2::As<vector2::Group>(loaded.layers[0].elements[0]);
            Check(group && group->children.size() == 2 && vector2::As<vector2::CentreArc>(group->children[0]) &&
                  vector2::As<vector2::ThreePointArc>(group->children[1]), "SVG preserves distinct arc construction types");
            wxString svg;
            wxFile saved(path);
            Check(saved.IsOpened() && saved.ReadAll(&svg), "read arc SVG");
            saved.Close();
            Check(svg.Contains("<path") && svg.Contains("v2:arc=\"centre\"") && svg.Contains("v2:arc=\"three-point\""),
                  "SVG contains standard paths and construction metadata");
            Check(svg.Replace("v2:x1=\"0\"", "v2:x1=\"1\"", false) > 0, "alter arc metadata");
            wxFile changed(path, wxFile::write);
            Check(changed.IsOpened() && changed.Write(svg), "write inconsistent SVG");
            changed.Close();
            Check(!vector2::LoadSvg(path, loaded, error) && !error.empty(), "reject arc path and metadata mismatch");
            Check(wxRemoveFile(path), "remove arc SVG fixture");
        }
    }

    {
        vector2::DrawingState straight;
        Check(straight.ConfirmArcPoint({0, 0}, false) && straight.ConfirmArcPoint({20, 0}, false) &&
              straight.ConfirmArcPoint({10, 0}, false), "create collinear three-point arc");
        const auto* arc = vector2::As<vector2::ThreePointArc>(straight.GetDocument().layers[0].elements[0]);
        Check(arc && !vector2::Geometry(*arc) && vector2::ValidThreePointArc(*arc), "straight arc retains its construction type");
        straight.Undo();
        Check(straight.GetDocument().layers[0].elements.empty(), "undo straight arc");
        straight.Redo();
        Check(straight.GetDocument().layers[0].elements.size() == 1, "redo straight arc");
        Check(straight.SelectTouch({5, 0}, 0.01) && straight.FinishSelection(), "select straight arc on a segment");
        straight.MoveClick({0, 0}); straight.MoveClick({2, 3});
        arc = vector2::As<vector2::ThreePointArc>(straight.GetDocument().layers[0].elements[0]);
        Check(arc && arc->start.x == 2 && arc->end.x == 22 && arc->middle.y == 3, "move translates straight arc");
        straight.Undo();

        const vector2::Element lineArc{vector2::ThreePointArc{{0, 0}, {20, 0}, {10, 0}}};
        Check(vector2::ElementInBox(lineArc, 4, -1, 6, 1, true) &&
              !vector2::ElementInBox(lineArc, 4, -1, 6, 1, false) &&
              vector2::ElementInBox(lineArc, 0, -1, 20, 1, false),
              "straight arc crossing and window boxes test its segments and extent");
        const vector2::Element grouped{vector2::Group{{lineArc}}};
        Check(vector2::HitTest(grouped, {15, 0}, 0.01) && vector2::ElementInBox(grouped, 14, -1, 16, 1, true),
              "straight arcs remain selectable inside groups");
        const vector2::Element outside{vector2::ThreePointArc{{0, 0}, {20, 0}, {30, 0}}};
        Check(vector2::HitTest(outside, {25, 0}, 0.01) && !vector2::ElementInBox(outside, 0, -1, 20, 1, false),
              "straight arc includes a middle point beyond its endpoints");
        for (double y : {-1e-13, 1e-13}) {
            const vector2::ThreePointArc almostStraight{{0, 0}, {20, 0}, {10, y}};
            Check(!vector2::Geometry(almostStraight) && vector2::ValidThreePointArc(almostStraight), "nearly collinear arcs on both sides use straight fallback");
        }
        const vector2::ThreePointArc nearMajor{{0, 0}, {20, 0}, {30, 0.001}};
        const auto nearMajorGeometry = vector2::Geometry(nearMajor);
        Check(nearMajorGeometry && std::abs(nearMajorGeometry->sweep) > vector2::ArcPi,
              "near-collinear major arc remains curved");
        Check(!vector2::ValidThreePointArc({{0, 0}, {20, 0}, {20, 0}}) &&
              !vector2::ValidThreePointArc({{0, 0}, {20, 0}, {10, std::numeric_limits<double>::infinity()}}),
              "coincident and non-finite straight arcs are invalid");

        wxString path = wxFileName::CreateTempFileName("vector2-straight-arc");
        Check(!path.empty(), "create straight arc SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document document;
            document.layers[0].elements.push_back(grouped);
            document.layers[0].elements.push_back(outside);
            document.layers[0].elements.push_back(vector2::Element{vector2::ThreePointArc{{0, 0}, {20, 0}, {10, 1e-13}}});
            vector2::Document loaded;
            Check(vector2::SaveSvg(document, path, error) && vector2::LoadSvg(path, loaded, error), "round-trip straight arcs including grouped and nearly collinear arcs");
            const auto* group = loaded.layers[0].elements.empty() ? nullptr : vector2::As<vector2::Group>(loaded.layers[0].elements[0]);
            const auto* nested = group && !group->children.empty() ? vector2::As<vector2::ThreePointArc>(group->children[0]) : nullptr;
            Check(nested && nested->start.x == 0 && nested->middle.x == 10 && nested->end.x == 20,
                  "straight arc round-trip preserves construction points and type");
            wxString svg;
            wxFile saved(path);
            Check(saved.IsOpened() && saved.ReadAll(&svg), "read straight arc SVG");
            saved.Close();
            Check(svg.Contains("d=\"M 0 0 L 10 0 L 20 0\"") && svg.Contains("v2:arc=\"three-point\""),
                  "straight arc SVG contains ordinary segments and construction metadata");
            Check(svg.Replace("L 10 0 L 20 0", "L 11 0 L 20 0", false) == 1, "alter straight arc SVG path");
            wxFile changed(path, wxFile::write);
            Check(changed.IsOpened() && changed.Write(svg), "write inconsistent straight arc SVG");
            changed.Close();
            Check(!vector2::LoadSvg(path, loaded, error) && !error.empty(), "reject inconsistent straight arc path");
            document.layers[0].elements.push_back(vector2::Element{vector2::ThreePointArc{{0, 0}, {20, 0}, {20, 0}}});
            Check(!vector2::SaveSvg(document, path, error) && !error.empty(), "reject coincident straight arc on save");
            Check(wxRemoveFile(path), "remove straight arc SVG fixture");
        }
    }

    {
        vector2::Text text{{10, 25}, wxString::FromUTF8("  H\xc3\xa9llo \xf0\x9f\x98\x80 & <world>  "), "Test Font", 5, 40, 6, 1, true, true};
        vector2::DrawingState state;
        vector2::Text pending = text;
        pending.content.clear();
        Check(state.BeginText(pending) && !state.IsModified() && state.UpdateText(text), "begin and type text without a document edit");
        state.SetLayerVisible(0, false);
        Check(!state.FinishText() && state.PendingText(), "hidden layer keeps text pending");
        state.SetLayerVisible(0, true);
        Check(state.FinishText() && state.IsModified(), "finish text on its original layer");
        Check(state.SelectTouch({25, 23}, 0) && state.FinishSelection(), "select text by its measured box");
        state.MoveClick({0, 0}); state.MoveClick({2, 3});
        const auto* moved = vector2::As<vector2::Text>(state.GetDocument().layers[0].elements[0]);
        Check(moved && moved->position.x == 12 && moved->position.y == 28 && moved->content == text.content,
              "move text preserves content and style");
        state.Undo();
        state.Undo();
        Check(state.GetDocument().layers[0].elements.empty(), "undo text creation");
        state.Redo();
        Check(state.GetDocument().layers[0].elements.size() == 1, "redo text creation");
        const vector2::Element element{text};
        Check(vector2::TextTop(text) == 20 && vector2::TextBottom(text) == 26 &&
              vector2::HitTest(element, {25, 20}, 0) && vector2::HitTest(element, {25, 26}, 0) &&
              !vector2::HitTest(element, {25, 19}, 0), "text bounds include ascent and descent around the baseline");
        std::vector<vector2::Point> anchors;
        vector2::ForEachPoint(element, [&](const vector2::Point& point) { anchors.push_back(point); });
        Check(anchors.size() == 1 && anchors[0].x == 10 && anchors[0].y == 25, "text selection and snapping anchor is its baseline");
        Check(vector2::ElementInBox(element, 15, 21, 17, 22, true) &&
              !vector2::ElementInBox(element, 15, 21, 17, 22, false) &&
              vector2::ElementInBox(element, 10, 20, 50, 26, false), "text crossing and window selection use text bounds");
        const vector2::Element group{vector2::Group{{element}}};
        Check(vector2::HitTest(group, {25, 23}, 0) && vector2::ElementInBox(group, 15, 21, 17, 22, true),
              "group selection reaches text bounds");
        vector2::Text invalid = text;
        invalid.content = "two\nlines";
        Check(!vector2::ValidText(invalid), "multiline text is invalid");
        invalid = text;
        invalid.family = "bad\nfont";
        Check(!vector2::ValidText(invalid), "invalid font family is rejected");
        wxString path = wxFileName::CreateTempFileName("vector2-text");
        Check(!path.empty(), "create text SVG fixture");
        if (!path.empty()) {
            wxString error;
            vector2::Document loaded;
            vector2::Document document = state.GetDocument();
            vector2::Text spaces = text;
            spaces.content = "   ";
            document.layers[0].elements.push_back(vector2::Element{spaces});
            document.layers[0].elements.push_back(group);
            Check(vector2::SaveSvg(document, path, error) && vector2::LoadSvg(path, loaded, error), "round-trip SVG text");
            const auto* restored = loaded.layers[0].elements.empty() ? nullptr : vector2::As<vector2::Text>(loaded.layers[0].elements[0]);
            Check(restored && restored->content == text.content && restored->family == text.family && restored->bold && restored->italic &&
                  restored->position.x == text.position.x && restored->position.y == 25 && restored->width == text.width,
                  "SVG preserves text, baseline, whitespace, style and bounds");
            const auto* restoredSpaces = loaded.layers[0].elements.size() > 1 ? vector2::As<vector2::Text>(loaded.layers[0].elements[1]) : nullptr;
            const auto* restoredGroup = loaded.layers[0].elements.size() > 2 ? vector2::As<vector2::Group>(loaded.layers[0].elements[2]) : nullptr;
            Check(restoredSpaces && restoredSpaces->content == "   " && restoredGroup &&
                  vector2::As<vector2::Text>(restoredGroup->children[0]), "SVG preserves whitespace-only and grouped text");
            wxString svg;
            wxFile saved(path);
            Check(saved.IsOpened() && saved.ReadAll(&svg), "read text SVG");
            saved.Close();
            Check(svg.Contains("<text") && svg.Contains("xml:space=\"preserve\"") && svg.Contains("&amp;") &&
                  svg.Contains("y=\"25\"") && svg.Contains("v2:top=\"20\""), "SVG preserves baseline and previous top-based metadata");
            wxString legacySvg = svg;
            Check(legacySvg.Replace("y=\"25\"", "y=\"30\"", false) == 1 &&
                  legacySvg.Replace("v2:top=\"20\"", "v2:top=\"25\"", false) == 1, "prepare legacy positioned text");
            wxFile legacy(path, wxFile::write);
            Check(legacy.IsOpened() && legacy.Write(legacySvg), "write legacy SVG fixture");
            legacy.Close();
            Check(vector2::LoadSvg(path, loaded, error), "load previous top-based SVG text");
            const auto* oldText = loaded.layers[0].elements.empty() ? nullptr : vector2::As<vector2::Text>(loaded.layers[0].elements[0]);
            Check(oldText && oldText->position.y == 30 && vector2::TextTop(*oldText) == 25,
                  "legacy SVG keeps its baseline and top position");
            Check(svg.Replace("v2:height=\"6\"", "v2:height=\"7\"", false) == 1, "alter text bounds");
            wxFile changed(path, wxFile::write);
            Check(changed.IsOpened() && changed.Write(svg), "write inconsistent text SVG");
            changed.Close();
            Check(!vector2::LoadSvg(path, loaded, error) && !error.empty(), "reject inconsistent text baseline");
            Check(wxRemoveFile(path), "remove text SVG fixture");
        }
    }

    vector2::Document original;
    original.pageWidthMm = 210;
    original.pageHeightMm = 297;
    original.drawingScale = 50;
    original.layers[0].elements.push_back(vector2::Element{vector2::Line{{-10.25, 0.125}, {10500, 14850}}});
    original.layers[0].elements.push_back(vector2::Element{vector2::Polyline{{{-1.25, 2.5}, {30, 40}, {50, -60}, {-1.25, 2.5}}}});
    vector2::Group inner;
    inner.children.push_back(vector2::Element{vector2::Line{{1, 2}, {3, 4}}});
    vector2::Group outer;
    outer.children.push_back(vector2::Element{vector2::Polyline{{{5, 6}, {7, 8}}}});
    outer.children.push_back(vector2::Element{std::move(inner)});
    original.layers[0].elements.push_back(vector2::Element{std::move(outer)});
    original.layers.push_back(vector2::Layer{"Notes & <hidden>", false,
        {vector2::Element{vector2::Line{{0, 0}, {5, 5}}}}});
    wxString path = wxFileName::CreateTempFileName("vector2-test");
    Check(!path.empty(), "create temporary SVG file");
    if (!path.empty()) {
        wxString error;
        Check(vector2::SaveSvg(original, path, error), "save SVG");
        vector2::Document invalid = original;
        std::get<vector2::Line>(invalid.layers[0].elements[0].shape).start.x = std::numeric_limits<double>::infinity();
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "invalid save reports error");
        invalid = original;
        std::get<vector2::Polyline>(invalid.layers[0].elements[1].shape).points[1].y = std::numeric_limits<double>::infinity();
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "invalid polyline save reports error");
        invalid = original;
        std::get<vector2::Polyline>(invalid.layers[0].elements[1].shape).points.resize(1);
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "one-point polyline cannot be saved");
        invalid = original;
        std::get<vector2::Group>(invalid.layers[0].elements[2].shape).children.clear();
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "empty group cannot be saved");
        invalid = original;
        {
            vector2::Element deep{vector2::Line{{0, 0}, {1, 1}}};
            for (int i = 0; i < 70; ++i) {
                vector2::Group wrap;
                wrap.children.push_back(std::move(deep));
                deep = vector2::Element{std::move(wrap)};
            }
            invalid.layers[0].elements.push_back(std::move(deep));
        }
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "excessively nested groups cannot be saved");
        vector2::Document loaded;
        Check(vector2::LoadSvg(path, loaded, error), "failed save preserves existing SVG");
        Check(loaded.pageWidthMm == 210 && loaded.pageHeightMm == 297 && loaded.drawingScale == 50,
            "preserve page and scale");
        Check(loaded.layers.size() == 2 && loaded.layers[0].name == "Layer 1" && loaded.layers[0].visible &&
              loaded.layers[1].name == "Notes & <hidden>" && !loaded.layers[1].visible &&
              loaded.layers[1].elements.size() == 1, "preserve layer names, order and visibility");
        const auto& loadedElements = loaded.layers[0].elements;
        Check(loadedElements.size() == 3, "preserve element count");
        if (const auto* line = loadedElements.empty() ? nullptr : vector2::As<vector2::Line>(loadedElements[0])) {
            Check(line->start.x == -10.25 && line->start.y == 0.125 &&
                line->end.x == 10500 && line->end.y == 14850,
                "preserve line coordinates including outside page");
        } else {
            Check(false, "first element is a line");
        }
        const auto* poly = PolylineAt(loaded, 1);
        Check(poly && poly->points.size() == 4, "preserve polyline as one element");
        if (poly && poly->points.size() == 4) {
            Check(poly->points[0].x == -1.25 && poly->points[0].y == 2.5 &&
                  poly->points[2].y == -60 && poly->points[3].x == -1.25,
                  "preserve polyline coordinates and closed endpoint");
        }
        Check(loadedElements.size() == 3 && vector2::As<vector2::Group>(loadedElements[2]) != nullptr, "preserve group");
        if (loadedElements.size() == 3) {
            const auto* outerGroup = vector2::As<vector2::Group>(loadedElements[2]);
            Check(outerGroup && outerGroup->children.size() == 2 &&
                  vector2::As<vector2::Group>(outerGroup->children[1]) != nullptr, "preserve nested group structure");
            int points = 0;
            vector2::ForEachPoint(loadedElements[2], [&](const vector2::Point&) { ++points; });
            Check(points == 4, "ForEachPoint visits nested group points");
        }
        wxString svg;
        {
            wxFile saved(path);
            Check(saved.IsOpened() && saved.ReadAll(&svg), "read saved SVG");
        }
        Check(svg.Contains("fill=\"none\""), "polyline SVG has no fill");
        for (const wxString& replacement : {wxString("1,2"), wxString("1,2 3,bad"), wxString("1,2 3,4,")}) {
            wxString malformed = svg;
            Check(malformed.Replace("-1.25,2.5 30,40 50,-60 -1.25,2.5", replacement) == 1, "replace polyline fixture points");
            wxFile fixture(path, wxFile::write);
            Check(fixture.IsOpened() && fixture.Write(malformed), "write malformed polyline fixture");
            fixture.Close();
            loaded = original;
            Check(!vector2::LoadSvg(path, loaded, error) && !error.empty() && PolylineAt(loaded, 1) &&
                  PolylineAt(loaded, 1)->points.size() == 4, "reject malformed polyline without changing document");
        }
        vector2::Document legacy = original;
        legacy.layers[0].elements.resize(1);
        legacy.layers.resize(1);
        Check(vector2::SaveSvg(legacy, path, error) && vector2::LoadSvg(path, loaded, error) &&
              loaded.layers.size() == 1 && loaded.layers[0].elements.size() == 1 &&
              vector2::As<vector2::Line>(loaded.layers[0].elements[0]), "line-only SVG remains supported");
        wxFile file(path, wxFile::write);
        Check(file.IsOpened(), "open unsupported SVG fixture");
        if (file.IsOpened()) {
            Check(file.Write("<svg xmlns=\"http://www.w3.org/2000/svg\"><circle cx=\"1\" cy=\"1\" r=\"1\"/></svg>"), "write fixture");
            file.Close();
            loaded = original;
            Check(!vector2::LoadSvg(path, loaded, error), "reject unsupported SVG");
            Check(!error.empty() && loaded.layers.size() == 2 && loaded.layers[0].elements.size() == 3, "failed load reports error without changing document");
        }
        Check(wxRemoveFile(path), "remove temporary SVG file");
    }
    if (failures) std::cerr << failures << " test(s) failed\n";
    return failures ? 1 : 0;
}
