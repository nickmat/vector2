#include "Editor.h"

#include <wx/dcmemory.h>
#include <wx/fileconf.h>
#include <wx/filename.h>
#include <wx/iconbndl.h>
#include <wx/toolbar.h>

#include <cmath>
#include <iostream>
#include <limits>
#include <memory>

class TestApp : public wxApp {
public:
    bool OnInit() override { return true; }
};
wxIMPLEMENT_APP_NO_MAIN(TestApp);

namespace {
int failures = 0;
std::size_t Lines(MainFrame* frame) {
    return vector2::CountOf<vector2::Line>(frame->State().GetDocument());
}
std::size_t Polylines(MainFrame* frame) {
    return vector2::CountOf<vector2::Polyline>(frame->State().GetDocument());
}
const vector2::Polyline* LastPolyline(MainFrame* frame) {
    const auto& elements = frame->State().GetDocument().layers.back().elements;
    for (auto it = elements.rbegin(); it != elements.rend(); ++it)
        if (const auto* polyline = vector2::As<vector2::Polyline>(*it)) return polyline;
    return nullptr;
}
void Check(bool condition, const char* message) {
    if (!condition) { std::cerr << "FAIL: " << message << '\n'; ++failures; }
}
void Mouse(DrawingCanvas* canvas, wxEventType type, int x, int y) {
    wxMouseEvent event(type);
    event.SetPosition(wxPoint(x, y));
    event.SetEventObject(canvas);
    canvas->GetEventHandler()->ProcessEvent(event);
}
void RunJump(DrawingCanvas* canvas, vector2::JumpKind kind, const wxString& first, const wxString& second, bool cancel = false, int menuId = wxID_NONE) {
    wxTheApp->CallAfter([=] {
        auto* x = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("jump-first", canvas));
        auto* y = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("jump-second", canvas));
        Check(x && y, "jump dialog exposes both input fields");
        if (!x || !y) return;
        x->SetValue(first);
        y->SetValue(second);
        auto* dialog = dynamic_cast<wxDialog*>(wxGetTopLevelParent(x));
        if (cancel) dialog->EndModal(wxID_CANCEL);
        else {
            wxCommandEvent ok(wxEVT_BUTTON, wxID_OK);
            dialog->GetEventHandler()->ProcessEvent(ok);
        }
    });
    if (menuId == wxID_NONE) canvas->Jump(kind);
    else {
        wxCommandEvent event(wxEVT_MENU, menuId);
        canvas->GetEventHandler()->ProcessEvent(event);
    }
}
void Character(DrawingCanvas* canvas, int key, wxChar unicode) {
    wxKeyEvent event(wxEVT_CHAR);
    event.m_keyCode = key;
    event.m_uniChar = unicode;
    canvas->GetEventHandler()->ProcessEvent(event);
}
void Wheel(DrawingCanvas* canvas, int rotation, bool control, bool shift = false) {
    wxMouseEvent event(wxEVT_MOUSEWHEEL);
    event.SetPosition(wxPoint(400, 250));
    event.m_wheelRotation = rotation;
    event.m_wheelDelta = 120;
    event.SetControlDown(control);
    event.SetShiftDown(shift);
    canvas->GetEventHandler()->ProcessEvent(event);
}
wxImage RenderGrid(vector2::GridMode mode, double offsetX = 3, double offsetY = 7, double zoom = 2, int dotSize = 2) {
    wxBitmap bitmap(70, 70);
    wxMemoryDC dc(bitmap);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    {
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (gc) vector2::DrawGrid(*gc, mode, 70, 70, offsetX, offsetY, zoom, dotSize);
        else Check(false, "create grid graphics context");
    }
    dc.SelectObject(wxNullBitmap);
    return bitmap.ConvertToImage();
}
wxImage RenderMove(const vector2::DrawingState& state, const std::optional<vector2::Point>& candidate = {}, bool groupMode = false, bool mirrorMode = false, bool stretchMode = false) {
    wxBitmap bitmap(160, 160);
    wxMemoryDC dc(bitmap);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    {
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (gc) {
            vector2::DrawDocumentElements(*gc, state, !groupMode && !mirrorMode && !stretchMode, groupMode || mirrorMode || stretchMode,
                                          candidate, 10, 10, 4, false, mirrorMode, false, stretchMode);
            vector2::DrawSelectionBox(*gc, state, candidate, 10, 10, 4, stretchMode);
        } else Check(false, "create move graphics context");
    }
    dc.SelectObject(wxNullBitmap);
    return bitmap.ConvertToImage();
}
wxImage RenderRotationGuide() {
    wxBitmap bitmap(100, 100);
    wxMemoryDC dc(bitmap);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    {
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (gc) vector2::DrawRotationGuide(*gc, {5, 10}, {20, 10}, 10, 10, 4);
        else Check(false, "create rotation guide graphics context");
    }
    dc.SelectObject(wxNullBitmap);
    return bitmap.ConvertToImage();
}
wxImage RenderPolygonPreview(bool closed) {
    wxBitmap bitmap(160, 160);
    wxMemoryDC dc(bitmap);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    {
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (gc) {
            gc->SetPen(wxPen(*wxBLACK, 2));
            vector2::DrawPolylinePreview(*gc, {{5, 5}, {25, 5}}, vector2::Point{25, 25}, closed, 10, 10, 4);
        } else Check(false, "create polygon preview graphics context");
    }
    dc.SelectObject(wxNullBitmap);
    return bitmap.ConvertToImage();
}
wxImage RenderBoxPreview(vector2::Point first, vector2::Point opposite) {
    wxBitmap bitmap(160, 160);
    wxMemoryDC dc(bitmap);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    {
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (gc) {
            gc->SetPen(wxPen(*wxBLACK, 2));
            vector2::DrawPolylinePreview(*gc, vector2::BoxPolygon(first, opposite).points, {}, true, 10, 10, 4);
        } else Check(false, "create box preview graphics context");
    }
    dc.SelectObject(wxNullBitmap);
    return bitmap.ConvertToImage();
}
wxImage RenderCirclePreview() {
    wxBitmap bitmap(100, 100);
    wxMemoryDC dc(bitmap);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    {
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (gc) {
            gc->SetPen(wxPen(*wxBLACK, 2));
            vector2::DrawCirclePreview(*gc, {10, 10}, {15, 10}, 10, 10, 4);
        } else Check(false, "create circle preview graphics context");
    }
    dc.SelectObject(wxNullBitmap);
    return bitmap.ConvertToImage();
}
wxImage RenderQuadrantPreview() {
    wxBitmap bitmap(160, 160);
    wxMemoryDC dc(bitmap);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    {
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (gc) {
            gc->SetPen(wxPen(*wxBLACK, 2));
            vector2::DrawQuadrantPreview(*gc, {15, 15}, {25, 15}, 10, 10, 4);
        } else Check(false, "create quadrant preview graphics context");
    }
    dc.SelectObject(wxNullBitmap);
    return bitmap.ConvertToImage();
}
wxImage RenderThreePointPreview(const vector2::ThreePointArc& arc) {
    wxBitmap bitmap(160, 160);
    wxMemoryDC dc(bitmap);
    dc.SetBackground(*wxWHITE_BRUSH);
    dc.Clear();
    {
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (gc) {
            gc->SetPen(wxPen(*wxBLACK, 2));
            vector2::DrawThreePointArc(*gc, arc, 10, 10, 4);
        } else Check(false, "create arc preview graphics context");
    }
    dc.SelectObject(wxNullBitmap);
    return bitmap.ConvertToImage();
}
wxImage RenderDrawingCursor() {
    wxBitmap bitmap(40, 40);
    wxMemoryDC dc(bitmap);
    dc.SetBackground(*wxBLACK_BRUSH);
    dc.Clear();
    {
        std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
        if (gc) vector2::DrawDrawingCursor(*gc, 20, 20, 6);
        else Check(false, "create drawing cursor graphics context");
    }
    dc.SelectObject(wxNullBitmap);
    return bitmap.ConvertToImage();
}
}

int main(int argc, char** argv) {
    if (!wxEntryStart(argc, argv)) return 1;
    if (!wxTheApp->CallOnInit()) { wxEntryCleanup(); return 1; }
    {
        using vector2::FormatCoordinates;
        using vector2::Point;
        const wxString degree = wxString::FromUTF8("\xc2\xb0");
        auto readout = FormatCoordinates({}, {});
        Check(readout.current == "--" && readout.last == "--" && readout.relative == "--" && readout.polar == "--",
              "coordinate readout handles absent points");
        readout = FormatCoordinates(Point{3, 4}, {});
        Check(readout.current == "3.00, 4.00 mm" && readout.last == "--" && readout.relative == "--",
              "current is absolute even before a last point exists");
        readout = FormatCoordinates({}, Point{3, 4});
        Check(readout.current == "--" && readout.last == "3.00, 4.00 mm" && readout.relative == "--" && readout.polar == "--",
              "last remains available when the current point is absent");
        readout = FormatCoordinates(Point{3, 4}, Point{3, 4});
        Check(readout.relative == "0.00, 0.00 mm" && readout.polar == "0.00 mm, --", "coincident points have undefined angle");
        const Point points[] = {{1, 0}, {0, 1}, {-1, 0}, {0, -1}, {1, 1}, {-1, 1}, {-1, -1}, {1, -1}};
        const char* angles[] = {"0.00", "90.00", "180.00", "270.00", "45.00", "135.00", "225.00", "315.00"};
        for (int i = 0; i < 8; ++i) {
            readout = FormatCoordinates(points[i], Point{0, 0});
            Check(readout.polar.EndsWith(wxString(angles[i]) + degree), "polar angle is clockwise from east in each octant");
        }
        readout = FormatCoordinates(Point{-2, 8}, Point{1, 4});
        Check(readout.relative == "-3.00, 4.00 mm" && readout.polar.StartsWith("5.00 mm, "),
              "relative and polar coordinates use current minus last");
        readout = FormatCoordinates(Point{1, -0.000001}, Point{0, 0});
        Check(readout.polar.EndsWith("0.00" + degree) && !readout.relative.Contains("-0.00"),
              "rounded angle wraps at 360 and negative zero is suppressed");
        const double maximum = std::numeric_limits<double>::max();
        readout = FormatCoordinates(Point{maximum, 0}, Point{-maximum, 0});
        Check(readout.relative == "--" && readout.polar == "--", "overflowing displacement is unavailable");
    }
    Check(vector2::GridScreenSpacing(vector2::GridMode::Visible, 2) == 10, "visible spacing matches snap spacing");
    Check(vector2::GridScreenSpacing(vector2::GridMode::Visible, 0.001) == 15.625, "dense grid thins by powers of five");
    Check(vector2::GridScreenSpacing(vector2::GridMode::Visible, 1, 6) == 25, "larger dots do not overlap at high DPI");
    Check(vector2::GridScreenSpacing(vector2::GridMode::Hidden, 2) == 0, "hidden grid has no spacing");
    Check(vector2::GridDotSize(10, 2) == 2 && vector2::GridDotSize(20, 2) == 3 &&
          vector2::GridDotSize(40, 2) == 6 && vector2::GridDotSize(100, 2) == 6,
          "smaller dots grow with displayed spacing within bounds");
    Check(vector2::GridDotSize(20, 4) == 4 && vector2::GridDotSize(50, 4) == 8 &&
          vector2::GridDotSize(100, 4) == 12, "dot size respects DPI-aware limits");
    const auto negative = vector2::GridPositions(40, -7, 10);
    Check(negative.size() == 4 && negative[0] == 3 && negative[1] == 13, "grid remains aligned when panned across origin");
    const wxImage cursor = RenderDrawingCursor();
    Check(cursor.IsOk(), "render drawing cursor");
    if (cursor.IsOk()) {
        Check(cursor.GetBlue(17, 17) > cursor.GetRed(17, 17) &&
              cursor.GetBlue(17, 23) > cursor.GetRed(17, 23), "drawing cursor has blue diagonal arms");
        Check(cursor.GetRed(20, 25) == 0 && cursor.GetGreen(20, 25) == 0 &&
              cursor.GetBlue(20, 25) == 0, "drawing cursor does not have vertical arms");
    }
    vector2::Document moveDocument;
    moveDocument.drawingScale = 4;
    moveDocument.layers[0].elements.push_back(vector2::Element{vector2::Line{{5, 10}, {25, 10}}});
    moveDocument.layers[0].elements.push_back(vector2::Element{vector2::Line{{5, 30}, {25, 30}}});
    vector2::DrawingState moveState;
    moveState.Reset(moveDocument);
    const wxImage unselected = RenderMove(moveState);
    const wxImage rotationGuide = RenderRotationGuide();
    bool guideInk = false;
    if (rotationGuide.IsOk())
        for (int x = 30; x <= 90; ++x)
            for (int y = 49; y <= 51; ++y)
                guideInk = guideInk || rotationGuide.GetBlue(x, y) > rotationGuide.GetRed(x, y);
    Check(guideInk && rotationGuide.GetRed(30, 30) == 255, "rotation guide draws between centre and candidate");
    moveState.MoveClick({0, 5});
    const wxImage selecting = RenderMove(moveState, vector2::Point{30, 15});
    moveState.MoveClick({30, 15});
    const wxImage selected = RenderMove(moveState, vector2::Point{30, 15});
    const wxImage groupSelected = RenderMove(moveState, vector2::Point{30, 15}, true);
    Check(unselected.IsOk() && selected.IsOk() && groupSelected.IsOk(), "render move and group selections");
    if (unselected.IsOk() && selected.IsOk() && groupSelected.IsOk()) {
        Check(groupSelected.GetRed(50, 50) == selected.GetRed(50, 50) &&
              groupSelected.GetRed(50, 49) == selected.GetRed(50, 49), "group selection uses the same thin grey stroke as move");
        Check(groupSelected.GetRed(50, 30) == 255 && groupSelected.GetGreen(50, 30) == 255 &&
              groupSelected.GetBlue(50, 30) == 255, "completed group selection box is not drawn");
        Check(selected.GetRed(50, 50) > unselected.GetRed(50, 50) && selected.GetRed(50, 50) < 230,
              "selected line is lighter than normal geometry");
        Check(selected.GetRed(50, 49) > unselected.GetRed(50, 49), "selected line is thinner than normal geometry");
        Check(selected.GetRed(50, 130) == unselected.GetRed(50, 130), "unselected line retains its normal appearance");
        bool boxVisible = false;
        bool boxRemoved = true;
        for (int x = 20; x < 120; ++x) {
            boxVisible = boxVisible || selecting.GetRed(x, 30) < 250 || selecting.GetGreen(x, 30) < 250;
            boxRemoved = boxRemoved && selected.GetRed(x, 30) == 255 && selected.GetGreen(x, 30) == 255 && selected.GetBlue(x, 30) == 255;
        }
        Check(boxVisible && boxRemoved, "selection box disappears after the second corner");
    }
    vector2::DrawingState touchState;
    touchState.Reset(moveDocument);
    touchState.MoveClick({15, 10});
    Check(touchState.SelectTouch({15, 10}, 1), "select line for touch rendering");
    const wxImage touchSelected = RenderMove(touchState, vector2::Point{30, 15});
    Check(touchSelected.IsOk() && touchSelected.GetRed(50, 50) == selected.GetRed(50, 50) &&
          touchSelected.GetRed(50, 30) == 255, "touch selection renders thin grey geometry without a box");
    moveState.MoveClick({0, 0});
    const wxImage preview = RenderMove(moveState, vector2::Point{0, 10});
    const auto rotatedPreview = moveState.RotatedPreview({0, 10});
    const auto* previewRotatedLine = rotatedPreview.empty() ? nullptr : vector2::As<vector2::Line>(rotatedPreview[0]);
    Check(previewRotatedLine && std::abs(previewRotatedLine->start.x + 10) < 1e-8 &&
          std::abs(previewRotatedLine->start.y - 5) < 1e-8, "rotation preview transforms selected line");
    Check(preview.IsOk(), "render move preview");
    if (preview.IsOk()) {
        bool blue = false;
        for (int x = 30; x < 100; ++x)
            for (int y = 88; y <= 92; ++y)
                blue = blue || preview.GetBlue(x, y) > preview.GetRed(x, y);
        Check(blue, "move preview draws translated selected geometry");
        Check(preview.GetRed(10, 30) == 255 && preview.GetGreen(10, 30) == 255 && preview.GetBlue(10, 30) == 255,
              "move preview does not draw a from-to guide line");
    }
    vector2::DrawingState mirrorRender;
    mirrorRender.Reset(moveDocument);
    Check(mirrorRender.SelectTouch({15, 10}, 0.1) && mirrorRender.FinishSelection() &&
          mirrorRender.MoveClick({0, 20}) == vector2::MoveResult::Accepted, "prepare reflected preview rendering");
    const wxImage mirrorPreview = RenderMove(mirrorRender, vector2::Point{30, 20}, false, true);
    bool mirrorInk = false;
    if (mirrorPreview.IsOk())
        for (int x = 30; x < 100; ++x)
            for (int y = 128; y <= 132; ++y)
                mirrorInk = mirrorInk || mirrorPreview.GetBlue(x, y) > mirrorPreview.GetRed(x, y);
    Check(mirrorInk, "mirror preview draws reflected geometry in blue");
    vector2::DrawingState stretchRender;
    stretchRender.Reset(moveDocument);
    Check(stretchRender.SelectTouch({25, 10}, 0.1, true) && stretchRender.FinishSelection() &&
          stretchRender.MoveClick({0, 0}, true) == vector2::MoveResult::Accepted, "prepare stretch preview rendering");
    const wxImage stretchPreview = RenderMove(stretchRender, vector2::Point{0, 10}, false, false, true);
    const wxImage stretchMarkers = RenderMove(stretchRender, {}, false, false, true);
    bool stretchInk = false;
    if (stretchPreview.IsOk())
        for (int x = 65; x <= 75; ++x)
            for (int y = 65; y <= 75; ++y)
                stretchInk = stretchInk || stretchPreview.GetBlue(x, y) > stretchPreview.GetRed(x, y);
    Check(stretchInk && stretchMarkers.IsOk() && stretchMarkers.GetBlue(110, 50) > stretchMarkers.GetRed(110, 50) &&
          stretchMarkers.GetBlue(30, 50) == stretchMarkers.GetRed(30, 50),
          "stretch draws a deformed preview and marks only the selected point");
    vector2::Document polygonDocument;
    polygonDocument.drawingScale = 4;
    polygonDocument.layers[0].elements.push_back(vector2::Element{vector2::Polygon{{{5, 5}, {25, 5}, {25, 25}}}});
    vector2::DrawingState polygonRender;
    polygonRender.Reset(polygonDocument);
    const wxImage polygonImage = RenderMove(polygonRender);
    const wxImage polygonPreview = RenderPolygonPreview(true);
    const wxImage openPreview = RenderPolygonPreview(false);
    const wxImage boxPreview = RenderBoxPreview({5, 5}, {25, 25});
    const wxImage reverseBoxPreview = RenderBoxPreview({25, 25}, {5, 5});
    Check(boxPreview.IsOk() && reverseBoxPreview.IsOk() && boxPreview.GetRed(70, 30) < 230 &&
          boxPreview.GetRed(110, 70) < 230 && boxPreview.GetRed(70, 110) < 230 && boxPreview.GetRed(30, 70) < 230 &&
          boxPreview.GetRed(70, 70) == 255 && reverseBoxPreview.GetRed(30, 70) < 230,
          "box preview draws four unfilled edges in either direction");
    Check(polygonImage.IsOk() && polygonPreview.IsOk() && openPreview.IsOk() &&
          polygonImage.GetRed(70, 70) < 230 && polygonPreview.GetRed(70, 70) < 230 && openPreview.GetRed(70, 70) == 255 &&
          polygonImage.GetRed(85, 55) == 255, "polygon and preview draw closing edge without filling interior");
    Check(polygonRender.SelectTouch({15, 15}, 0.1) && polygonRender.FinishSelection(), "select polygon closing edge for rendering");
    polygonRender.MoveClick({0, 0});
    const wxImage polygonMove = RenderMove(polygonRender, vector2::Point{0, 10});
    Check(polygonMove.IsOk() && polygonMove.GetBlue(70, 110) > polygonMove.GetRed(70, 110),
          "move preview draws polygon closing edge");
    vector2::Document circleDocument;
    circleDocument.drawingScale = 4;
    circleDocument.layers[0].elements.push_back(vector2::Element{vector2::Circle{{10, 10}, 5}});
    vector2::DrawingState circleRender;
    circleRender.Reset(circleDocument);
    const wxImage circleNormal = RenderMove(circleRender);
    const wxImage circlePreview = RenderCirclePreview();
    Check(circleNormal.IsOk() && circlePreview.IsOk() && circleNormal.GetRed(50, 30) < 230 &&
          circleNormal.GetRed(50, 50) == 255 && circlePreview.GetRed(50, 30) < 230 &&
          circlePreview.GetRed(50, 50) == 255, "circle and preview render an unfilled circumference");
    Check(circleRender.SelectTouch({15, 10}, 0.1), "select circle for rendering");
    const wxImage circleSelected = RenderMove(circleRender);
    Check(circleSelected.IsOk() && circleSelected.GetRed(50, 30) > circleNormal.GetRed(50, 30) &&
          circleSelected.GetRed(50, 30) < 230, "selected circle renders in thin grey");
    vector2::Document arcDocument;
    arcDocument.drawingScale = 4;
    arcDocument.layers[0].elements.push_back(vector2::Element{vector2::CentreArc{{15, 15}, {25, 15}, {15, 25}}});
    vector2::DrawingState arcRender;
    arcRender.Reset(arcDocument);
    const wxImage arcImage = RenderMove(arcRender);
    const wxImage quadrantPreview = RenderQuadrantPreview();
    Check(arcImage.IsOk() && quadrantPreview.IsOk() && arcImage.GetRed(98, 98) < 230 &&
          arcImage.GetRed(42, 42) == 255 && quadrantPreview.GetRed(98, 98) < 230 && quadrantPreview.GetRed(42, 42) == 255,
          "quadrant preview and centre arc render the same clockwise quarter");
    arcDocument.layers[0].elements[0] = vector2::Element{vector2::ThreePointArc{{25, 15}, {15, 25}, {5, 15}}};
    arcRender.Reset(arcDocument);
    const wxImage majorArcImage = RenderMove(arcRender);
    Check(majorArcImage.IsOk() && majorArcImage.GetRed(42, 42) < 230 && majorArcImage.GetRed(98, 98) == 255,
          "three-point major arc renders through its middle rather than the short quadrant");
    for (double y : {10.0, 10.0000000000001, 9.9999999999999, 10.001, 9.999}) {
        const vector2::ThreePointArc straightArc{{5, 10}, {25, 10}, {15, y}};
        arcDocument.layers[0].elements[0] = vector2::Element{straightArc};
        arcRender.Reset(arcDocument);
        const wxImage completed = RenderMove(arcRender);
        const wxImage pending = RenderThreePointPreview(straightArc);
        Check(completed.IsOk() && pending.IsOk() && completed.GetRed(40, 50) < 230 &&
              completed.GetRed(80, 50) < 230 && pending.GetRed(40, 50) < 230 && pending.GetRed(80, 50) < 230,
              "straight and nearly straight arcs render both segments in preview and document");
    }
    const vector2::ThreePointArc nearMajor{{10, 10}, {20, 10}, {5, 9}};
    const wxImage majorPreview = RenderThreePointPreview(nearMajor);
    Check(majorPreview.IsOk() && majorPreview.GetRed(70, 50) == 255,
          "near-collinear major arc preview does not draw the short chord");
    const wxImage curvedPreview = RenderThreePointPreview({{5, 10}, {25, 10}, {15, 11}});
    Check(curvedPreview.IsOk() && curvedPreview.GetRed(70, 54) < 230 && curvedPreview.GetRed(70, 50) == 255,
          "visibly curved minor arc is not flattened");
    const wxImage outsidePreview = RenderThreePointPreview({{10, 10}, {20, 10}, {5, 10}});
    Check(outsidePreview.IsOk() && outsidePreview.GetRed(35, 50) < 230,
          "straight preview includes the segment beyond the endpoints");
    const wxImage visible = RenderGrid(vector2::GridMode::Visible);
    const wxImage hidden = RenderGrid(vector2::GridMode::Hidden);
    Check(visible.IsOk() && hidden.IsOk(), "render grid bitmaps");
    if (visible.IsOk() && hidden.IsOk()) {
        Check(visible.GetRed(3, 7) >= 180 && visible.GetRed(3, 7) <= 190, "grid dots use the lighter grey");
        Check(visible.GetRed(3, 7) < 230 && visible.GetRed(13, 7) < 230 && visible.GetRed(43, 7) < 230, "major row displays every dot");
        Check(visible.GetRed(2, 6) < 230 && visible.GetRed(3, 7) < 230 &&
              visible.GetRed(1, 7) == 255 && visible.GetRed(4, 7) == 255,
              "two-pixel dot is aligned on its grid point");
        Check(visible.GetRed(3, 17) < 230 && visible.GetRed(53, 17) < 230 && visible.GetRed(13, 17) == 255 && visible.GetRed(43, 17) == 255, "minor row displays every fifth dot");
        Check(visible.GetRed(13, 57) < 230 && visible.GetRed(53, 57) < 230, "next major row displays every dot");
        Check(hidden.GetRed(3, 7) == 255, "hidden mode renders no dots");
        const wxImage panned = RenderGrid(vector2::GridMode::Visible, -7, -3);
        Check(panned.IsOk() && panned.GetRed(43, 7) < 230 && panned.GetRed(3, 47) < 230 && panned.GetRed(3, 7) == 255, "panning preserves major and minor alignment");
        const wxImage zoomed = RenderGrid(vector2::GridMode::Visible, 10, 10, 0.5);
        Check(zoomed.IsOk() && zoomed.GetRed(10, 10) < 230 && zoomed.GetRed(9, 9) < 230 &&
              zoomed.GetRed(11, 10) == 255 && zoomed.GetRed(23, 23) < 230,
              "zoomed-out grid retains small major intersections");
        const wxImage zoomedIn = RenderGrid(vector2::GridMode::Visible, 3, 7, 4);
        Check(zoomedIn.IsOk() && zoomedIn.GetRed(2, 6) < 230 && zoomedIn.GetRed(4, 8) < 230 &&
              zoomedIn.GetRed(1, 7) == 255 && zoomedIn.GetRed(5, 7) == 255,
              "dots grow from two to three pixels as spacing doubles");
        const wxImage highDpi = RenderGrid(vector2::GridMode::Visible, 10, 10, 4, 4);
        Check(highDpi.IsOk() && highDpi.GetRed(8, 8) < 230 && highDpi.GetRed(11, 11) < 230 &&
              highDpi.GetRed(7, 10) == 255 && highDpi.GetRed(12, 10) == 255,
              "DPI-scaled dot uses the supplied minimum size");
    }
    const wxString configPath = wxFileName::CreateTempFileName("vector2-config");
    Check(!configPath.empty(), "create isolated editor configuration");
    auto* previousConfig = wxConfigBase::Set(new wxFileConfig("", "", configPath, "", wxCONFIG_USE_LOCAL_FILE));
    auto* frame = new MainFrame();
    frame->Show();
    wxTheApp->Yield();
    Check(frame->GetIcons().GetIconCount() >= 2, "window has a multi-size application icon");
    Check(frame->GetIcons().GetIcon(wxSize(16, 16), wxIconBundle::FALLBACK_NONE).IsOk(), "16 pixel icon is available");
    Check(frame->GetIcons().GetIcon(wxSize(48, 48), wxIconBundle::FALLBACK_NONE).IsOk(), "48 pixel icon is available");
    DrawingCanvas* canvas = nullptr;
    for (auto* child : frame->GetChildren()) {
        if ((canvas = dynamic_cast<DrawingCanvas*>(child))) break;
    }
    Check(canvas != nullptr, "find drawing canvas");
    if (canvas) {
        using namespace vector2;
        Document doc;
        doc.layers[0].elements.push_back(Element{Line{{0, 0}, {10, 0}}});
        frame->State().Reset(doc);
        const int symbolId = frame->GetMenuBar()->FindMenuItem("Edit", "Create symbol");
        Check(symbolId != wxNOT_FOUND, "create symbol menu available");
        wxCommandEvent symbolMode(wxEVT_MENU, symbolId);
        frame->GetEventHandler()->ProcessEvent(symbolMode);
        Check(frame->IsSymbolMode() && frame->State().SelectTouch({5, 0}, 0.1) && frame->State().FinishSelection(),
              "symbol tool selects a single element");
        RunJump(canvas, JumpKind::Absolute, "3.25", "4.5");
        wxTheApp->CallAfter([&] {
            auto* name = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("symbol-name", frame));
            auto* ref = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("symbol-reference", frame));
            Check(name && ref && ref->GetValue() == "1", "symbol dialog suggests an available reference");
            if (!name || !ref) return;
            name->SetValue("Door");
            ref->SetValue("12");
            wxCommandEvent ok(wxEVT_BUTTON, wxID_OK);
            wxGetTopLevelParent(name)->GetEventHandler()->ProcessEvent(ok);
        });
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        const auto* group = As<Group>(frame->State().GetDocument().layers[0].elements[0]);
        Check(group && group->symbol && group->symbol->name == "Door" && group->symbol->reference == 12 &&
              group->symbol->hotspot.x == 3.25 && group->symbol->hotspot.y == 4.5,
              "symbol dialog preserves exact jumped hotspot");
        std::vector<PropertyItem> items{{0, 0, "Layer 1", frame->State().GetDocument().layers[0].elements[0]}};
        wxTheApp->CallAfter([&] {
            auto* name = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("Name", frame));
            auto* x = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("Hotspot X", frame));
            Check(name && x, "symbol metadata properties available");
            if (!name || !x) return;
            name->SetValue("Window"); x->SetValue("6");
            wxCommandEvent ok(wxEVT_BUTTON, wxID_OK);
            wxGetTopLevelParent(name)->GetEventHandler()->ProcessEvent(ok);
        });
        Check(ShowProperties(frame, items, [](Text&) { return true; }) &&
              As<Group>(items[0].element)->symbol->name == "Window" &&
              As<Group>(items[0].element)->symbol->hotspot.x == 6, "edit symbol metadata properties");
        frame->State().Reset();
        wxCommandEvent viewMode(wxEVT_MENU, frame->GetMenuBar()->FindMenuItem("View", "View mode"));
        frame->GetEventHandler()->ProcessEvent(viewMode);
    }
    if (canvas) {
        const int viewTool = frame->GetMenuBar()->FindMenuItem("View", "View mode");
        const int drawingTool = frame->GetMenuBar()->FindMenuItem("Draw", "Line");
        const int editingTool = frame->GetMenuBar()->FindMenuItem("Edit", "Move");
        wxToolBar* drawingPalette = nullptr;
        wxToolBar* editingPalette = nullptr;
        for (auto* child : frame->GetChildren()) {
            auto* toolbar = dynamic_cast<wxToolBar*>(child);
            if (toolbar && toolbar->FindById(drawingTool)) drawingPalette = toolbar;
            if (toolbar && toolbar->FindById(editingTool)) editingPalette = toolbar;
        }
        Check(drawingPalette && editingPalette && drawingPalette != editingPalette &&
              drawingPalette->GetPosition().x + drawingPalette->GetSize().x <= editingPalette->GetPosition().x &&
              editingPalette->GetPosition().x + editingPalette->GetSize().x <= canvas->GetPosition().x &&
              drawingPalette->GetSize().x > 0 && editingPalette->GetSize().x > 0,
              "two visible palette columns sit side by side before the canvas");
        if (drawingPalette && editingPalette) {
            Check(drawingPalette->GetToolState(viewTool), "view starts selected in drawing palette");
            wxCommandEvent editTool(wxEVT_TOOL, editingTool);
            editTool.SetEventObject(editingPalette);
            editingPalette->GetEventHandler()->ProcessEvent(editTool);
            Check(frame->IsMoveMode() && editingPalette->GetToolState(editingTool) && !drawingPalette->GetToolState(viewTool),
                  "editing tool clears selection in drawing column");
            wxCommandEvent drawTool(wxEVT_TOOL, drawingTool);
            drawTool.SetEventObject(drawingPalette);
            drawingPalette->GetEventHandler()->ProcessEvent(drawTool);
            Check(!frame->IsMoveMode() && drawingPalette->GetToolState(drawingTool) && !editingPalette->GetToolState(editingTool),
                  "drawing tool clears selection in editing column");
            wxCommandEvent viewMode(wxEVT_MENU, viewTool);
            frame->GetEventHandler()->ProcessEvent(viewMode);
        }
        wxMenu* viewMenu = frame->GetMenuBar()->GetMenu(frame->GetMenuBar()->FindMenu("View"));
        const int gridId = viewMenu->FindItem("Show grid");
        Check(gridId != wxNOT_FOUND, "find grid visibility menu");
        if (gridId != wxNOT_FOUND) {
            Check(frame->GetGridMode() == vector2::GridMode::Visible, "combined grid visible by default");
            wxCommandEvent gridEvent(wxEVT_MENU, gridId);
            gridEvent.SetInt(0);
            frame->GetEventHandler()->ProcessEvent(gridEvent);
            Check(frame->GetGridMode() == vector2::GridMode::Hidden && frame->SnapEnabled(), "hidden grid leaves snapping enabled");
            Check(!frame->State().IsModified(), "grid display changes do not modify the document");
            gridEvent.SetInt(1);
            frame->GetEventHandler()->ProcessEvent(gridEvent);
            Check(frame->GetGridMode() == vector2::GridMode::Visible, "combined grid restored");
            wxCommandEvent snapEvent(wxEVT_MENU, viewMenu->FindItem("Grid and endpoint snap"));
            snapEvent.SetInt(0);
            frame->GetEventHandler()->ProcessEvent(snapEvent);
            Check(!frame->SnapEnabled() && frame->GetGridMode() == vector2::GridMode::Visible, "disabling snap leaves grid visible");
            snapEvent.SetInt(1);
            frame->GetEventHandler()->ProcessEvent(snapEvent);
        }
        canvas->FitPage();
        Check(frame->IsViewMode() && !frame->IsPolylineMode(), "application starts in view mode");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        const auto firstMeasurement = canvas->Candidate();
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Mouse(canvas, wxEVT_LEFT_UP, 400, 250);
        Check(firstMeasurement && frame->State().LastPoint() &&
              frame->State().LastPoint()->x == firstMeasurement->x && frame->State().LastPoint()->y == firstMeasurement->y &&
              !frame->State().PendingPoint() && Lines(frame) == 0 && !frame->State().IsModified() && !frame->State().CanUndo(),
              "view click sets snapped last point without modifying drawing or undo history");
        Mouse(canvas, wxEVT_MOTION, 500, 300);
        const auto measurementReadout = vector2::FormatCoordinates(canvas->Candidate(), frame->State().LastPoint());
        auto* viewRelativeX = dynamic_cast<wxStaticText*>(wxWindow::FindWindowByName("relative-x", frame));
        auto* viewPolar = dynamic_cast<wxStaticText*>(wxWindow::FindWindowByName("polar-coordinates", frame));
        Check(viewRelativeX && viewPolar && viewRelativeX->GetLabel() == "X: " + measurementReadout.relativeX &&
              viewPolar->GetLabel().EndsWith(measurementReadout.polar) && measurementReadout.relative != "--",
              "view mouse motion updates relative and polar measurements");
        const auto savedLast = frame->State().LastPoint();
        wxCommandEvent snapOff(wxEVT_MENU, viewMenu->FindItem("Grid and endpoint snap"));
        snapOff.SetInt(0);
        frame->GetEventHandler()->ProcessEvent(snapOff);
        Mouse(canvas, wxEVT_MOTION, 300, 200);
        const auto beforePan = canvas->Candidate();
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        Mouse(canvas, wxEVT_MOTION, 340, 220);
        Mouse(canvas, wxEVT_LEFT_UP, 340, 220);
        Mouse(canvas, wxEVT_MOTION, 300, 200);
        Check(beforePan && canvas->Candidate() && std::abs(canvas->Candidate()->x - beforePan->x) > 1 &&
              savedLast && frame->State().LastPoint() && frame->State().LastPoint()->x == savedLast->x &&
              frame->State().LastPoint()->y == savedLast->y, "view left drag pans without changing measurement origin");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        Mouse(canvas, wxEVT_MOTION, 340, 220);
        Mouse(canvas, wxEVT_MOTION, 300, 200);
        Mouse(canvas, wxEVT_LEFT_UP, 300, 200);
        Check(savedLast && frame->State().LastPoint() && frame->State().LastPoint()->x == savedLast->x &&
              frame->State().LastPoint()->y == savedLast->y, "dragging back to the start does not become a measurement click");
        Mouse(canvas, wxEVT_MIDDLE_DOWN, 300, 200);
        Mouse(canvas, wxEVT_MOTION, 330, 210);
        Mouse(canvas, wxEVT_MIDDLE_UP, 330, 210);
        Check(savedLast && frame->State().LastPoint() && frame->State().LastPoint()->x == savedLast->x &&
              frame->State().LastPoint()->y == savedLast->y, "middle pan does not change the last point");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        const auto unsnapped = canvas->Candidate();
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Mouse(canvas, wxEVT_LEFT_UP, 400, 250);
        Check(unsnapped && frame->State().LastPoint() && frame->State().LastPoint()->x == unsnapped->x &&
              frame->State().LastPoint()->y == unsnapped->y && !frame->State().IsModified(),
              "view click honours disabled snap and does not modify the document");
        const auto beforeCancel = frame->State().LastPoint();
        Mouse(canvas, wxEVT_LEFT_DOWN, 450, 250);
        wxKeyEvent cancelMeasure(wxEVT_KEY_DOWN);
        cancelMeasure.m_keyCode = WXK_ESCAPE;
        canvas->GetEventHandler()->ProcessEvent(cancelMeasure);
        Mouse(canvas, wxEVT_LEFT_UP, 450, 250);
        Check(beforeCancel && frame->State().LastPoint() && frame->State().LastPoint()->x == beforeCancel->x &&
              frame->State().LastPoint()->y == beforeCancel->y, "escape cancels a pending view click");
        vector2::Document snapDocument;
        if (unsnapped) snapDocument.layers[0].elements.push_back(vector2::Element{vector2::Line{*unsnapped, {unsnapped->x + 20, unsnapped->y}}});
        frame->State().Reset(snapDocument);
        snapOff.SetInt(1);
        frame->GetEventHandler()->ProcessEvent(snapOff);
        Mouse(canvas, wxEVT_MOTION, 402, 251);
        Mouse(canvas, wxEVT_LEFT_DOWN, 402, 251);
        Mouse(canvas, wxEVT_LEFT_UP, 402, 251);
        Check(unsnapped && frame->State().LastPoint() && frame->State().LastPoint()->x == unsnapped->x &&
              frame->State().LastPoint()->y == unsnapped->y, "view measurement snaps to existing geometry endpoint");
        const auto endpoint = frame->State().LastPoint();
        canvas->ZoomAtCentre(1.25);
        Check(endpoint && frame->State().LastPoint() && frame->State().LastPoint()->x == endpoint->x &&
              frame->State().LastPoint()->y == endpoint->y, "zoom preserves the view measurement point");
        Mouse(canvas, wxEVT_LEFT_DOWN, 450, 250);
        wxCommandEvent startLine(wxEVT_MENU, frame->GetMenuBar()->FindMenuItem("Draw", "Line"));
        frame->GetEventHandler()->ProcessEvent(startLine);
        Mouse(canvas, wxEVT_LEFT_UP, 450, 250);
        Check(endpoint && frame->State().LastPoint() && frame->State().LastPoint()->x == endpoint->x &&
              frame->State().LastPoint()->y == endpoint->y && !frame->State().PendingPoint(),
              "switching tools cancels a pending measurement click");
        frame->State().Reset();
        canvas->FitPage();
        Check(!frame->IsViewMode(), "line mode can be selected");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Check(canvas->Candidate().has_value(), "mouse position produces candidate");
        auto* currentX = dynamic_cast<wxStaticText*>(wxWindow::FindWindowByName("current-x", frame));
        auto* currentY = dynamic_cast<wxStaticText*>(wxWindow::FindWindowByName("current-y", frame));
        auto* relativeX = dynamic_cast<wxStaticText*>(wxWindow::FindWindowByName("relative-x", frame));
        auto* relativeY = dynamic_cast<wxStaticText*>(wxWindow::FindWindowByName("relative-y", frame));
        auto* lastLabel = dynamic_cast<wxStaticText*>(wxWindow::FindWindowByName("last-coordinates", frame));
        auto* polarLabel = dynamic_cast<wxStaticText*>(wxWindow::FindWindowByName("polar-coordinates", frame));
        const auto initialReadout = vector2::FormatCoordinates(canvas->Candidate(), frame->State().LastPoint());
        Check(currentX && currentY && relativeX && relativeY && lastLabel && polarLabel && currentX->GetSize().y > 0 &&
              currentX->GetLabel() == "X: " + initialReadout.currentX && currentY->GetLabel() == "Y: " + initialReadout.currentY &&
              lastLabel->GetLabel().EndsWith("--"), "visible coordinate fields distinguish current and unavailable last point");
        Check(currentX && currentY && relativeX && relativeY && currentX->GetPosition().x == relativeX->GetPosition().x &&
              currentY->GetPosition().x == relativeY->GetPosition().x && currentX->GetSize().x == relativeX->GetSize().x &&
              currentY->GetSize().x == relativeY->GetSize().x && currentX->GetPosition().y < relativeX->GetPosition().y,
              "current and relative X and Y fields occupy vertically aligned columns");
        Mouse(canvas, wxEVT_LEAVE_WINDOW, 400, 250);
        Check(!canvas->Candidate() && currentX && currentY && currentX->GetLabel() == "X: --" && currentY->GetLabel() == "Y: --", "drawing cursor and current readout disappear when the pointer leaves");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Check(canvas->Candidate().has_value(), "drawing cursor returns when the pointer moves over the canvas");
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Check(frame->State().PendingPoint().has_value(), "first click begins line");
        Mouse(canvas, wxEVT_MOTION, 500, 300);
        const auto movedReadout = vector2::FormatCoordinates(canvas->Candidate(), frame->State().LastPoint());
        Check(lastLabel && relativeX && relativeY && polarLabel && lastLabel->GetLabel().EndsWith(movedReadout.last) &&
              relativeX->GetLabel() == "X: " + movedReadout.relativeX && relativeY->GetLabel() == "Y: " + movedReadout.relativeY &&
              polarLabel->GetLabel().EndsWith(movedReadout.polar), "last, relative and polar readouts update after confirming a point and moving");
        Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
        Check(Lines(frame) == 1, "second click commits line");
        Check(!frame->State().PendingPoint() && frame->State().LastPoint(), "last point retained after commit");
        wxCommandEvent undo(wxEVT_MENU, wxID_UNDO);
        frame->GetEventHandler()->ProcessEvent(undo);
        Check(Lines(frame) == 0, "undo through menu event");
        wxCommandEvent redo(wxEVT_MENU, wxID_REDO);
        frame->GetEventHandler()->ProcessEvent(redo);
        Check(Lines(frame) == 1, "redo through menu event");
        const double before = canvas->ZoomFactor();
        canvas->ZoomAtCentre(1.25);
        Check(canvas->ZoomFactor() > before, "zoom changes view scale");
        Mouse(canvas, wxEVT_LEFT_DOWN, 450, 350);
        wxKeyEvent escape(wxEVT_KEY_DOWN);
        escape.m_keyCode = WXK_ESCAPE;
        canvas->GetEventHandler()->ProcessEvent(escape);
        Check(!frame->State().PendingPoint(), "escape cancels pending line");

        const int viewId = frame->GetMenuBar()->FindMenuItem("View", "View mode");
        const int lineId = frame->GetMenuBar()->FindMenuItem("Draw", "Line");
        const int polylineId = frame->GetMenuBar()->FindMenuItem("Draw", "Polyline");
        Check(polylineId != wxNOT_FOUND, "find polyline command");
        if (polylineId != wxNOT_FOUND) {
            wxCommandEvent polyline(wxEVT_MENU, polylineId);
            frame->GetEventHandler()->ProcessEvent(polyline);
            Check(frame->IsPolylineMode(), "polyline mode selected");
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 300, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 400, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 400, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Check(frame->State().PendingPolyline().size() == 3 && Polylines(frame) == 0, "clicks add preview vertices");
            Mouse(canvas, wxEVT_LEFT_DCLICK, 501, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 501, 300);
            Check(frame->State().PendingPolyline().empty() && Polylines(frame) == 1, "double click completes polyline");
            if (LastPolyline(frame))
                Check(LastPolyline(frame)->points.size() == 3, "double click does not add duplicate or moved vertex");
            frame->GetEventHandler()->ProcessEvent(undo);
            Check(Polylines(frame) == 0 && Lines(frame) == 1, "undo removes entire polyline only");
            frame->GetEventHandler()->ProcessEvent(redo);
            Check(Polylines(frame) == 1, "redo restores polyline");
            wxCommandEvent snap(wxEVT_MENU, viewMenu->FindItem("Grid and endpoint snap"));
            snap.SetInt(0);
            frame->GetEventHandler()->ProcessEvent(snap);
            Mouse(canvas, wxEVT_LEFT_DOWN, 320, 170);
            Mouse(canvas, wxEVT_LEFT_DOWN, 420, 220);
            const auto start = frame->State().PendingPolyline().front();
            snap.SetInt(1);
            frame->GetEventHandler()->ProcessEvent(snap);
            Mouse(canvas, wxEVT_MOTION, 322, 171);
            Check(canvas->Candidate() && canvas->Candidate()->x == start.x && canvas->Candidate()->y == start.y, "snap to current polyline start");
            Mouse(canvas, wxEVT_LEFT_DOWN, 322, 171);
            Mouse(canvas, wxEVT_LEFT_DCLICK, 322, 171);
            Check(Polylines(frame) == 2 && LastPolyline(frame) &&
                  LastPolyline(frame)->points.size() == 3 &&
                  LastPolyline(frame)->points.back().x == start.x, "double click can close a polyline at its start");
            Mouse(canvas, wxEVT_MOTION, 322, 171);
            Check(canvas->Candidate() && canvas->Candidate()->x == start.x && canvas->Candidate()->y == start.y, "snap to completed polyline vertex");
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 220);
            canvas->GetEventHandler()->ProcessEvent(escape);
            Check(frame->State().PendingPolyline().empty() && Polylines(frame) == 2, "escape discards whole polyline preview");
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
            wxCommandEvent view(wxEVT_MENU, viewId);
            frame->GetEventHandler()->ProcessEvent(view);
            Check(frame->State().PendingPolyline().empty(), "switching mode cancels polyline preview");
        }
        const int polygonId = frame->GetMenuBar()->FindMenuItem("Draw", "Polygon");
        Check(polygonId != wxNOT_FOUND, "find polygon command");
        if (polygonId != wxNOT_FOUND) {
            frame->State().Reset();
            wxCommandEvent polygon(wxEVT_MENU, polygonId);
            frame->GetEventHandler()->ProcessEvent(polygon);
            Check(frame->IsPolygonMode(), "polygon mode selected");
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 300, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 400, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 400, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Mouse(canvas, wxEVT_LEFT_DCLICK, 501, 300);
            const auto& elements = frame->State().GetDocument().layers[0].elements;
            const auto* shape = elements.empty() ? nullptr : vector2::As<vector2::Polygon>(elements[0]);
            Check(shape && shape->points.size() == 3 && frame->State().PendingPolyline().empty(),
                  "double-click completes a polygon without duplicating its final vertex");
            frame->GetEventHandler()->ProcessEvent(undo);
            Check(frame->State().GetDocument().layers[0].elements.empty(), "undo removes polygon");
            frame->GetEventHandler()->ProcessEvent(redo);
            Check(vector2::CountOf<vector2::Polygon>(frame->State().GetDocument()) == 1, "redo restores polygon");
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
            canvas->GetEventHandler()->ProcessEvent(escape);
            Check(frame->State().PendingPolyline().empty(), "escape cancels polygon preview");
            frame->State().Reset();
        }
        const int boxId = frame->GetMenuBar()->FindMenuItem("Draw", "Box");
        Check(boxId != wxNOT_FOUND, "find box command");
        if (boxId != wxNOT_FOUND) {
            bool paletteHasBox = false;
            for (auto* child : frame->GetChildren()) {
                auto* toolbar = dynamic_cast<wxToolBar*>(child);
                if (toolbar && toolbar->FindById(boxId)) paletteHasBox = true;
            }
            Check(paletteHasBox, "box tool exists on palette");
            frame->State().Reset();
            wxCommandEvent box(wxEVT_MENU, boxId);
            frame->GetEventHandler()->ProcessEvent(box);
            Check(frame->IsBoxMode(), "box mode selected");
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 300, 180);
            const auto first = frame->State().PendingPoint();
            Check(first && !frame->State().IsModified(), "first click begins box without modifying document");
            Mouse(canvas, wxEVT_MOTION, 500, 300);
            const auto opposite = canvas->Candidate();
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            const auto& elements = frame->State().GetDocument().layers[0].elements;
            const auto* shape = elements.empty() ? nullptr : vector2::As<vector2::Polygon>(elements[0]);
            Check(shape && shape->points.size() == 4 && first && opposite &&
                  shape->points[0].x == first->x && shape->points[0].y == first->y &&
                  shape->points[2].x == opposite->x && shape->points[2].y == opposite->y &&
                  !frame->State().PendingPoint(), "second click creates box polygon from chosen corners");
            frame->GetEventHandler()->ProcessEvent(undo);
            Check(frame->State().GetDocument().layers[0].elements.empty(), "undo removes box");
            frame->GetEventHandler()->ProcessEvent(redo);
            Check(vector2::CountOf<vector2::Polygon>(frame->State().GetDocument()) == 1, "redo restores box polygon");
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
            canvas->GetEventHandler()->ProcessEvent(escape);
            Check(!frame->State().PendingPoint(), "escape cancels box preview");
            frame->State().Reset();
        }
        Check(viewId != wxNOT_FOUND && lineId != wxNOT_FOUND, "find mode menu commands");
        if (viewId != wxNOT_FOUND && lineId != wxNOT_FOUND) {
            wxCommandEvent selectLine(wxEVT_MENU, lineId);
            frame->GetEventHandler()->ProcessEvent(selectLine);
            Mouse(canvas, wxEVT_LEFT_DOWN, 450, 350);
            Check(frame->State().PendingPoint().has_value(), "start line before switching modes");
            wxCommandEvent view(wxEVT_MENU, viewId);
            frame->GetEventHandler()->ProcessEvent(view);
            Check(frame->IsViewMode() && !frame->State().PendingPoint(), "view mode cancels unfinished line");
            const auto count = Lines(frame);
            Mouse(canvas, wxEVT_MOTION, 400, 250);
            const auto beforePan = *canvas->Candidate();
            Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
            Mouse(canvas, wxEVT_MOTION, 440, 290);
            Mouse(canvas, wxEVT_LEFT_UP, 440, 290);
            Mouse(canvas, wxEVT_MOTION, 400, 250);
            Check(canvas->Candidate() && canvas->Candidate()->x < beforePan.x && canvas->Candidate()->y < beforePan.y, "view drag pans viewport");
            Check(Lines(frame) == count && !frame->State().PendingPoint(), "view drag never draws");
            wxCommandEvent line(wxEVT_MENU, lineId);
            frame->GetEventHandler()->ProcessEvent(line);
            Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
            Check(!frame->IsViewMode() && frame->State().PendingPoint(), "line mode resumes drawing");
            canvas->GetEventHandler()->ProcessEvent(escape);
        }

        {
            wxCommandEvent snap(wxEVT_MENU, viewMenu->FindItem("Grid and endpoint snap"));
            snap.SetInt(0);
            frame->GetEventHandler()->ProcessEvent(snap);
            frame->State().Reset();
            canvas->FitPage();
            wxCommandEvent line(wxEVT_MENU, lineId);
            frame->GetEventHandler()->ProcessEvent(line);
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 400, 180);
            const int moveId = frame->GetMenuBar()->FindMenuItem("Edit", "Move");
            Check(moveId != wxNOT_FOUND, "find move command");
            wxCommandEvent move(wxEVT_MENU, moveId);
            const int rotateId = frame->GetMenuBar()->FindMenuItem("Edit", "Rotate");
            wxToolBar* rotatePalette = nullptr;
            for (auto* child : frame->GetChildren()) {
                auto* toolbar = dynamic_cast<wxToolBar*>(child);
                if (toolbar && toolbar->FindById(rotateId)) rotatePalette = toolbar;
            }
            Check(rotateId != wxNOT_FOUND && rotatePalette, "rotate exists in menu and palette");
            if (rotatePalette && rotateId != wxNOT_FOUND) {
                wxCommandEvent tool(wxEVT_TOOL, rotateId);
                tool.SetEventObject(rotatePalette);
                rotatePalette->GetEventHandler()->ProcessEvent(tool);
                Check(frame->IsRotateMode() && rotatePalette->GetToolState(rotateId), "rotate palette selects mode");
                frame->State().MarkSaved();
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
                Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Mouse(canvas, wxEVT_LEFT_DCLICK, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::From && !frame->State().IsModified(),
                      "rotate selection waits for centre");
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 300, 180);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::To && frame->State().MoveFrom(),
                      "rotation centre starts angle guide");
                Mouse(canvas, wxEVT_MOTION, 300, 280);
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 280);
                Mouse(canvas, wxEVT_LEFT_UP, 300, 280);
                const auto* turned = vector2::As<vector2::Line>(frame->State().GetDocument().layers[0].elements[0]);
                Check(turned && std::abs(turned->end.x - turned->start.x) < 1e-8 &&
                      turned->end.y > turned->start.y && frame->State().IsModified(), "angle click rotates line clockwise");
                frame->GetEventHandler()->ProcessEvent(undo);
                Check(!frame->State().IsModified(), "undo rotation");
                frame->GetEventHandler()->ProcessEvent(redo);
                Check(frame->State().IsModified(), "redo rotation");
                frame->GetEventHandler()->ProcessEvent(undo);
                wxCommandEvent menu(wxEVT_MENU, rotateId);
                frame->GetEventHandler()->ProcessEvent(move);
                frame->GetEventHandler()->ProcessEvent(menu);
                Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
                Mouse(canvas, wxEVT_MOTION, 420, 200);
                Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
                canvas->GetEventHandler()->ProcessEvent(escape);
                Check(frame->IsRotateMode() && frame->State().SelectedPoints().empty() && !frame->State().IsModified(),
                      "escape cancels rotation after centre");
            }
            const int breakId = frame->GetMenuBar()->FindMenuItem("Edit", "Break");
            wxToolBar* breakPalette = nullptr;
            for (auto* child : frame->GetChildren()) {
                auto* toolbar = dynamic_cast<wxToolBar*>(child);
                if (toolbar && toolbar->FindById(breakId)) breakPalette = toolbar;
            }
            Check(breakId != wxNOT_FOUND && breakPalette, "break exists in menu and palette");
            if (breakPalette && breakId != wxNOT_FOUND) {
                wxCommandEvent tool(wxEVT_TOOL, breakId);
                tool.SetEventObject(breakPalette);
                breakPalette->GetEventHandler()->ProcessEvent(tool);
                Check(frame->IsBreakMode() && breakPalette->GetToolState(breakId), "break palette selects mode");
                frame->State().MarkSaved();
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
                Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Mouse(canvas, wxEVT_LEFT_DCLICK, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::From, "break selection waits for first point");
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 250);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 250);
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 250);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 250);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::To && !frame->State().IsModified(),
                      "break rejects coincident cutting points");
                Mouse(canvas, wxEVT_MOTION, 350, 300);
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 300);
                Check(Lines(frame) == 2 && frame->State().IsModified(), "break creates two lines using extended guide");
                frame->GetEventHandler()->ProcessEvent(undo);
                Check(Lines(frame) == 1 && !frame->State().IsModified(), "undo break");
                frame->GetEventHandler()->ProcessEvent(redo);
                Check(Lines(frame) == 2, "redo break");
                frame->GetEventHandler()->ProcessEvent(undo);
                wxCommandEvent menu(wxEVT_MENU, breakId);
                frame->GetEventHandler()->ProcessEvent(move);
                frame->GetEventHandler()->ProcessEvent(menu);
                Check(frame->IsBreakMode() && breakPalette->GetToolState(breakId), "break menu updates palette");
                Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
                Mouse(canvas, wxEVT_MOTION, 420, 200);
                Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 250);
                canvas->GetEventHandler()->ProcessEvent(escape);
                Check(frame->State().SelectedPoints().empty() && !frame->State().IsModified(), "escape cancels break");
            }
            const int stretchId = frame->GetMenuBar()->FindMenuItem("Edit", "Stretch");
            wxToolBar* stretchPalette = nullptr;
            for (auto* child : frame->GetChildren()) {
                auto* toolbar = dynamic_cast<wxToolBar*>(child);
                if (toolbar && toolbar->FindById(stretchId)) stretchPalette = toolbar;
            }
            Check(stretchId != wxNOT_FOUND && stretchPalette, "stretch exists in menu and palette");
            if (stretchPalette && stretchId != wxNOT_FOUND) {
                wxCommandEvent tool(wxEVT_TOOL, stretchId);
                tool.SetEventObject(stretchPalette);
                stretchPalette->GetEventHandler()->ProcessEvent(tool);
                Check(frame->IsStretchMode() && stretchPalette->GetToolState(stretchId), "stretch palette selects mode");
                frame->State().MarkSaved();
                Mouse(canvas, wxEVT_LEFT_DOWN, 400, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 400, 180);
                Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Mouse(canvas, wxEVT_LEFT_DCLICK, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 1,
                      "stretch touch selects one endpoint and finishes selection");
                Mouse(canvas, wxEVT_LEFT_DOWN, 400, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 400, 180);
                Mouse(canvas, wxEVT_MOTION, 400, 220);
                Mouse(canvas, wxEVT_LEFT_DOWN, 400, 220);
                Mouse(canvas, wxEVT_LEFT_UP, 400, 220);
                const auto* stretched = vector2::As<vector2::Line>(frame->State().GetDocument().layers[0].elements[0]);
                Check(stretched && stretched->end.y > stretched->start.y && frame->State().IsModified(),
                      "stretch moves only selected endpoint");
                frame->GetEventHandler()->ProcessEvent(undo);
                Check(!frame->State().IsModified(), "undo stretch");
                frame->GetEventHandler()->ProcessEvent(redo);
                Check(frame->State().IsModified(), "redo stretch");
                frame->GetEventHandler()->ProcessEvent(undo);
                Mouse(canvas, wxEVT_LEFT_DOWN, 390, 170);
                Mouse(canvas, wxEVT_MOTION, 410, 190);
                Mouse(canvas, wxEVT_LEFT_UP, 410, 190);
                Check(frame->State().SelectedPoints().size() == 1, "rightward stretch box selects one endpoint");
                canvas->GetEventHandler()->ProcessEvent(escape);
                Mouse(canvas, wxEVT_LEFT_DOWN, 410, 190);
                Mouse(canvas, wxEVT_MOTION, 390, 170);
                Mouse(canvas, wxEVT_LEFT_UP, 390, 170);
                Check(frame->State().SelectedPoints().size() == 1, "leftward stretch box selects same endpoint");
                canvas->GetEventHandler()->ProcessEvent(escape);
                wxCommandEvent menu(wxEVT_MENU, stretchId);
                frame->GetEventHandler()->ProcessEvent(move);
                frame->GetEventHandler()->ProcessEvent(menu);
                Check(frame->IsStretchMode() && stretchPalette->GetToolState(stretchId), "stretch menu updates palette");
                Mouse(canvas, wxEVT_LEFT_DOWN, 400, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 400, 180);
                canvas->GetEventHandler()->ProcessEvent(escape);
                Check(frame->State().SelectedPoints().empty() && !frame->State().IsModified(), "escape cancels stretch");
            }
            const int scaleId = frame->GetMenuBar()->FindMenuItem("Edit", "Scale");
            wxToolBar* scalePalette = nullptr;
            for (auto* child : frame->GetChildren()) {
                auto* toolbar = dynamic_cast<wxToolBar*>(child);
                if (toolbar && toolbar->FindById(scaleId)) scalePalette = toolbar;
            }
            Check(scaleId != wxNOT_FOUND && scalePalette, "scale exists in menu and palette");
            if (scalePalette && scaleId != wxNOT_FOUND) {
                wxCommandEvent tool(wxEVT_TOOL, scaleId);
                tool.SetEventObject(scalePalette);
                scalePalette->GetEventHandler()->ProcessEvent(tool);
                Check(frame->IsScaleMode() && scalePalette->GetToolState(scaleId), "scale palette selects mode");
                frame->State().MarkSaved();
                Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
                Mouse(canvas, wxEVT_MOTION, 420, 200);
                Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::From, "scale selection waits for centre");
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 300, 180);
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 300, 180);
                Check(!frame->State().ScaleBase() && !frame->State().IsModified(), "scale rejects centre as base");
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
                Check(frame->State().ScaleBase().has_value(), "scale waits for scale point after base");
                Mouse(canvas, wxEVT_MOTION, 300, 280);
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 280);
                Mouse(canvas, wxEVT_LEFT_UP, 300, 280);
                const auto* scaled = vector2::As<vector2::Line>(frame->State().GetDocument().layers[0].elements[0]);
                Check(scaled && std::abs((scaled->end.x - scaled->start.x) - 200 / canvas->ZoomFactor()) < 1e-8 &&
                      std::abs(scaled->end.y - scaled->start.y) < 1e-8 && frame->State().IsModified(),
                      "scale point doubles line without rotation");
                frame->GetEventHandler()->ProcessEvent(undo);
                Check(Lines(frame) == 1 && !frame->State().IsModified(), "undo scale");
                frame->GetEventHandler()->ProcessEvent(redo);
                Check(frame->State().IsModified(), "redo scale");
                frame->GetEventHandler()->ProcessEvent(undo);
                wxCommandEvent menu(wxEVT_MENU, scaleId);
                frame->GetEventHandler()->ProcessEvent(move);
                frame->GetEventHandler()->ProcessEvent(menu);
                Check(frame->IsScaleMode() && scalePalette->GetToolState(scaleId), "scale menu updates palette");
                Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
                Mouse(canvas, wxEVT_MOTION, 420, 200);
                Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
                canvas->GetEventHandler()->ProcessEvent(escape);
                Check(frame->State().SelectedPoints().empty() && !frame->State().ScaleBase() && !frame->State().IsModified(),
                      "escape cancels scale after base point");
            }
            const int mirrorId = frame->GetMenuBar()->FindMenuItem("Edit", "Mirror");
            wxToolBar* mirrorPalette = nullptr;
            for (auto* child : frame->GetChildren()) {
                auto* toolbar = dynamic_cast<wxToolBar*>(child);
                if (toolbar && toolbar->FindById(mirrorId)) mirrorPalette = toolbar;
            }
            Check(mirrorId != wxNOT_FOUND && mirrorPalette, "mirror exists in menu and palette");
            if (mirrorPalette && mirrorId != wxNOT_FOUND) {
                wxCommandEvent tool(wxEVT_TOOL, mirrorId);
                tool.SetEventObject(mirrorPalette);
                mirrorPalette->GetEventHandler()->ProcessEvent(tool);
                Check(frame->IsMirrorMode() && mirrorPalette->GetToolState(mirrorId), "mirror palette selects mode");
                frame->State().MarkSaved();
                Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
                Mouse(canvas, wxEVT_MOTION, 420, 200);
                Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::From, "mirror selection waits for line");
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 300, 180);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::To, "mirror waits for second line point");
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 300, 180);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::To && !frame->State().IsModified(),
                      "mirror rejects coincident line points");
                Mouse(canvas, wxEVT_MOTION, 300, 280);
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 280);
                Mouse(canvas, wxEVT_LEFT_UP, 300, 280);
                const auto& elements = frame->State().GetDocument().layers[0].elements;
                const auto* original = vector2::As<vector2::Line>(elements[0]);
                const auto* reflected = elements.size() > 1 ? vector2::As<vector2::Line>(elements[1]) : nullptr;
                Check(reflected && original && reflected->end.x < reflected->start.x && original->end.x > original->start.x &&
                      frame->State().IsModified(), "mirror creates reflected copy and leaves original");
                frame->GetEventHandler()->ProcessEvent(undo);
                Check(Lines(frame) == 1 && !frame->State().IsModified(), "undo mirror copy");
                frame->GetEventHandler()->ProcessEvent(redo);
                Check(Lines(frame) == 2, "redo mirror copy");
                frame->GetEventHandler()->ProcessEvent(undo);
                wxCommandEvent menu(wxEVT_MENU, mirrorId);
                frame->GetEventHandler()->ProcessEvent(move);
                frame->GetEventHandler()->ProcessEvent(menu);
                Check(frame->IsMirrorMode() && mirrorPalette->GetToolState(mirrorId), "mirror menu updates palette");
                Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
                Mouse(canvas, wxEVT_MOTION, 420, 200);
                Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
                Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
                canvas->GetEventHandler()->ProcessEvent(escape);
                Check(frame->State().SelectedPoints().empty() && !frame->State().IsModified(), "escape cancels mirror after first point");
            }
            const int copyId = frame->GetMenuBar()->FindMenuItem("Edit", "Copy");
            wxToolBar* copyPalette = nullptr;
            for (auto* child : frame->GetChildren()) {
                auto* toolbar = dynamic_cast<wxToolBar*>(child);
                if (toolbar && toolbar->FindById(copyId)) copyPalette = toolbar;
            }
            Check(copyId != wxNOT_FOUND && copyPalette, "copy is available in menu and palette");
            if (copyPalette && copyId != wxNOT_FOUND) {
                wxCommandEvent copyTool(wxEVT_TOOL, copyId);
                copyTool.SetEventObject(copyPalette);
                copyPalette->GetEventHandler()->ProcessEvent(copyTool);
                Check(frame->IsCopyMode() && copyPalette->GetToolState(copyId), "copy palette selects mode");
                frame->State().MarkSaved();
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
                Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Mouse(canvas, wxEVT_LEFT_DCLICK, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::From && !frame->State().IsModified(),
                      "copy touch selection finishes without editing");
                Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::To, "copy waits for destination");
                Mouse(canvas, wxEVT_LEFT_DOWN, 510, 310);
                Mouse(canvas, wxEVT_LEFT_UP, 510, 310);
                Check(Lines(frame) == 2 && frame->State().IsModified() && frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst,
                      "copy creates a second line");
                frame->GetEventHandler()->ProcessEvent(undo);
                Check(Lines(frame) == 1 && !frame->State().IsModified(), "undo removes copy only");
                frame->GetEventHandler()->ProcessEvent(redo);
                Check(Lines(frame) == 2, "redo restores copy");
                frame->GetEventHandler()->ProcessEvent(undo);
                Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
                Mouse(canvas, wxEVT_MOTION, 420, 200);
                Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
                Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Mouse(canvas, wxEVT_LEFT_DCLICK, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Check(Lines(frame) == 2 && frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst,
                      "double-clicking the same from and to point creates an in-place copy");
                frame->GetEventHandler()->ProcessEvent(undo);
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
                canvas->GetEventHandler()->ProcessEvent(escape);
                Check(frame->State().SelectedPoints().empty() && Lines(frame) == 1, "escape cancels copy selection");
                wxCommandEvent copyMenu(wxEVT_MENU, copyId);
                frame->GetEventHandler()->ProcessEvent(move);
                frame->GetEventHandler()->ProcessEvent(copyMenu);
                Check(frame->IsCopyMode() && copyPalette->GetToolState(copyId), "copy menu updates palette");
            }
            frame->GetEventHandler()->ProcessEvent(move);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Check(canvas->HasCapture() && frame->State().GetMoveStage() == vector2::MoveStage::BoxSecond,
                  "selection press anchors corner and captures mouse");
            Mouse(canvas, wxEVT_MOTION, 420, 200);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
            Check(!canvas->HasCapture() && frame->State().GetMoveStage() == vector2::MoveStage::From &&
                  frame->State().SelectedPoints().size() == 2, "right drag selects whole line on release");
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 300, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 220);
            Mouse(canvas, wxEVT_LEFT_UP, 300, 220);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst && frame->State().CanUndo(),
                  "drag selection proceeds through from and to clicks");
            frame->GetEventHandler()->ProcessEvent(undo);
            Mouse(canvas, wxEVT_LEFT_DOWN, 410, 190);
            Mouse(canvas, wxEVT_MOTION, 390, 170);
            Mouse(canvas, wxEVT_LEFT_UP, 390, 170);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From &&
                  frame->State().SelectedPoints().size() == 2, "left drag selects both endpoints of the line");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_LEFT_UP, 281, 161);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxSecond,
                  "small motion keeps the two-click selection");
            Mouse(canvas, wxEVT_LEFT_DOWN, 420, 200);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From &&
                  frame->State().SelectedPoints().size() == 2, "second click completes selection");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, 200, 100);
            Mouse(canvas, wxEVT_MOTION, 220, 120);
            Mouse(canvas, wxEVT_LEFT_UP, 220, 120);
            Check(!canvas->HasCapture() && frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst,
                  "empty drag releases capture and starts a new selection");
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_MOTION, 420, 160);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 160);
            Check(!canvas->HasCapture() && frame->State().GetMoveStage() == vector2::MoveStage::BoxSecond,
                  "zero-height drag keeps the first corner for another attempt");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
            Check(!canvas->HasCapture() && frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst,
                  "escape during drag releases capture and cancels selection");
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            frame->GetEventHandler()->ProcessEvent(line);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 200);
            Check(!canvas->HasCapture() && frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst &&
                  !frame->State().PendingPoint(), "switching mode cancels an active drag");
            Mouse(canvas, wxEVT_LEFT_DOWN, 300, 190);
            Mouse(canvas, wxEVT_LEFT_DOWN, 400, 190);
            const int groupId = frame->GetMenuBar()->FindMenuItem("Edit", "Group");
            const int ungroupId = frame->GetMenuBar()->FindMenuItem("Edit", "Ungroup");
            Check(groupId != wxNOT_FOUND && ungroupId != wxNOT_FOUND, "find grouping commands");
            wxToolBar* editPalette = nullptr;
            for (auto* child : frame->GetChildren()) {
                auto* toolbar = dynamic_cast<wxToolBar*>(child);
                if (toolbar && toolbar->FindById(groupId) && toolbar->FindById(ungroupId)) editPalette = toolbar;
            }
            Check(editPalette != nullptr, "group and ungroup tools are present on the edit palette");
            const int deleteId = frame->GetMenuBar()->FindMenuItem("Edit", "Delete");
            Check(deleteId != wxNOT_FOUND && editPalette && editPalette->FindById(deleteId), "delete exists in menu and palette");
            if (editPalette && deleteId != wxNOT_FOUND) {
                wxCommandEvent deleteTool(wxEVT_TOOL, deleteId);
                deleteTool.SetEventObject(editPalette);
                editPalette->GetEventHandler()->ProcessEvent(deleteTool);
                Check(frame->IsDeleteMode() && editPalette->GetToolState(deleteId), "delete palette tool selects mode");
                frame->State().MarkSaved();
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
                Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Mouse(canvas, wxEVT_LEFT_DCLICK, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::From &&
                      frame->State().SelectedPoints().size() == 2 && !frame->State().IsModified(),
                      "delete touch selection waits for confirmation");
                canvas->GetEventHandler()->ProcessEvent(escape);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst &&
                      frame->State().GetDocument().layers[0].elements.size() == 2 && !frame->State().IsModified(),
                      "escape cancels delete without changing the document");
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
                Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
                Mouse(canvas, wxEVT_LEFT_UP, 280, 160);
                Mouse(canvas, wxEVT_LEFT_DOWN, 420, 210);
                Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
                Mouse(canvas, wxEVT_LEFT_DCLICK, 420, 210);
                Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::From &&
                      frame->State().SelectedPoints().size() == 2 &&
                      frame->State().GetDocument().layers[0].elements.size() == 2 && !frame->State().IsModified(),
                      "double-click during box finishes prior delete selection without deleting");
                canvas->GetEventHandler()->ProcessEvent(escape);
                Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
                Mouse(canvas, wxEVT_MOTION, 420, 210);
                Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
                Check(frame->State().GetMoveStage() == vector2::MoveStage::From &&
                      frame->State().SelectedPoints().size() == 4 && !frame->State().IsModified(),
                      "delete box selection waits for confirmation");
                Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
                Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
                Check(frame->State().GetDocument().layers[0].elements.empty() && frame->State().IsModified() &&
                      frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst, "confirmation deletes selected objects");
                frame->GetEventHandler()->ProcessEvent(undo);
                Check(frame->State().GetDocument().layers[0].elements.size() == 2 && !frame->State().IsModified(),
                      "undo restores deletion");
                frame->GetEventHandler()->ProcessEvent(redo);
                Check(frame->State().GetDocument().layers[0].elements.empty(), "redo repeats deletion");
                frame->GetEventHandler()->ProcessEvent(undo);
                Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
                Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
                frame->GetEventHandler()->ProcessEvent(line);
                Check(frame->State().SelectedPoints().empty() && !frame->State().IsModified(),
                      "switching tools cancels pending deletion");
                wxCommandEvent deleteMenu(wxEVT_MENU, deleteId);
                frame->GetEventHandler()->ProcessEvent(deleteMenu);
                Check(frame->IsDeleteMode() && editPalette->GetToolState(deleteId), "delete menu updates palette");
            }
            wxCommandEvent group(wxEVT_MENU, groupId);
            if (editPalette) {
                wxCommandEvent groupTool(wxEVT_TOOL, groupId);
                groupTool.SetEventObject(editPalette);
                editPalette->GetEventHandler()->ProcessEvent(groupTool);
                Check(frame->IsGroupMode() && editPalette->GetToolState(groupId) && !editPalette->GetToolState(ungroupId),
                      "group palette tool activates and displays group mode");
                wxCommandEvent ungroupTool(wxEVT_TOOL, ungroupId);
                ungroupTool.SetEventObject(editPalette);
                editPalette->GetEventHandler()->ProcessEvent(ungroupTool);
                Check(frame->IsUngroupMode() && editPalette->GetToolState(ungroupId) && !editPalette->GetToolState(groupId),
                      "ungroup palette tool activates and displays ungroup mode");
            }
            frame->GetEventHandler()->ProcessEvent(group);
            Check(!editPalette || (editPalette->GetToolState(groupId) && !editPalette->GetToolState(ungroupId)),
                  "menu group command updates the palette state");
            frame->State().MarkSaved();
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_MOTION, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->IsGroupMode() && frame->State().GetMoveStage() == vector2::MoveStage::From &&
                  frame->State().SelectedPoints().size() == 4 &&
                  frame->State().GetDocument().layers[0].elements.size() == 2 && !frame->State().IsModified(),
                  "group drag selects without creating a group or modifying the document");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst &&
                  frame->State().GetDocument().layers[0].elements.size() == 2 && !frame->State().IsModified(),
                  "escape cancels the group before confirmation");
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 160);
            Mouse(canvas, wxEVT_LEFT_DOWN, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && !frame->State().IsModified(),
                  "two clicks select for grouping without committing");
            frame->State().SetLayerVisible(0, false);
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && !frame->State().IsModified(),
                  "hidden target keeps selection for retry");
            frame->State().SetLayerVisible(0, true);
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst && frame->State().IsModified() &&
                  frame->State().GetDocument().layers[0].elements.size() == 1 &&
                  vector2::As<vector2::Group>(frame->State().GetDocument().layers[0].elements[0]),
                  "third click creates the group after the target is shown");
            frame->GetEventHandler()->ProcessEvent(undo);
            Check(!frame->State().IsModified() && frame->State().GetDocument().layers[0].elements.size() == 2,
                  "undo restores the ungrouped drawing and saved state");
            frame->GetEventHandler()->ProcessEvent(redo);
            Check(frame->State().GetDocument().layers[0].elements.size() == 1 &&
                  vector2::As<vector2::Group>(frame->State().GetDocument().layers[0].elements[0]),
                  "redo restores the group");
            frame->GetEventHandler()->ProcessEvent(undo);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_MOTION, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            frame->GetEventHandler()->ProcessEvent(line);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst &&
                  frame->State().GetDocument().layers[0].elements.size() == 2,
                  "switching tools cancels pending grouping");
            frame->GetEventHandler()->ProcessEvent(group);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_MOTION, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Check(frame->State().GetDocument().layers[0].elements.size() == 1 &&
                  vector2::As<vector2::Group>(frame->State().GetDocument().layers[0].elements[0]),
                  "a click confirms a drag selection and creates a group");
            wxCommandEvent ungroup(wxEVT_MENU, ungroupId);
            frame->GetEventHandler()->ProcessEvent(ungroup);
            Check(!editPalette || (editPalette->GetToolState(ungroupId) && !editPalette->GetToolState(groupId)),
                  "menu ungroup command updates the palette state");
            frame->State().MarkSaved();
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 160);
            Mouse(canvas, wxEVT_LEFT_DOWN, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->IsUngroupMode() && frame->State().GetMoveStage() == vector2::MoveStage::From &&
                  frame->State().SelectedPoints().size() == 4 && !frame->State().IsModified() &&
                  frame->State().GetDocument().layers[0].elements.size() == 1,
                  "two-click box selects group without ungrouping or modifying the document");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst &&
                  frame->State().SelectedPoints().empty() && !frame->State().IsModified() &&
                  frame->State().GetDocument().layers[0].elements.size() == 1,
                  "escape cancels ungroup after selection");
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_MOTION, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && !frame->State().IsModified(),
                  "drag selection also waits for ungroup confirmation");
            frame->GetEventHandler()->ProcessEvent(group);
            Check(frame->IsGroupMode() && frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst &&
                  frame->State().SelectedPoints().empty() && !frame->State().IsModified(),
                  "switching tools cancels pending ungroup confirmation");
            frame->GetEventHandler()->ProcessEvent(ungroup);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_MOTION, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            frame->State().SetLayerVisible(0, false);
            Check(frame->State().SelectedPoints().size() == 4 && !frame->State().IsModified(),
                  "hiding a layer retains the selected group awaiting confirmation");
            frame->State().SetLayerVisible(0, true);
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst && frame->State().IsModified() &&
                  frame->State().GetDocument().layers[0].elements.size() == 2,
                  "confirmation click releases the selected group");
            frame->State().MarkSaved();
            frame->GetEventHandler()->ProcessEvent(move);
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Mouse(canvas, wxEVT_LEFT_DCLICK, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst && frame->State().SelectedPoints().empty() &&
                  !frame->State().BoxStart(), "double-clicking with no selection returns to the start");
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 160);
            Mouse(canvas, wxEVT_LEFT_DOWN, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 4,
                  "first click at the second corner normally completes the box");
            Mouse(canvas, wxEVT_LEFT_DCLICK, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst && frame->State().SelectedPoints().empty() &&
                  !frame->State().BoxStart() && !frame->State().MoveFrom() && !frame->State().IsModified(),
                  "double-click abandons a pending box even if its first click selected elements");
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxSecond, "first empty click still starts a box");
            Mouse(canvas, wxEVT_LEFT_DCLICK, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 2 &&
                  !frame->State().BoxStart() && !frame->State().MoveFrom() && !frame->State().IsModified(),
                  "empty-space double-click finishes touch selection without setting the move from point");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 185);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 185);
            Mouse(canvas, wxEVT_LEFT_DOWN, 420, 195);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 195);
            Mouse(canvas, wxEVT_LEFT_DCLICK, 420, 195);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 195);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 2 &&
                  !frame->State().BoxStart() && !frame->State().MoveFrom() && !frame->State().IsModified(),
                  "double-click during a box finishes the prior touch selection without adding box hits");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 160);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 190);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 190);
            Mouse(canvas, wxEVT_LEFT_DCLICK, 350, 190);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 190);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 2 &&
                  !frame->State().MoveFrom(), "double-click on geometry also abandons an unfinished box");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 160);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 210);
            Mouse(canvas, wxEVT_LEFT_DCLICK, 280, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 210);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 2 &&
                  !frame->State().BoxStart(), "double-click finishes selection after a rejected degenerate box corner");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 185);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 185);
            Mouse(canvas, wxEVT_LEFT_DOWN, 420, 195);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 195);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 4,
                  "two-click box still adds to a touch selection");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 185);
            Mouse(canvas, wxEVT_MOTION, 420, 195);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 195);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 4,
                  "drag box adds to touched selection and completes it");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
            canvas->GetEventHandler()->ProcessEvent(escape);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst && frame->State().SelectedPoints().empty(),
                  "escape cancels an open touch selection");
            snap.SetInt(1);
            frame->GetEventHandler()->ProcessEvent(snap);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 181);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 181);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst &&
                  frame->State().SelectedPoints().size() == 2,
                  "clicking line interior adds whole element using pointer rather than snapped candidate");
            snap.SetInt(0);
            frame->GetEventHandler()->ProcessEvent(snap);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 190);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 190);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst &&
                  frame->State().SelectedPoints().size() == 4 && !frame->State().IsModified(),
                  "single clicks accumulate without completing selection or modifying document");
            Mouse(canvas, wxEVT_LEFT_DCLICK, 350, 190);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 190);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 4,
                  "double-click finishes selection without setting the move from point");
            const auto beforeMove = frame->State().SelectedPoints();
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Mouse(canvas, wxEVT_LEFT_DOWN, 510, 310);
            Mouse(canvas, wxEVT_LEFT_UP, 510, 310);
            const auto& movedElements = frame->State().GetDocument().layers[0].elements;
            const auto* firstMoved = vector2::As<vector2::Line>(movedElements[0]);
            const auto* secondMoved = vector2::As<vector2::Line>(movedElements[1]);
            const double delta = 10 / canvas->ZoomFactor();
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst && frame->State().IsModified() &&
                  firstMoved && secondMoved && std::abs(firstMoved->start.x - beforeMove[0].x - delta) < 1e-8 &&
                  std::abs(firstMoved->end.y - beforeMove[1].y - delta) < 1e-8 &&
                  std::abs(secondMoved->start.x - beforeMove[2].x - delta) < 1e-8 &&
                  std::abs(secondMoved->end.y - beforeMove[3].y - delta) < 1e-8,
                  "completed selection moves every point of both touched elements");
            frame->GetEventHandler()->ProcessEvent(undo);
            Check(!frame->State().IsModified() &&
                  vector2::As<vector2::Line>(frame->State().GetDocument().layers[0].elements[0])->start.x == beforeMove[0].x &&
                  vector2::As<vector2::Line>(frame->State().GetDocument().layers[0].elements[1])->end.y == beforeMove[3].y,
                  "undo restores both touched elements");
            frame->GetEventHandler()->ProcessEvent(redo);
            Check(frame->State().IsModified() &&
                  std::abs(vector2::As<vector2::Line>(frame->State().GetDocument().layers[0].elements[1])->end.y - beforeMove[3].y - delta) < 1e-8,
                  "redo restores the multi-element move");
            frame->GetEventHandler()->ProcessEvent(undo);
            frame->GetEventHandler()->ProcessEvent(group);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 185);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 185);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst &&
                  frame->State().SelectedPoints().size() == 4 && frame->State().GetDocument().layers[0].elements.size() == 2,
                  "group single click selects nearby lines without completing selection");
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 160);
            Mouse(canvas, wxEVT_LEFT_DOWN, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Mouse(canvas, wxEVT_LEFT_DCLICK, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 4 &&
                  frame->State().GetDocument().layers[0].elements.size() == 2,
                  "group double-click during a box finishes selection but waits for confirmation");
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Check(frame->State().GetDocument().layers[0].elements.size() == 1 &&
                  vector2::As<vector2::Group>(frame->State().GetDocument().layers[0].elements[0]),
                  "confirm grouping of touched lines");
            frame->GetEventHandler()->ProcessEvent(undo);
            Check(frame->State().GetDocument().layers[0].elements.size() == 2, "undo direct grouping");
            frame->GetEventHandler()->ProcessEvent(redo);
            Check(frame->State().GetDocument().layers[0].elements.size() == 1 &&
                  vector2::As<vector2::Group>(frame->State().GetDocument().layers[0].elements[0]), "redo direct grouping");
            frame->GetEventHandler()->ProcessEvent(ungroup);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 180);
            Check(frame->State().SelectedPoints().size() == 4 && frame->State().GetDocument().layers[0].elements.size() == 1,
                  "single click selects group without ungrouping");
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 160);
            Mouse(canvas, wxEVT_LEFT_DOWN, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Mouse(canvas, wxEVT_LEFT_DCLICK, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::From &&
                  frame->State().SelectedPoints().size() == 4 && frame->State().GetDocument().layers[0].elements.size() == 1,
                  "ungroup double-click during a box finishes selection but waits for confirmation");
            Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
            Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
            Check(frame->State().GetDocument().layers[0].elements.size() == 2,
                  "confirmation click ungroups the touched group");
            frame->GetEventHandler()->ProcessEvent(undo);
            Check(frame->State().GetDocument().layers[0].elements.size() == 1 &&
                  vector2::As<vector2::Group>(frame->State().GetDocument().layers[0].elements[0]), "undo direct ungrouping");
            frame->GetEventHandler()->ProcessEvent(redo);
            Check(frame->State().GetDocument().layers[0].elements.size() == 2, "redo direct ungrouping");
            frame->GetEventHandler()->ProcessEvent(move);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180);
            Mouse(canvas, wxEVT_MOTION, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst,
                  "drag starting on geometry makes a box rather than selecting by touch");
            const int radius = canvas->FromDIP(6);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 180 - radius);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 180 - radius);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst && frame->State().SelectedPoints().size() == 2,
                  "screen-space touch radius includes its boundary at the original zoom");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, 350, 179 - radius);
            Mouse(canvas, wxEVT_LEFT_UP, 350, 179 - radius);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxSecond,
                  "one pixel beyond touch radius starts a box at the original zoom");
            canvas->GetEventHandler()->ProcessEvent(escape);
            const wxSize client = canvas->GetClientSize();
            const int zoomedX = client.x / 2 + 2 * (350 - client.x / 2);
            const int zoomedY = client.y / 2 + 2 * (180 - client.y / 2);
            canvas->ZoomAtCentre(2.0);
            Mouse(canvas, wxEVT_LEFT_DOWN, zoomedX, zoomedY - radius);
            Mouse(canvas, wxEVT_LEFT_UP, zoomedX, zoomedY - radius);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst && frame->State().SelectedPoints().size() == 2,
                  "screen-space touch radius includes its boundary when zoomed in");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, zoomedX, zoomedY - radius - 1);
            Mouse(canvas, wxEVT_LEFT_UP, zoomedX, zoomedY - radius - 1);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxSecond,
                  "one pixel beyond touch radius starts a box when zoomed in");
            canvas->GetEventHandler()->ProcessEvent(escape);
            canvas->ZoomAtCentre(0.5);
            frame->GetEventHandler()->ProcessEvent(line);
            const int centreX = client.x / 2, centreY = client.y / 2;
            Mouse(canvas, wxEVT_LEFT_DOWN, centreX - 50, centreY);
            Mouse(canvas, wxEVT_LEFT_DOWN, centreX + 50, centreY);
            frame->GetEventHandler()->ProcessEvent(move);
            canvas->ZoomAtCentre(100.0);
            const double halfStroke = 0.25 * frame->State().GetDocument().drawingScale * canvas->ZoomFactor() / 2;
            const int insideStroke = static_cast<int>(std::floor(halfStroke - 1));
            Check(insideStroke > radius, "zoom makes line wider than the normal selection radius");
            Mouse(canvas, wxEVT_LEFT_DOWN, centreX, centreY - insideStroke);
            Mouse(canvas, wxEVT_LEFT_UP, centreX, centreY - insideStroke);
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxFirst && !frame->State().SelectedPoints().empty(),
                  "clicking within the visible width of a thick line selects it");
            canvas->GetEventHandler()->ProcessEvent(escape);
            Mouse(canvas, wxEVT_LEFT_DOWN, centreX, centreY - static_cast<int>(std::ceil(halfStroke + 1)));
            Mouse(canvas, wxEVT_LEFT_UP, centreX, centreY - static_cast<int>(std::ceil(halfStroke + 1)));
            Check(frame->State().GetMoveStage() == vector2::MoveStage::BoxSecond,
                  "clicking beyond a thick line's visible edge starts a box");
            canvas->GetEventHandler()->ProcessEvent(escape);
            canvas->ZoomAtCentre(0.01);
            frame->GetEventHandler()->ProcessEvent(undo);
            frame->GetEventHandler()->ProcessEvent(line);
            snap.SetInt(1);
            frame->GetEventHandler()->ProcessEvent(snap);
        }

        Mouse(canvas, wxEVT_MOTION, 400, 250);
        const auto initial = *canvas->Candidate();
        const double zoom = canvas->ZoomFactor();
        Wheel(canvas, -120, false);
        Check(canvas->ZoomFactor() == zoom, "wheel scroll does not change zoom");
        Check(canvas->Candidate() && canvas->Candidate()->y > initial.y, "wheel down scrolls vertically");
        const auto scrolled = *canvas->Candidate();
        Wheel(canvas, -120, false, true);
        Check(canvas->Candidate() && canvas->Candidate()->x > scrolled.x, "shift wheel scrolls horizontally");
        const auto anchored = *canvas->Candidate();
        Wheel(canvas, 120, true);
        Check(canvas->ZoomFactor() > zoom, "control wheel zooms in");
        Check(canvas->Candidate() && std::abs(canvas->Candidate()->x - anchored.x) < 1e-6 &&
            std::abs(canvas->Candidate()->y - anchored.y) < 1e-6, "control wheel zoom keeps cursor position anchored");

        Mouse(canvas, wxEVT_MOTION, 400, 250);
        const auto beforeScroll = *canvas->Candidate();
        wxScrollWinEvent scroll(wxEVT_SCROLLWIN_LINEDOWN, 0, wxVERTICAL);
        canvas->GetEventHandler()->ProcessEvent(scroll);
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Check(canvas->Candidate() && canvas->Candidate()->y > beforeScroll.y, "vertical scrollbar moves viewport");
        const auto beforeHorizontal = *canvas->Candidate();
        wxScrollWinEvent hscroll(wxEVT_SCROLLWIN_LINEDOWN, 0, wxHORIZONTAL);
        canvas->GetEventHandler()->ProcessEvent(hscroll);
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Check(canvas->Candidate() && canvas->Candidate()->x > beforeHorizontal.x, "horizontal scrollbar moves viewport");
        const auto beforeThumb = *canvas->Candidate();
        int thumbPosition = canvas->GetScrollPos(wxVERTICAL) + 2000;
        wxScrollWinEvent track(wxEVT_SCROLLWIN_THUMBTRACK, thumbPosition, wxVERTICAL);
        canvas->GetEventHandler()->ProcessEvent(track);
        wxScrollWinEvent release(wxEVT_SCROLLWIN_THUMBRELEASE, thumbPosition, wxVERTICAL);
        canvas->GetEventHandler()->ProcessEvent(release);
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Check(canvas->Candidate() && canvas->Candidate()->y > beforeThumb.y, "scrollbar thumb drag moves viewport");

        frame->State().Reset();
        canvas->FitPage();
        wxCommandEvent noSnap(wxEVT_MENU, viewMenu->FindItem("Grid and endpoint snap"));
        noSnap.SetInt(0);
        frame->GetEventHandler()->ProcessEvent(noSnap);
        const int circleId = frame->GetMenuBar()->FindMenuItem("Draw", "Circle");
        Check(circleId != wxNOT_FOUND, "circle drawing menu exists");
        wxToolBar* circlePalette = nullptr;
        for (auto* child : frame->GetChildren()) {
            auto* toolbar = dynamic_cast<wxToolBar*>(child);
            if (toolbar && toolbar->FindById(circleId)) circlePalette = toolbar;
        }
        Check(circlePalette != nullptr, "circle tool exists on palette");
        if (circlePalette) {
            wxCommandEvent circleTool(wxEVT_TOOL, circleId);
            circleTool.SetEventObject(circlePalette);
            circlePalette->GetEventHandler()->ProcessEvent(circleTool);
        }
        Check(frame->IsCircleMode() && circlePalette && circlePalette->GetToolState(circleId), "circle palette selects mode");
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Mouse(canvas, wxEVT_LEFT_UP, 400, 250);
        const auto centre = frame->State().PendingPoint();
        Check(centre && !frame->State().IsModified(), "circle centre starts preview without document edit");
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Mouse(canvas, wxEVT_LEFT_UP, 400, 250);
        Check(frame->State().PendingPoint() && !frame->State().IsModified(), "zero-radius click leaves circle pending");
        Mouse(canvas, wxEVT_MOTION, 450, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 450, 250);
        Mouse(canvas, wxEVT_LEFT_UP, 450, 250);
        const auto& circleElements = frame->State().GetDocument().layers[0].elements;
        const auto* circle = circleElements.empty() ? nullptr : vector2::As<vector2::Circle>(circleElements[0]);
        Check(circle && centre && std::abs(circle->centre.x - centre->x) < 1e-8 &&
              std::abs(circle->radius - 50 / canvas->ZoomFactor()) < 1e-8 && !frame->State().PendingPoint(),
              "second click commits radius from pointer distance");
        frame->GetEventHandler()->ProcessEvent(undo);
        Check(frame->State().GetDocument().layers[0].elements.empty(), "undo removes circle");
        frame->GetEventHandler()->ProcessEvent(redo);
        Check(frame->State().GetDocument().layers[0].elements.size() == 1, "redo restores circle");
        wxCommandEvent moveCircle(wxEVT_MENU, frame->GetMenuBar()->FindMenuItem("Edit", "Move"));
        frame->GetEventHandler()->ProcessEvent(moveCircle);
        Mouse(canvas, wxEVT_LEFT_DOWN, 450, 250);
        Mouse(canvas, wxEVT_LEFT_UP, 450, 250);
        Mouse(canvas, wxEVT_LEFT_DCLICK, 450, 250);
        Mouse(canvas, wxEVT_LEFT_UP, 450, 250);
        Check(frame->State().GetMoveStage() == vector2::MoveStage::From && frame->State().SelectedPoints().size() == 1,
              "circle circumference can be directly selected for move");
        Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
        Mouse(canvas, wxEVT_LEFT_UP, 500, 300);
        Mouse(canvas, wxEVT_LEFT_DOWN, 510, 310);
        Mouse(canvas, wxEVT_LEFT_UP, 510, 310);
        circle = vector2::As<vector2::Circle>(frame->State().GetDocument().layers[0].elements[0]);
        Check(circle && centre && std::abs(circle->centre.x - centre->x - 10 / canvas->ZoomFactor()) < 1e-8,
              "move translates selected circle");
        wxCommandEvent circleMenu(wxEVT_MENU, circleId);
        frame->GetEventHandler()->ProcessEvent(circleMenu);
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        canvas->GetEventHandler()->ProcessEvent(escape);
        Check(frame->IsCircleMode() && !frame->State().PendingPoint(), "escape cancels pending circle");
        frame->State().Reset();
        const int quadrantId = frame->GetMenuBar()->FindMenuItem("Draw", "Quadrant");
        Check(quadrantId != wxNOT_FOUND && circlePalette && circlePalette->FindById(quadrantId),
              "quadrant tool exists in menu and palette");
        if (circlePalette && quadrantId != wxNOT_FOUND) {
            wxCommandEvent quadrantTool(wxEVT_TOOL, quadrantId);
            quadrantTool.SetEventObject(circlePalette);
            circlePalette->GetEventHandler()->ProcessEvent(quadrantTool);
        }
        Check(frame->IsQuadrantMode() && circlePalette && circlePalette->GetToolState(quadrantId), "quadrant palette selects mode");
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Check(frame->State().PendingPoint() && !frame->State().IsModified(), "quadrant centre starts preview");
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Check(frame->State().PendingPoint() && !frame->State().IsModified(), "quadrant rejects zero radius");
        Mouse(canvas, wxEVT_MOTION, 450, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 450, 250);
        const auto& quadrantElements = frame->State().GetDocument().layers[0].elements;
        const auto* quadrant = quadrantElements.empty() ? nullptr : vector2::As<vector2::CentreArc>(quadrantElements[0]);
        const auto quadrantGeometry = quadrant ? vector2::Geometry(*quadrant) : std::nullopt;
        Check(quadrantGeometry && std::abs(quadrantGeometry->sweep - vector2::ArcPi / 2) < 1e-10 &&
              !frame->State().PendingPoint(), "second click commits a quarter centre arc");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        canvas->GetEventHandler()->ProcessEvent(escape);
        Check(frame->IsQuadrantMode() && !frame->State().PendingPoint(), "escape cancels pending quadrant");
        frame->State().Reset();
        const int centreArcId = frame->GetMenuBar()->FindMenuItem("Draw", "Arc (centre)");
        const int threeArcId = frame->GetMenuBar()->FindMenuItem("Draw", "Arc (3 point)");
        Check(centreArcId != wxNOT_FOUND && threeArcId != wxNOT_FOUND && circlePalette &&
              circlePalette->FindById(centreArcId) && circlePalette->FindById(threeArcId), "arc tools exist in menu and palette");
        wxCommandEvent centreArc(wxEVT_MENU, centreArcId);
        frame->GetEventHandler()->ProcessEvent(centreArc);
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 450, 250);
        Check(frame->IsCentreArcMode() && frame->State().PendingArcSecond() && !frame->State().IsModified(),
              "centre and start clicks leave centred arc pending");
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 300);
        Check(!frame->State().PendingPoint() && frame->State().GetDocument().layers[0].elements.size() == 1 &&
              vector2::As<vector2::CentreArc>(frame->State().GetDocument().layers[0].elements[0]), "third click creates centred arc");
        wxCommandEvent threeArc(wxEVT_MENU, threeArcId);
        frame->GetEventHandler()->ProcessEvent(threeArc);
        Mouse(canvas, wxEVT_LEFT_DOWN, 500, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 600, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 550, 200);
        Check(frame->IsThreePointArcMode() && frame->State().GetDocument().layers[0].elements.size() == 2 &&
              vector2::As<vector2::ThreePointArc>(frame->State().GetDocument().layers[0].elements[1]),
              "three-point tool creates arc from beginning, end and middle");
        Mouse(canvas, wxEVT_LEFT_DOWN, 500, 350);
        Mouse(canvas, wxEVT_LEFT_DOWN, 600, 350);
        Mouse(canvas, wxEVT_MOTION, 550, 350);
        Mouse(canvas, wxEVT_LEFT_DOWN, 550, 350);
        Check(!frame->State().PendingPoint() && frame->State().GetDocument().layers[0].elements.size() == 3 &&
              vector2::As<vector2::ThreePointArc>(frame->State().GetDocument().layers[0].elements[2]),
              "collinear third click completes a three-point arc");
        Mouse(canvas, wxEVT_LEFT_DOWN, 500, 350);
        Mouse(canvas, wxEVT_LEFT_DOWN, 600, 350);
        canvas->GetEventHandler()->ProcessEvent(escape);
        Check(!frame->State().PendingPoint() && !frame->State().PendingArcSecond(), "escape cancels pending three-point arc");
        frame->State().Reset();
        const int textId = frame->GetMenuBar()->FindMenuItem("Draw", "Text");
        Check(textId != wxNOT_FOUND && circlePalette && circlePalette->FindById(textId), "text tool exists in menu and palette");
        wxCommandEvent textMode(wxEVT_MENU, textId);
        frame->GetEventHandler()->ProcessEvent(textMode);
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        const auto textAnchor = canvas->Candidate();
        Check(frame->IsTextMode() && frame->State().PendingText() && !frame->State().IsModified(), "text begins at chosen position without modifying document");
        Check(textAnchor && frame->State().PendingText() && frame->State().PendingText()->position.y == textAnchor->y &&
              vector2::TextTop(*frame->State().PendingText()) < textAnchor->y, "empty text caret starts above the chosen baseline");
        const int textDeleteId = frame->GetMenuBar()->FindMenuItem("Edit", "Delete");
        const int textCopyId = frame->GetMenuBar()->FindMenuItem("Edit", "Copy");
        const int textRotateId = frame->GetMenuBar()->FindMenuItem("Edit", "Rotate");
        Check(!frame->GetMenuBar()->FindItem(textRotateId)->GetItemLabel().Contains("\t") &&
              !frame->GetMenuBar()->FindItem(textCopyId)->GetItemLabel().Contains("\t") &&
              !frame->GetMenuBar()->FindItem(textDeleteId)->GetItemLabel().Contains("\t") &&
              !frame->GetMenuBar()->FindItem(lineId)->GetItemLabel().Contains("\t") &&
              !frame->GetMenuBar()->FindItem(boxId)->GetItemLabel().Contains("\t") &&
              !frame->GetMenuBar()->FindItem(quadrantId)->GetItemLabel().Contains("\t"),
              "drawing shortcuts including quadrant are suspended during text entry");
        Character(canvas, 'A', 'A');
        Character(canvas, 'b', 'b');
        Check(frame->State().PendingText() && frame->State().PendingText()->content == "Ab" && frame->State().PendingText()->width > 0,
              "typing updates measured text preview");
        Check(textAnchor && frame->State().PendingText() && frame->State().PendingText()->position.y == textAnchor->y &&
              vector2::TextTop(*frame->State().PendingText()) < textAnchor->y &&
              vector2::TextBottom(*frame->State().PendingText()) >= textAnchor->y, "typing retains the chosen baseline");
        Character(canvas, 0, static_cast<wxChar>(0x00e9));
        Check(frame->State().PendingText() && frame->State().PendingText()->content == wxString::FromUTF8("Ab\xc3\xa9"),
              "typing supports non-ASCII characters");
        Character(canvas, 0, static_cast<wxChar>(0xd83d));
        Character(canvas, WXK_BACK, WXK_BACK);
        Check(frame->State().PendingText() && frame->State().PendingText()->content == wxString::FromUTF8("Ab\xc3\xa9"),
              "backspace cancels an incomplete Unicode character");
        Character(canvas, WXK_BACK, WXK_BACK);
        Character(canvas, WXK_BACK, WXK_BACK);
        Character(canvas, 'c', 'c');
        Character(canvas, WXK_RETURN, WXK_RETURN);
        const auto& textElements = frame->State().GetDocument().layers[0].elements;
        const auto* text = textElements.empty() ? nullptr : vector2::As<vector2::Text>(textElements[0]);
        Check(text && text->content == "Ac" && text->size > 0 && !frame->State().PendingText(), "enter commits edited text");
        Check(text && textAnchor && text->position.x == textAnchor->x && text->position.y == textAnchor->y,
              "committed text retains the chosen baseline");
        Check(frame->GetMenuBar()->FindItem(textRotateId)->GetItemLabel().Contains("\t") &&
              frame->GetMenuBar()->FindItem(textCopyId)->GetItemLabel().Contains("\t") &&
              frame->GetMenuBar()->FindItem(textDeleteId)->GetItemLabel().Contains("\t") &&
              frame->GetMenuBar()->FindItem(lineId)->GetItemLabel().Contains("\t") &&
              frame->GetMenuBar()->FindItem(boxId)->GetItemLabel().Contains("\t") &&
              frame->GetMenuBar()->FindItem(quadrantId)->GetItemLabel().Contains("\t"),
              "drawing shortcuts including quadrant are restored after text entry");
        vector2::Document textDoc = frame->State().GetDocument();
        if (auto* drawable = std::get_if<vector2::Text>(&textDoc.layers[0].elements[0].shape)) drawable->position = {5, 10};
        vector2::DrawingState textRender;
        textRender.Reset(textDoc);
        const wxImage textImage = RenderMove(textRender);
        bool ink = false;
        if (textImage.IsOk()) {
            for (int y = 5; y < 50; ++y)
                for (int x = 25; x < 120; ++x)
                    ink = ink || textImage.GetRed(x, y) < 220;
        }
        Check(textImage.IsOk() && ink, "completed text paints visible pixels above its baseline");
        if (auto* drawable = std::get_if<vector2::Text>(&textDoc.layers[0].elements[0].shape)) drawable->content = "g";
        textRender.Reset(textDoc);
        const wxImage descenderImage = RenderMove(textRender);
        bool descenderInk = false;
        if (descenderImage.IsOk()) {
            for (int y = 51; y < 70; ++y)
                for (int x = 25; x < 100; ++x)
                    descenderInk = descenderInk || descenderImage.GetRed(x, y) < 220;
        }
        Check(descenderImage.IsOk() && descenderInk, "text descenders render below the baseline");
        frame->GetEventHandler()->ProcessEvent(undo);
        Check(frame->State().GetDocument().layers[0].elements.empty(), "undo removes text");
        frame->GetEventHandler()->ProcessEvent(redo);
        Check(frame->State().GetDocument().layers[0].elements.size() == 1, "redo restores text");
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Character(canvas, 'X', 'X');
        canvas->GetEventHandler()->ProcessEvent(escape);
        Check(!frame->State().PendingText() && frame->State().GetDocument().layers[0].elements.size() == 1, "escape cancels pending text");
    }
    {
        using namespace vector2;
        const Text realText = *As<Text>(frame->State().GetDocument().layers[0].elements[0]);
        const auto measure = [](Text& text) {
            text.width = text.size * static_cast<double>(text.content.size());
            text.height = text.size;
            text.descent = text.size / 4;
            return ValidText(text);
        };
        Text sample;
        sample.position = {0, 0}; sample.content = "Text"; sample.family = "Arial";
        sample.size = 10; sample.width = 40; sample.height = 10; sample.descent = 2.5;
        const std::vector<std::pair<Element, wxString>> cases = {
            {Element{Line{{0, 0}, {10, 0}}}, "Start X"},
            {Element{vector2::Polyline{{{0, 0}, {10, 0}}}}, "Point 1 X"},
            {Element{vector2::Polygon{{{0, 0}, {10, 0}, {10, 10}}}}, "Point 1 X"},
            {Element{Circle{{0, 0}, 5}}, "Radius"},
            {Element{CentreArc{{0, 0}, {10, 0}, {0, 10}}}, "Start X"},
            {Element{ThreePointArc{{0, 0}, {10, 0}, {5, 5}}}, "Middle Y"},
            {Element{sample}, "Size (drawing units)"}
        };
        for (const auto& test : cases) {
            std::vector<PropertyItem> items{{0, 0, "Layer 1", test.first}};
            wxTheApp->CallAfter([&, name = test.second] {
                auto* field = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName(name, frame));
                Check(field != nullptr, "tailored property field exists");
                if (!field) return;
                field->SetValue("7");
                auto* dialog = dynamic_cast<wxDialog*>(wxGetTopLevelParent(field));
                wxCommandEvent ok(wxEVT_BUTTON, wxID_OK);
                dialog->GetEventHandler()->ProcessEvent(ok);
            });
            Check(ShowProperties(frame, items, measure) && ValidElement(items[0].element) &&
                  !SameElement(items[0].element, test.first), "tailored property dialog edits element");
            if (const auto* editedText = As<Text>(items[0].element))
                Check(editedText->size == 7 && editedText->width == 28, "text properties remeasure changed font size");
        }
        std::vector<PropertyItem> unchanged{{0, 0, "Layer 1", Element{sample}}};
        wxTheApp->CallAfter([&] {
            auto* field = wxWindow::FindWindowByName("Content", frame);
            Check(field != nullptr, "unchanged text dialog opens");
            if (!field) return;
            wxCommandEvent ok(wxEVT_BUTTON, wxID_OK);
            wxGetTopLevelParent(field)->GetEventHandler()->ProcessEvent(ok);
        });
        Check(ShowProperties(frame, unchanged, measure) && SameElement(unchanged[0].element, Element{sample}),
              "accepting unchanged properties preserves text metrics");
        wxTheApp->CallAfter([&] {
            auto* field = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("Content", frame));
            Check(field != nullptr, "cancellable text dialog opens");
            if (!field) return;
            field->SetValue("Discarded");
            dynamic_cast<wxDialog*>(wxGetTopLevelParent(field))->EndModal(wxID_CANCEL);
        });
        Check(!ShowProperties(frame, unchanged, measure) && SameElement(unchanged[0].element, Element{sample}),
              "cancelling single-element properties discards edits");
        Group inner;
        inner.children.push_back(Element{Line{{0, 0}, {10, 0}}});
        Group outer;
        outer.children.push_back(Element{inner});
        std::vector<PropertyItem> grouped{{0, 0, "Layer 1", Element{outer}}};
        wxTheApp->CallAfter([&] {
            auto* outerList = dynamic_cast<wxListBox*>(wxWindow::FindWindowByName("properties-list", frame));
            Check(outerList != nullptr, "group property list exists");
            if (!outerList) return;
            auto* outerDialog = dynamic_cast<wxDialog*>(wxGetTopLevelParent(outerList));
            wxTheApp->CallAfter([&] {
                wxListBox* innerList = nullptr;
                for (auto* child : outerDialog->GetChildren()) {
                    if (auto* nested = dynamic_cast<wxDialog*>(child))
                        innerList = dynamic_cast<wxListBox*>(wxWindow::FindWindowByName("properties-list", nested));
                }
                Check(innerList != nullptr, "nested group property list exists");
                if (!innerList) return;
                auto* innerDialog = dynamic_cast<wxDialog*>(wxGetTopLevelParent(innerList));
                wxTheApp->CallAfter([&] {
                    auto* field = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("End X", innerDialog));
                    Check(field != nullptr, "nested line properties open");
                    if (!field) return;
                    field->SetValue("15");
                    wxCommandEvent ok(wxEVT_BUTTON, wxID_OK);
                    wxGetTopLevelParent(field)->GetEventHandler()->ProcessEvent(ok);
                });
                wxCommandEvent open(wxEVT_LISTBOX_DCLICK, innerList->GetId());
                innerList->GetEventHandler()->ProcessEvent(open);
                innerDialog->EndModal(wxID_OK);
            });
            wxCommandEvent open(wxEVT_LISTBOX_DCLICK, outerList->GetId());
            outerList->GetEventHandler()->ProcessEvent(open);
            outerDialog->EndModal(wxID_OK);
        });
        Check(ShowProperties(frame, grouped, measure) &&
              As<Line>(As<Group>(As<Group>(grouped[0].element)->children[0])->children[0])->end.x == 15,
              "properties navigate and edit nested groups");
        std::vector<PropertyItem> multiple{
            {0, 0, "First", Element{Line{{0, 0}, {10, 0}}}},
            {1, 0, "Second", Element{Circle{{20, 20}, 5}}}
        };
        wxTheApp->CallAfter([&] {
            auto* list = dynamic_cast<wxListBox*>(wxWindow::FindWindowByName("properties-list", frame));
            Check(list && list->GetCount() == 2 && list->GetString(1).Contains("Second"),
                  "multiple-selection list identifies layer and element");
            if (!list) return;
            auto* dialog = dynamic_cast<wxDialog*>(wxGetTopLevelParent(list));
            wxTheApp->CallAfter([&] {
                auto* field = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("End X", dialog));
                Check(field != nullptr, "open selected list item");
                if (!field) return;
                field->SetValue("17");
                wxCommandEvent ok(wxEVT_BUTTON, wxID_OK);
                wxGetTopLevelParent(field)->GetEventHandler()->ProcessEvent(ok);
            });
            wxCommandEvent open(wxEVT_LISTBOX_DCLICK, list->GetId());
            list->GetEventHandler()->ProcessEvent(open);
            dialog->EndModal(wxID_CANCEL);
        });
        Check(!ShowProperties(frame, multiple, measure) && As<Line>(multiple[0].element)->end.x == 10,
              "cancelling selection list discards accepted child edits");

        Document doc;
        doc.layers[0].elements.push_back(Element{Line{{0, 0}, {10, 0}}});
        frame->State().Reset(doc);
        const int propertiesId = frame->GetMenuBar()->FindMenuItem("Edit", "Properties");
        Check(propertiesId != wxNOT_FOUND, "properties command exists");
        wxCommandEvent propertiesMode(wxEVT_MENU, propertiesId);
        frame->GetEventHandler()->ProcessEvent(propertiesMode);
        Check(frame->IsPropertiesMode() && frame->State().SelectTouch({5, 0}, 0.1) && frame->State().FinishSelection(),
              "properties mode accepts normal selection");
        wxTheApp->CallAfter([&] {
            auto* field = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("End X", frame));
            Check(field != nullptr, "confirmation opens properties dialog");
            if (!field) return;
            field->SetValue("20");
            wxCommandEvent ok(wxEVT_BUTTON, wxID_OK);
            wxGetTopLevelParent(field)->GetEventHandler()->ProcessEvent(ok);
        });
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        Check(As<Line>(frame->State().GetDocument().layers[0].elements[0])->end.x == 20 && frame->State().CanUndo(),
              "confirmation commits properties as an undoable edit");
        frame->State().Undo();
        Check(As<Line>(frame->State().GetDocument().layers[0].elements[0])->end.x == 10,
              "undo restores property edit from canvas");
        Document textDoc;
        textDoc.layers[0].elements.push_back(Element{realText});
        frame->State().Reset(textDoc);
        const Point interior = TextPoint(realText, realText.width / 2, realText.descent - realText.height / 2);
        Check(frame->State().SelectTouch(interior, 0.1) && frame->State().FinishSelection(),
              "select text for properties");
        wxTheApp->CallAfter([&] {
            auto* field = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("Content", frame));
            Check(field != nullptr, "text properties expose content");
            if (!field) return;
            field->SetValue("A much longer text string");
            wxCommandEvent ok(wxEVT_BUTTON, wxID_OK);
            wxGetTopLevelParent(field)->GetEventHandler()->ProcessEvent(ok);
        });
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        const auto* changedText = As<Text>(frame->State().GetDocument().layers[0].elements[0]);
        Check(changedText && changedText->content == "A much longer text string" && changedText->width > realText.width &&
              ValidText(*changedText), "editor remeasures text using the real graphics context");
        frame->State().Undo();
        Check(SameElement(frame->State().GetDocument().layers[0].elements[0], textDoc.layers[0].elements[0]),
              "undo restores text and its original metrics");
    }
    if (canvas) {
        using namespace vector2;
        const auto close = [](const std::optional<Point>& p, double x, double y) {
            return p && std::abs(p->x - x) < 1e-8 && std::abs(p->y - y) < 1e-8;
        };
        const std::optional<Point> current = Point{10, 20}, last = Point{-5, 3};
        Check(close(CalculateJump(JumpKind::Absolute, 1.25, -2.5, {}, {}), 1.25, -2.5) &&
              close(CalculateJump(JumpKind::CurrentXY, -3, 4, current, last), 7, 24) &&
              close(CalculateJump(JumpKind::LastXY, -3, 4, current, last), -8, 7) &&
              close(CalculateJump(JumpKind::CurrentPolar, 10, 90, current, last), 10, 30) &&
              close(CalculateJump(JumpKind::LastPolar, 10, -90, current, last), -5, -7), "all five jump calculations use the correct origin and clockwise angle");
        Check(!CalculateJump(JumpKind::LastXY, 1, 2, current, {}) &&
              !CalculateJump(JumpKind::CurrentXY, 1, 2, {}, last) &&
              !CalculateJump(JumpKind::CurrentPolar, -1, 0, current, last) &&
              !CalculateJump(JumpKind::Absolute, std::numeric_limits<double>::infinity(), 0, {}, {}) &&
              !CalculateJump(JumpKind::CurrentXY, std::numeric_limits<double>::max(), 0,
                             Point{std::numeric_limits<double>::max(), 0}, {}), "jump rejects missing origins, invalid values and overflow");
        auto menu = CreateJumpMenu(false, false);
        auto* jumpMenu = menu->FindItemByPosition(0)->GetSubMenu();
        const int absoluteId = jumpMenu->FindItem("Absolute X, Y...");
        const int currentId = jumpMenu->FindItem("Relative to current: X, Y...");
        const int currentPolarId = jumpMenu->FindItem("Relative to current: polar...");
        const int lastId = jumpMenu->FindItem("Relative to last: X, Y...");
        const int lastPolarId = jumpMenu->FindItem("Relative to last: polar...");
        Check(absoluteId != wxNOT_FOUND && currentId != wxNOT_FOUND && currentPolarId != wxNOT_FOUND &&
              lastId != wxNOT_FOUND && lastPolarId != wxNOT_FOUND && jumpMenu->IsEnabled(absoluteId) &&
              !jumpMenu->IsEnabled(currentId) && !jumpMenu->IsEnabled(currentPolarId) &&
              !jumpMenu->IsEnabled(lastId) && !jumpMenu->IsEnabled(lastPolarId), "jump menu disables unavailable reference points");
        auto enabledMenu = CreateJumpMenu(true, true);
        auto* enabledJump = enabledMenu->FindItemByPosition(0)->GetSubMenu();
        Check(enabledJump->IsEnabled(currentId) && enabledJump->IsEnabled(currentPolarId) &&
              enabledJump->IsEnabled(lastId) && enabledJump->IsEnabled(lastPolarId), "jump menu enables available reference points");
        auto* nearestMenu = menu->FindItemByPosition(1)->GetSubMenu();
        const int nearestId = nearestMenu->FindItem("End point");
        const int midpointId = nearestMenu->FindItem("Mid point");
        const int intersectionId = nearestMenu->FindItem("Intersect");
        const int centreId = nearestMenu->FindItem("Centre");
        const int quadrantId = nearestMenu->FindItem("Quadrant");
        const int perpendicularId = nearestMenu->FindItem("Perpendicular to last");
        const int tangentId = nearestMenu->FindItem("Tangent from last");
        Check(nearestId != wxNOT_FOUND && !nearestMenu->IsEnabled(nearestId) &&
              enabledMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(nearestId), "nearest endpoint requires current point");
        Check(midpointId != wxNOT_FOUND && !nearestMenu->IsEnabled(midpointId) &&
              enabledMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(midpointId), "nearest midpoint requires current point");
        Check(intersectionId != wxNOT_FOUND && !nearestMenu->IsEnabled(intersectionId) &&
              enabledMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(intersectionId), "nearest intersection requires current point");
        Check(centreId != wxNOT_FOUND && !nearestMenu->IsEnabled(centreId) &&
              enabledMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(centreId), "nearest centre requires current point");
        Check(quadrantId != wxNOT_FOUND && !nearestMenu->IsEnabled(quadrantId) &&
              enabledMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(quadrantId), "nearest quadrant requires current point");
        auto currentOnlyMenu = CreateJumpMenu(true, false);
        auto lastOnlyMenu = CreateJumpMenu(false, true);
        Check(perpendicularId != wxNOT_FOUND && !nearestMenu->IsEnabled(perpendicularId) &&
              !currentOnlyMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(perpendicularId) &&
              !lastOnlyMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(perpendicularId) &&
              enabledMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(perpendicularId),
              "perpendicular requires both current and last points");
        Check(tangentId != wxNOT_FOUND && !nearestMenu->IsEnabled(tangentId) &&
              !currentOnlyMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(tangentId) &&
              !lastOnlyMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(tangentId) &&
              enabledMenu->FindItemByPosition(1)->GetSubMenu()->IsEnabled(tangentId),
              "tangent requires both current and last points");
        frame->State().Reset();
        wxCommandEvent view(wxEVT_MENU, frame->GetMenuBar()->FindMenuItem("View", "View mode"));
        frame->GetEventHandler()->ProcessEvent(view);
        canvas->FitPage();
        RunJump(canvas, JumpKind::Absolute, "12.345", "-6.789", false, absoluteId);
        Check(close(canvas->Candidate(), 12.345, -6.789) && !frame->State().LastPoint() && !frame->State().IsModified(),
              "absolute jump is exact despite grid snapping and does not commit a point");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Mouse(canvas, wxEVT_LEAVE_WINDOW, 400, 250);
        Check(close(canvas->Candidate(), 12.345, -6.789), "jump survives mouse motion and leaving canvas");
        canvas->ZoomAtCentre(1.25);
        Check(close(canvas->Candidate(), 12.345, -6.789), "jump survives zoom");
        RunJump(canvas, JumpKind::CurrentXY, "2", "3", false, currentId);
        Check(close(canvas->Candidate(), 14.345, -3.789), "relative current jump chains from locked current");
        RunJump(canvas, JumpKind::CurrentPolar, "10", "90", false, currentPolarId);
        Check(close(canvas->Candidate(), 14.345, 6.211), "polar jump chains from current point");
        RunJump(canvas, JumpKind::Absolute, "999", "999", true);
        Check(close(canvas->Candidate(), 14.345, 6.211), "cancelled dialog preserves pending jump");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        Mouse(canvas, wxEVT_LEFT_UP, 300, 200);
        Check(close(frame->State().LastPoint(), 14.345, 6.211) && !frame->State().IsModified(),
              "view click confirms jumped point as last without an edit");
        RunJump(canvas, JumpKind::LastXY, "-4", "5", false, lastId);
        Check(close(canvas->Candidate(), 10.345, 11.211), "relative last XY dialog uses last point");
        RunJump(canvas, JumpKind::LastPolar, "2", "180", false, lastPolarId);
        Check(close(canvas->Candidate(), 12.345, 6.211), "relative last polar dialog uses last point");
        wxKeyEvent escapeJump(wxEVT_KEY_DOWN);
        escapeJump.m_keyCode = WXK_ESCAPE;
        canvas->GetEventHandler()->ProcessEvent(escapeJump);
        wxCommandEvent lineMode(wxEVT_MENU, frame->GetMenuBar()->FindMenuItem("Draw", "Line"));
        frame->GetEventHandler()->ProcessEvent(lineMode);
        RunJump(canvas, JumpKind::Absolute, "2.25", "3.5");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        Check(close(frame->State().PendingPoint(), 2.25, 3.5), "jump click starts line at exact coordinate");
        RunJump(canvas, JumpKind::Absolute, "22", "25");
        canvas->GetEventHandler()->ProcessEvent(escapeJump);
        Check(close(frame->State().PendingPoint(), 2.25, 3.5), "escape cancels jump without cancelling in-progress line");
        RunJump(canvas, JumpKind::LastPolar, "10", "90");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        const auto& lines = frame->State().GetDocument().layers[0].elements;
        const auto* line = lines.empty() ? nullptr : As<Line>(lines.back());
        Check(line && std::abs(line->end.x - 2.25) < 1e-8 && std::abs(line->end.y - 13.5) < 1e-8,
              "relative polar jump completes line at exact coordinate");
        frame->State().Undo();
        Check(frame->State().GetDocument().layers[0].elements.empty(), "undo removes line created with jumps");
        frame->State().Reset();
        Document moveDoc;
        moveDoc.layers[0].elements.push_back(Element{Line{{0, 0}, {10, 0}}});
        frame->State().Reset(moveDoc);
        wxCommandEvent moveMode(wxEVT_MENU, frame->GetMenuBar()->FindMenuItem("Edit", "Move"));
        frame->GetEventHandler()->ProcessEvent(moveMode);
        RunJump(canvas, JumpKind::Absolute, "5", "0");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        Mouse(canvas, wxEVT_LEFT_UP, 300, 200);
        Check(frame->State().SelectedPoints().size() == 2 && frame->State().FinishSelection(),
              "jumped point selects an element at the exact drawing position, not the mouse");
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        RunJump(canvas, JumpKind::LastXY, "12.5", "7.25");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        const auto* moved = As<Line>(frame->State().GetDocument().layers[0].elements[0]);
        Check(moved && moved->start.x == 12.5 && moved->start.y == 7.25, "jump points drive staged move operation");
        frame->State().Undo();
        Check(As<Line>(frame->State().GetDocument().layers[0].elements[0])->start.x == 0, "jump-based move is undoable");
        RunJump(canvas, JumpKind::Absolute, "-20", "-20");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        Mouse(canvas, wxEVT_LEFT_UP, 300, 200);
        RunJump(canvas, JumpKind::Absolute, "30", "20");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        Check(frame->State().GetMoveStage() == MoveStage::From && frame->State().SelectedPoints().size() == 2,
              "two jumped box corners select an element");
        frame->State().Cancel();
        RunJump(canvas, JumpKind::Absolute, "10000", "10000");
        Check(close(canvas->Candidate(), 10000, 10000), "off-screen jump remains available after recentering");
        canvas->GetEventHandler()->ProcessEvent(escapeJump);

        const int settingsIndex = frame->GetMenuBar()->FindMenu("Settings");
        const int areaId = frame->GetMenuBar()->GetMenu(settingsIndex)->FindItem("Jump area...");
        Check(areaId != wxNOT_FOUND && frame->JumpArea() == 30, "jump area has default and settings menu");
        wxTheApp->CallAfter([&] {
            auto* input = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("jump-area", frame));
            Check(input != nullptr, "jump area dialog exposes input");
            if (!input) return;
            input->SetValue("10");
            wxCommandEvent ok(wxEVT_BUTTON, wxID_OK);
            wxGetTopLevelParent(input)->GetEventHandler()->ProcessEvent(ok);
        });
        wxCommandEvent areaEvent(wxEVT_MENU, areaId);
        frame->GetEventHandler()->ProcessEvent(areaEvent);
        wxFileConfig persisted("", "", configPath, "", wxCONFIG_USE_LOCAL_FILE);
        double saved = 0;
        Check(frame->JumpArea() == 10 && persisted.Read("JumpArea", &saved) && saved == 10,
              "jump area is saved to persistent configuration");
        auto* restored = new MainFrame();
        Check(restored->JumpArea() == 10, "new frame restores saved jump area");
        restored->Destroy();
        wxTheApp->Yield();
        wxTheApp->CallAfter([&] {
            auto* input = dynamic_cast<wxTextCtrl*>(wxWindow::FindWindowByName("jump-area", frame));
            Check(input != nullptr, "jump area dialog opens for cancel");
            if (input) { input->SetValue("99"); dynamic_cast<wxDialog*>(wxGetTopLevelParent(input))->EndModal(wxID_CANCEL); }
        });
        frame->GetEventHandler()->ProcessEvent(areaEvent);
        Check(frame->JumpArea() == 10, "cancel preserves jump area");

        Document nearestDoc;
        nearestDoc.drawingScale = 2;
        nearestDoc.layers[0].elements.push_back(Element{Line{{9.25, 0}, {30, 0}}});
        frame->State().Reset(nearestDoc);
        frame->GetEventHandler()->ProcessEvent(lineMode);
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        RunJump(canvas, JumpKind::Absolute, "100", "100");
        wxCommandEvent nearestEvent(wxEVT_MENU, nearestId);
        canvas->GetEventHandler()->ProcessEvent(nearestEvent);
        Check(close(canvas->Candidate(), 100, 100) && close(frame->State().PendingPoint(), 0, 0),
              "unsuccessful nearest jump preserves current and active operation");
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        canvas->GetEventHandler()->ProcessEvent(nearestEvent);
        Check(close(canvas->Candidate(), 9.25, 0) && close(frame->State().PendingPoint(), 0, 0),
              "nearest scales paper area and bypasses snap during drawing");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        const auto* completed = As<Line>(frame->State().GetDocument().layers[0].elements.back());
        Check(completed && completed->end.x == 9.25 && completed->end.y == 0,
              "nearest remains fixed and confirms the active line");

        Document midDoc;
        midDoc.drawingScale = 2;
        midDoc.layers[0].elements.push_back(Element{Line{{8.5, 2.5}, {10, 2.5}}});
        frame->State().Reset(midDoc);
        frame->GetEventHandler()->ProcessEvent(lineMode);
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        RunJump(canvas, JumpKind::Absolute, "100", "100");
        wxCommandEvent midpointEvent(wxEVT_MENU, midpointId);
        canvas->GetEventHandler()->ProcessEvent(midpointEvent);
        Check(close(canvas->Candidate(), 100, 100) && close(frame->State().PendingPoint(), 0, 0) && !frame->State().IsModified(),
              "missing midpoint preserves current and active operation");
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        canvas->GetEventHandler()->ProcessEvent(midpointEvent);
        Check(close(canvas->Candidate(), 9.25, 2.5) && close(frame->State().PendingPoint(), 0, 0) && !frame->State().IsModified(),
              "midpoint uses scaled area and bypasses snap without editing");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        const auto* midpointLine = As<Line>(frame->State().GetDocument().layers[0].elements.back());
        Check(midpointLine && midpointLine->end.x == 9.25 && midpointLine->end.y == 2.5,
              "fixed midpoint jump completes active line exactly");

        Document crossingDoc;
        crossingDoc.drawingScale = 2;
        crossingDoc.layers[0].elements = {Element{Line{{8, 2.5}, {10, 2.5}}}, Element{Line{{9.25, 1}, {9.25, 4}}}};
        frame->State().Reset(crossingDoc);
        frame->GetEventHandler()->ProcessEvent(lineMode);
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        RunJump(canvas, JumpKind::Absolute, "100", "100");
        wxCommandEvent intersectionEvent(wxEVT_MENU, intersectionId);
        canvas->GetEventHandler()->ProcessEvent(intersectionEvent);
        Check(close(canvas->Candidate(), 100, 100) && close(frame->State().PendingPoint(), 0, 0) && !frame->State().IsModified(),
              "missing intersection preserves current and active operation");
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        canvas->GetEventHandler()->ProcessEvent(intersectionEvent);
        Check(close(canvas->Candidate(), 9.25, 2.5) && close(frame->State().PendingPoint(), 0, 0) && !frame->State().IsModified(),
              "intersection uses scaled jump area and bypasses snap without editing");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        const auto* intersectLine = As<Line>(frame->State().GetDocument().layers[0].elements.back());
        Check(intersectLine && intersectLine->end.x == 9.25 && intersectLine->end.y == 2.5,
              "fixed intersection jump completes active line");

        Document curveDoc;
        curveDoc.drawingScale = 2;
        curveDoc.layers[0].elements.push_back(Element{Circle{{9.25, 2.5}, 3}});
        frame->State().Reset(curveDoc);
        frame->GetEventHandler()->ProcessEvent(lineMode);
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        RunJump(canvas, JumpKind::Absolute, "100", "100");
        wxCommandEvent centreEvent(wxEVT_MENU, centreId);
        wxCommandEvent quadrantEvent(wxEVT_MENU, quadrantId);
        canvas->GetEventHandler()->ProcessEvent(centreEvent);
        canvas->GetEventHandler()->ProcessEvent(quadrantEvent);
        Check(close(canvas->Candidate(), 100, 100) && close(frame->State().PendingPoint(), 0, 0) && !frame->State().IsModified(),
              "missing centre and quadrant preserve current and active operation");
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        canvas->GetEventHandler()->ProcessEvent(centreEvent);
        Check(close(canvas->Candidate(), 9.25, 2.5) && close(frame->State().PendingPoint(), 0, 0) && !frame->State().IsModified(),
              "centre uses scaled jump area and bypasses snap without editing");
        RunJump(canvas, JumpKind::Absolute, "12", "2.5");
        canvas->GetEventHandler()->ProcessEvent(quadrantEvent);
        Check(close(canvas->Candidate(), 12.25, 2.5) && close(frame->State().PendingPoint(), 0, 0) && !frame->State().IsModified(),
              "quadrant jump is exact and preserves active operation");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        const auto* quadrantLine = As<Line>(frame->State().GetDocument().layers[0].elements.back());
        Check(quadrantLine && quadrantLine->end.x == 12.25 && quadrantLine->end.y == 2.5,
              "fixed quadrant jump completes active line");

        Document perpendicularDoc;
        perpendicularDoc.drawingScale = 2;
        perpendicularDoc.layers[0].elements.push_back(Element{Circle{{10.25, 2.5}, 3}});
        frame->State().Reset(perpendicularDoc);
        frame->GetEventHandler()->ProcessEvent(lineMode);
        RunJump(canvas, JumpKind::Absolute, "0.25", "2.5");
        wxCommandEvent perpendicularEvent(wxEVT_MENU, perpendicularId);
        canvas->GetEventHandler()->ProcessEvent(perpendicularEvent);
        Check(close(canvas->Candidate(), 0.25, 2.5) && !frame->State().LastPoint() && !frame->State().IsModified(),
              "perpendicular without last preserves current and document");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        RunJump(canvas, JumpKind::Absolute, "100", "100");
        canvas->GetEventHandler()->ProcessEvent(perpendicularEvent);
        Check(close(canvas->Candidate(), 100, 100) && close(frame->State().PendingPoint(), 0.25, 2.5) && !frame->State().IsModified(),
              "missing perpendicular preserves current and active operation");
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        canvas->GetEventHandler()->ProcessEvent(perpendicularEvent);
        Check(close(canvas->Candidate(), 7.25, 2.5) && close(frame->State().PendingPoint(), 0.25, 2.5) && !frame->State().IsModified(),
              "perpendicular uses last, scaled area, and bypasses snap without editing");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        const auto* perpendicularLine = As<Line>(frame->State().GetDocument().layers[0].elements.back());
        Check(perpendicularLine && perpendicularLine->end.x == 7.25 && perpendicularLine->end.y == 2.5,
              "fixed perpendicular jump completes active line");

        Document tangentDoc;
        tangentDoc.drawingScale = 2;
        tangentDoc.layers[0].elements.push_back(Element{Circle{{10.25, 2.5}, 5}});
        frame->State().Reset(tangentDoc);
        frame->GetEventHandler()->ProcessEvent(lineMode);
        RunJump(canvas, JumpKind::Absolute, "0.25", "2.5");
        wxCommandEvent tangentEvent(wxEVT_MENU, tangentId);
        canvas->GetEventHandler()->ProcessEvent(tangentEvent);
        Check(close(canvas->Candidate(), 0.25, 2.5) && !frame->State().LastPoint() && !frame->State().IsModified(),
              "tangent without last preserves current and document");
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        RunJump(canvas, JumpKind::Absolute, "100", "100");
        canvas->GetEventHandler()->ProcessEvent(tangentEvent);
        Check(close(canvas->Candidate(), 100, 100) && close(frame->State().PendingPoint(), 0.25, 2.5) && !frame->State().IsModified(),
              "missing tangent preserves current and active operation");
        RunJump(canvas, JumpKind::Absolute, "0", "0");
        canvas->GetEventHandler()->ProcessEvent(tangentEvent);
        const double tangentY = 2.5 - std::sqrt(18.75);
        Check(close(canvas->Candidate(), 7.75, tangentY) && close(frame->State().PendingPoint(), 0.25, 2.5) && !frame->State().IsModified(),
              "tangent uses last, scaled area, and bypasses snap without editing");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Mouse(canvas, wxEVT_LEFT_DOWN, 300, 200);
        const auto* tangentLine = As<Line>(frame->State().GetDocument().layers[0].elements.back());
        Check(tangentLine && std::abs(tangentLine->end.x - 7.75) < 1e-8 && std::abs(tangentLine->end.y - tangentY) < 1e-8,
              "fixed tangent jump completes active line");
    }
    frame->State().Reset();
    frame->Destroy();
    wxTheApp->Yield();
    delete wxConfigBase::Set(previousConfig);
    if (!configPath.empty()) wxRemoveFile(configPath);
    wxTheApp->OnExit();
    wxEntryCleanup();
    return failures ? 1 : 0;
}
