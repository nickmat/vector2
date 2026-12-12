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
    Check(state.GetDocument().lines.size() == 1 && state.IsModified(), "commit line and mark dirty");
    Check(state.LastPoint() && state.LastPoint()->x == 30, "remember endpoint");
    state.MarkSaved();
    state.Undo();
    Check(state.GetDocument().lines.empty() && state.IsModified(), "undo saved line");
    state.Redo();
    Check(state.GetDocument().lines.size() == 1 && !state.IsModified(), "redo reaches saved state");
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
    Check(state.GetDocument().polylines.empty() && !state.IsModified(), "polyline remains a preview until finished");
    Check(state.FinishPolyline() && state.GetDocument().polylines.size() == 1 && state.IsModified(), "finish one polyline");
    Check(state.GetDocument().polylines[0].points.size() == 3 && state.LastPoint()->x == 40, "retain all vertices and last point");
    state.Undo();
    Check(state.GetDocument().polylines.empty() && !state.IsModified() && state.GetDocument().lines.size() == 1, "undo whole polyline, preserving line");
    state.Redo();
    Check(state.GetDocument().polylines.size() == 1 && state.GetDocument().polylines[0].points.size() == 3, "redo whole polyline");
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
    original.lines.push_back({{-10.25, 0.125}, {10500, 14850}});
    original.polylines.push_back({{{-1.25, 2.5}, {30, 40}, {50, -60}, {-1.25, 2.5}}});
    wxString path = wxFileName::CreateTempFileName("vector2-test");
    Check(!path.empty(), "create temporary SVG file");
    if (!path.empty()) {
        wxString error;
        Check(vector2::SaveSvg(original, path, error), "save SVG");
        vector2::Document invalid = original;
        invalid.lines[0].start.x = std::numeric_limits<double>::infinity();
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "invalid save reports error");
        invalid = original;
        invalid.polylines[0].points[1].y = std::numeric_limits<double>::infinity();
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "invalid polyline save reports error");
        invalid = original;
        invalid.polylines[0].points.resize(1);
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "one-point polyline cannot be saved");
        vector2::Document loaded;
        Check(vector2::LoadSvg(path, loaded, error), "failed save preserves existing SVG");
        Check(loaded.pageWidthMm == 210 && loaded.pageHeightMm == 297 && loaded.drawingScale == 50,
            "preserve page and scale");
        Check(loaded.lines.size() == 1, "preserve line count");
        if (loaded.lines.size() == 1) {
            Check(loaded.lines[0].start.x == -10.25 && loaded.lines[0].start.y == 0.125 &&
                loaded.lines[0].end.x == 10500 && loaded.lines[0].end.y == 14850,
                "preserve line coordinates including outside page");
        }
        Check(loaded.polylines.size() == 1 && loaded.polylines[0].points.size() == 4, "preserve polyline as one element");
        if (loaded.polylines.size() == 1 && loaded.polylines[0].points.size() == 4) {
            Check(loaded.polylines[0].points[0].x == -1.25 && loaded.polylines[0].points[0].y == 2.5 &&
                  loaded.polylines[0].points[2].y == -60 && loaded.polylines[0].points[3].x == -1.25,
                  "preserve polyline coordinates and closed endpoint");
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
            Check(!vector2::LoadSvg(path, loaded, error) && !error.empty() && loaded.polylines.size() == 1 &&
                  loaded.polylines[0].points.size() == 4, "reject malformed polyline without changing document");
        }
        vector2::Document legacy = original;
        legacy.polylines.clear();
        Check(vector2::SaveSvg(legacy, path, error) && vector2::LoadSvg(path, loaded, error) &&
              loaded.lines.size() == 1 && loaded.polylines.empty(), "line-only SVG remains supported");
        wxFile file(path, wxFile::write);
        Check(file.IsOpened(), "open unsupported SVG fixture");
        if (file.IsOpened()) {
            Check(file.Write("<svg xmlns=\"http://www.w3.org/2000/svg\"><circle cx=\"1\" cy=\"1\" r=\"1\"/></svg>"), "write fixture");
            file.Close();
            loaded = original;
            Check(!vector2::LoadSvg(path, loaded, error), "reject unsupported SVG");
            Check(!error.empty() && loaded.lines.size() == 1, "failed load reports error without changing document");
        }
        Check(wxRemoveFile(path), "remove temporary SVG file");
    }
    if (failures) std::cerr << failures << " test(s) failed\n";
    return failures ? 1 : 0;
}
