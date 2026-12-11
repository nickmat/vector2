#include "Editor.h"

#include <wx/iconbndl.h>

#include <cmath>
#include <iostream>

class TestApp : public wxApp {
public:
    bool OnInit() override { return true; }
};
wxIMPLEMENT_APP_NO_MAIN(TestApp);

namespace {
int failures = 0;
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
}

int main(int argc, char** argv) {
    if (!wxEntryStart(argc, argv)) return 1;
    if (!wxTheApp->CallOnInit()) { wxEntryCleanup(); return 1; }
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
        canvas->FitPage();
        Mouse(canvas, wxEVT_MOTION, 400, 250);
        Check(canvas->Candidate().has_value(), "mouse position produces candidate");
        Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
        Check(frame->State().PendingPoint().has_value(), "first click begins line");
        Mouse(canvas, wxEVT_MOTION, 500, 300);
        Mouse(canvas, wxEVT_LEFT_DOWN, 500, 300);
        Check(frame->State().GetDocument().lines.size() == 1, "second click commits line");
        Check(!frame->State().PendingPoint() && frame->State().LastPoint(), "last point retained after commit");
        wxCommandEvent undo(wxEVT_MENU, wxID_UNDO);
        frame->GetEventHandler()->ProcessEvent(undo);
        Check(frame->State().GetDocument().lines.empty(), "undo through menu event");
        wxCommandEvent redo(wxEVT_MENU, wxID_REDO);
        frame->GetEventHandler()->ProcessEvent(redo);
        Check(frame->State().GetDocument().lines.size() == 1, "redo through menu event");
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
        Check(viewId != wxNOT_FOUND && lineId != wxNOT_FOUND, "find mode menu commands");
        if (viewId != wxNOT_FOUND && lineId != wxNOT_FOUND) {
            Mouse(canvas, wxEVT_LEFT_DOWN, 450, 350);
            Check(frame->State().PendingPoint().has_value(), "start line before switching modes");
            wxCommandEvent view(wxEVT_MENU, viewId);
            frame->GetEventHandler()->ProcessEvent(view);
            Check(frame->IsViewMode() && !frame->State().PendingPoint(), "view mode cancels unfinished line");
            const auto count = frame->State().GetDocument().lines.size();
            Mouse(canvas, wxEVT_MOTION, 400, 250);
            const auto beforePan = *canvas->Candidate();
            Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
            Mouse(canvas, wxEVT_MOTION, 440, 290);
            Mouse(canvas, wxEVT_LEFT_UP, 440, 290);
            Mouse(canvas, wxEVT_MOTION, 400, 250);
            Check(canvas->Candidate() && canvas->Candidate()->x < beforePan.x && canvas->Candidate()->y < beforePan.y, "view drag pans viewport");
            Check(frame->State().GetDocument().lines.size() == count && !frame->State().PendingPoint(), "view drag never draws");
            wxCommandEvent line(wxEVT_MENU, lineId);
            frame->GetEventHandler()->ProcessEvent(line);
            Mouse(canvas, wxEVT_LEFT_DOWN, 400, 250);
            Check(!frame->IsViewMode() && frame->State().PendingPoint(), "line mode resumes drawing");
            canvas->GetEventHandler()->ProcessEvent(escape);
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
