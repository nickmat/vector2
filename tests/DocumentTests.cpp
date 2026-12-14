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

        // Crossing (drag left): points inside move, so elements with points outside deform.
        vector2::DrawingState cross = makeState();
        cross.MoveClick({11, 1});
        Check(cross.MoveClick({5, -1}) == MoveResult::Accepted && cross.SelectedPoints().size() == 1, "crossing selects points inside");
        cross.MoveClick({10, 0});
        Check(cross.MoveClick({10, 3}) == MoveResult::Done &&
              line(cross, 0, 0).start.y == 0 && line(cross, 0, 0).end.y == 3 && line(cross, 0, 1).start.y == 5,
              "crossing move deforms the element");

        // A crossing box that takes in a shared endpoint moves it for every element that uses it.
        vector2::DrawingState shared;
        shared.ConfirmPoint({0, 0}); shared.ConfirmPoint({10, 0});
        shared.ConfirmPoint({10, 0}); shared.ConfirmPoint({10, 10});
        shared.MoveClick({12, 2}); shared.MoveClick({8, -2});
        shared.MoveClick({10, 0}); shared.MoveClick({20, 0});
        Check(line(shared, 0, 0).end.x == 20 && line(shared, 0, 1).start.x == 20 && line(shared, 0, 1).end.x == 10,
              "points inside the box move together");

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
