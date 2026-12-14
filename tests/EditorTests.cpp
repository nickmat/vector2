#include "Editor.h"

#include <wx/dcmemory.h>
#include <wx/iconbndl.h>

#include <cmath>
#include <iostream>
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
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Mouse(canvas, wxEVT_LEFT_UP, 400, 250);
        Check(!frame->State().PendingPoint() && Lines(frame) == 0, "initial click in view mode does not draw");
        wxCommandEvent startLine(wxEVT_MENU, frame->GetMenuBar()->FindMenuItem("Draw", "Line"));
        frame->GetEventHandler()->ProcessEvent(startLine);
        Check(!frame->IsViewMode(), "line mode can be selected");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Check(canvas->Candidate().has_value(), "mouse position produces candidate");
        Mouse(canvas, wxEVT_LEAVE_WINDOW, 400, 250);
        Check(!canvas->Candidate(), "drawing cursor disappears when the pointer leaves");
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Check(canvas->Candidate().has_value(), "drawing cursor returns when the pointer moves over the canvas");
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Check(frame->State().PendingPoint().has_value(), "first click begins line");
        Mouse(canvas, wxEVT_MOTION, 500, 300);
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
                  frame->State().SelectedPoints().size() == 1, "left drag selects only enclosed point");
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
            wxCommandEvent group(wxEVT_MENU, groupId);
            frame->GetEventHandler()->ProcessEvent(group);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_MOTION, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->IsGroupMode() && frame->State().GetDocument().layers[0].elements.size() == 1 &&
                  vector2::As<vector2::Group>(frame->State().GetDocument().layers[0].elements[0]),
                  "group menu and drag create a group");
            wxCommandEvent ungroup(wxEVT_MENU, ungroupId);
            frame->GetEventHandler()->ProcessEvent(ungroup);
            Mouse(canvas, wxEVT_LEFT_DOWN, 280, 160);
            Mouse(canvas, wxEVT_LEFT_UP, 280, 160);
            Mouse(canvas, wxEVT_LEFT_DOWN, 420, 210);
            Mouse(canvas, wxEVT_LEFT_UP, 420, 210);
            Check(frame->IsUngroupMode() && frame->State().GetDocument().layers[0].elements.size() == 2,
                  "ungroup menu and two-click selection release the group");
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
    }
    frame->State().Reset();
    frame->Destroy();
    wxTheApp->Yield();
    wxTheApp->OnExit();
    wxEntryCleanup();
    return failures ? 1 : 0;
}
