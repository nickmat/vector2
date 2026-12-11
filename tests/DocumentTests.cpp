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

    vector2::Document original;
    original.pageWidthMm = 210;
    original.pageHeightMm = 297;
    original.drawingScale = 50;
    original.lines.push_back({{-10.25, 0.125}, {10500, 14850}});
    wxString path = wxFileName::CreateTempFileName("vector2-test");
    Check(!path.empty(), "create temporary SVG file");
    if (!path.empty()) {
        wxString error;
        Check(vector2::SaveSvg(original, path, error), "save SVG");
        vector2::Document invalid = original;
        invalid.lines[0].start.x = std::numeric_limits<double>::infinity();
        Check(!vector2::SaveSvg(invalid, path, error) && !error.empty(), "invalid save reports error");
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
