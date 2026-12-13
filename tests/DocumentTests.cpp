#include "Document.h"
#include "DrawingState.h"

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
std::size_t Lines(const vector2::DrawingState& s) { return vector2::CountOf<vector2::Line>(s.GetDocument().elements); }
std::size_t Polylines(const vector2::DrawingState& s) { return vector2::CountOf<vector2::Polyline>(s.GetDocument().elements); }
const vector2::Polyline* PolylineAt(const vector2::Document& d, std::size_t i) {
    return i < d.elements.size() ? vector2::As<vector2::Polyline>(d.elements[i]) : nullptr;
}
}

int main() {
    wxInitializer initializer;
    if (!initializer) {
        std::cerr << "Could not initialize wxWidgets\n";
        return 1;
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

    vector2::Document original;
    original.pageWidthMm = 210;
    original.pageHeightMm = 297;
    original.drawingScale = 50;
    original.elements.push_back(vector2::Element{vector2::Line{{-10.25, 0.125}, {10500, 14850}}});
    original.elements.push_back(vector2::Element{vector2::Polyline{{{-1.25, 2.5}, {30, 40}, {50, -60}, {-1.25, 2.5}}}});
    vector2::Group inner;
    inner.children.push_back(vector2::Element{vector2::Line{{1, 2}, {3, 4}}});
    vector2::Group outer;
    outer.children.push_back(vector2::Element{vector2::Polyline{{{5, 6}, {7, 8}}}});
    outer.children.push_back(vector2::Element{std::move(inner)});
    original.elements.push_back(vector2::Element{std::move(outer)});
    wxString path = wxFileName::CreateTempFileName("vector2-test");
    Check(!path.empty(), "create temporary SVG file");
    if (!path.empty()) {
        wxString error;
        Check(vector2::SaveSvg(original, path, error), "save SVG");
        vector2::Document invalid = original;
        std::get<vector2::Line>(invalid.elements[0].shape).start.x = std::numeric_limits<double>::infinity();
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "invalid save reports error");
        invalid = original;
        std::get<vector2::Polyline>(invalid.elements[1].shape).points[1].y = std::numeric_limits<double>::infinity();
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "invalid polyline save reports error");
        invalid = original;
        std::get<vector2::Polyline>(invalid.elements[1].shape).points.resize(1);
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "one-point polyline cannot be saved");
        invalid = original;
        std::get<vector2::Group>(invalid.elements[2].shape).children.clear();
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "empty group cannot be saved");
        invalid = original;
        {
            vector2::Element deep{vector2::Line{{0, 0}, {1, 1}}};
            for (int i = 0; i < 70; ++i) {
                vector2::Group wrap;
                wrap.children.push_back(std::move(deep));
                deep = vector2::Element{std::move(wrap)};
            }
            invalid.elements.push_back(std::move(deep));
        }
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "excessively nested groups cannot be saved");
        vector2::Document loaded;
        Check(vector2::LoadSvg(path, loaded, error), "failed save preserves existing SVG");
        Check(loaded.pageWidthMm == 210 && loaded.pageHeightMm == 297 && loaded.drawingScale == 50,
            "preserve page and scale");
        Check(loaded.elements.size() == 3, "preserve element count");
        if (const auto* line = loaded.elements.empty() ? nullptr : vector2::As<vector2::Line>(loaded.elements[0])) {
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
        Check(loaded.elements.size() == 3 && vector2::As<vector2::Group>(loaded.elements[2]) != nullptr, "preserve group");
        if (loaded.elements.size() == 3) {
            const auto* outerGroup = vector2::As<vector2::Group>(loaded.elements[2]);
            Check(outerGroup && outerGroup->children.size() == 2 &&
                  vector2::As<vector2::Group>(outerGroup->children[1]) != nullptr, "preserve nested group structure");
            int points = 0;
            vector2::ForEachPoint(loaded.elements[2], [&](const vector2::Point&) { ++points; });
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
        legacy.elements.resize(1);
        Check(vector2::SaveSvg(legacy, path, error) && vector2::LoadSvg(path, loaded, error) &&
              loaded.elements.size() == 1 && vector2::As<vector2::Line>(loaded.elements[0]), "line-only SVG remains supported");
        wxFile file(path, wxFile::write);
        Check(file.IsOpened(), "open unsupported SVG fixture");
        if (file.IsOpened()) {
            Check(file.Write("<svg xmlns=\"http://www.w3.org/2000/svg\"><circle cx=\"1\" cy=\"1\" r=\"1\"/></svg>"), "write fixture");
            file.Close();
            loaded = original;
            Check(!vector2::LoadSvg(path, loaded, error), "reject unsupported SVG");
            Check(!error.empty() && loaded.elements.size() == 3, "failed load reports error without changing document");
        }
        Check(wxRemoveFile(path), "remove temporary SVG file");
    }
    if (failures) std::cerr << failures << " test(s) failed\n";
    return failures ? 1 : 0;
}
