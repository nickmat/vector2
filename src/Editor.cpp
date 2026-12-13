#include "Editor.h"

#include <wx/artprov.h>
#include <wx/dcmemory.h>
#include <wx/dcbuffer.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/graphics.h>
#include <wx/iconbndl.h>
#include <wx/toolbar.h>

#ifndef __WXMSW__
#include "../assets/vector.xpm"
#endif

#include <algorithm>
#include <cmath>
#include <functional>
#include <memory>
#include <utility>

namespace {
enum {
    ID_Snap = wxID_HIGHEST + 1,
    ID_Line,
    ID_Polyline,
    ID_ViewMode,
    ID_ZoomIn,
    ID_ZoomOut,
    ID_Fit,
    ID_GridVisible
};
constexpr double MinZoom = 0.001;
constexpr double MaxZoom = 100.0;
constexpr int ScrollRange = 100000;
constexpr int ScrollStep = 40;

enum class ToolIcon { Line, Polyline };

wxBitmap MakeToolIcon(ToolIcon icon, int size) {
    const wxColour background(255, 0, 255);
    wxBitmap bitmap(size, size);
    {
        wxMemoryDC dc(bitmap);
        dc.SetBackground(wxBrush(background));
        dc.Clear();
        dc.SetPen(wxPen(*wxBLACK, std::max(1, size / 12)));
        dc.SetBrush(*wxBLACK_BRUSH);
        const int m = size / 5, hi = size - m - 1;
        const int dot = std::max(2, size / 6);
        wxPoint points[4];
        int count = 0;
        if (icon == ToolIcon::Line) {
            points[count++] = wxPoint(m, hi);
            points[count++] = wxPoint(hi, m);
        } else {
            points[count++] = wxPoint(m, hi);
            points[count++] = wxPoint(size * 2 / 5, size * 2 / 5);
            points[count++] = wxPoint(size * 3 / 5, size * 3 / 5);
            points[count++] = wxPoint(hi, m);
        }
        dc.DrawLines(count, points);
        for (int i = 0; i < count; ++i)
            dc.DrawRectangle(points[i].x - dot / 2, points[i].y - dot / 2, dot, dot);
        dc.SelectObject(wxNullBitmap);
    }
    bitmap.SetMask(new wxMask(bitmap, background));
    return bitmap;
}
}

MainFrame::MainFrame()
    : wxFrame(nullptr, wxID_ANY, "Vector2", wxDefaultPosition, wxSize(1050, 750)) {
#ifdef __WXMSW__
    wxIconBundle icons;
    for (int size : {16, 24, 32, 48, 64, 128, 256}) {
        wxIcon icon("VECTOR_ICON", wxBITMAP_TYPE_ICO_RESOURCE, size, size);
        if (icon.IsOk()) icons.AddIcon(icon);
    }
    if (icons.IsEmpty()) wxLogError("Could not load the Vector application icon.");
    else SetIcons(icons);
#else
    wxIcon icon(vector_icon_xpm);
    if (!icon.IsOk()) wxLogError("Could not load the Vector application icon.");
    else SetIcon(icon);
#endif
    auto* file = new wxMenu;
    file->Append(wxID_NEW, "&New\tCtrl+N");
    file->Append(wxID_OPEN, "&Open...\tCtrl+O");
    file->Append(wxID_SAVE, "&Save\tCtrl+S");
    file->Append(wxID_SAVEAS, "Save &As...\tCtrl+Shift+S");
    file->AppendSeparator();
    file->Append(wxID_EXIT, "E&xit\tAlt+F4");
    auto* edit = new wxMenu;
    edit->Append(wxID_UNDO, "&Undo\tCtrl+Z");
    edit->Append(wxID_REDO, "&Redo\tCtrl+Y");
    auto* draw = new wxMenu;
    draw->AppendCheckItem(ID_Line, "&Line\tL");
    draw->AppendCheckItem(ID_Polyline, "&Polyline\tP");
    auto* view = new wxMenu;
    view->AppendCheckItem(ID_ViewMode, "&View mode\tV");
    view->AppendSeparator();
    view->AppendCheckItem(ID_Snap, "&Grid and endpoint snap");
    view->Check(ID_Snap, true);
    view->AppendCheckItem(ID_GridVisible, "Show g&rid");
    view->Check(ID_GridVisible, true);
    view->Append(ID_ZoomIn, "Zoom &in\tCtrl++");
    view->Append(ID_ZoomOut, "Zoom &out\tCtrl+-");
    view->Append(ID_Fit, "&Fit page\tCtrl+0");
    auto* help = new wxMenu;
    help->Append(wxID_ABOUT, "&About");
    auto* menus = new wxMenuBar;
    menus->Append(file, "&File");
    menus->Append(edit, "&Edit");
    menus->Append(draw, "&Draw");
    menus->Append(view, "&View");
    menus->Append(help, "&Help");
    SetMenuBar(menus);

    auto* toolbar = CreateToolBar(wxTB_HORIZONTAL);
    toolbar->AddTool(wxID_NEW, "New", wxArtProvider::GetBitmap(wxART_NEW, wxART_TOOLBAR), "New drawing");
    toolbar->AddTool(wxID_OPEN, "Open", wxArtProvider::GetBitmap(wxART_FILE_OPEN, wxART_TOOLBAR), "Open SVG");
    toolbar->AddTool(wxID_SAVE, "Save", wxArtProvider::GetBitmap(wxART_FILE_SAVE, wxART_TOOLBAR), "Save SVG");
    toolbar->AddSeparator();
    toolbar->AddTool(wxID_UNDO, "Undo", wxArtProvider::GetBitmap(wxART_UNDO, wxART_TOOLBAR), "Undo");
    toolbar->AddTool(wxID_REDO, "Redo", wxArtProvider::GetBitmap(wxART_REDO, wxART_TOOLBAR), "Redo");
    toolbar->AddSeparator();
    toolbar->AddCheckTool(ID_Snap, "Snap", wxArtProvider::GetBitmap(wxART_TICK_MARK, wxART_TOOLBAR), wxNullBitmap, "Toggle grid and endpoint snap");
    toolbar->AddTool(ID_ZoomIn, "Zoom in", wxArtProvider::GetBitmap(wxART_PLUS, wxART_TOOLBAR), "Zoom in");
    toolbar->AddTool(ID_ZoomOut, "Zoom out", wxArtProvider::GetBitmap(wxART_MINUS, wxART_TOOLBAR), "Zoom out");
    toolbar->AddTool(ID_Fit, "Fit page", wxArtProvider::GetBitmap(wxART_NORMAL_FILE, wxART_TOOLBAR), "Fit page");
    toolbar->Realize();
    toolbar->ToggleTool(ID_Snap, true);

    int iconSize = wxArtProvider::GetSizeHint(wxART_TOOLBAR, this).x;
    if (iconSize <= 0) iconSize = FromDIP(24);
    palette_ = new wxToolBar(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
        wxTB_VERTICAL | wxTB_FLAT);
    palette_->AddCheckTool(ID_ViewMode, "View", wxArtProvider::GetBitmap(wxART_FIND, wxART_TOOLBAR),
        wxNullBitmap, "View mode (V): drag to pan");
    palette_->AddSeparator();
    palette_->AddCheckTool(ID_Line, "Line", MakeToolIcon(ToolIcon::Line, iconSize),
        wxNullBitmap, "Line (L)");
    palette_->AddCheckTool(ID_Polyline, "Polyline", MakeToolIcon(ToolIcon::Polyline, iconSize),
        wxNullBitmap, "Polyline (P)");
    palette_->Realize();
    palette_->ToggleTool(ID_ViewMode, true);

    auto* root = new wxBoxSizer(wxVERTICAL);
    canvas_ = new DrawingCanvas(this);
    auto* work = new wxBoxSizer(wxHORIZONTAL);
    work->Add(palette_, 0, wxEXPAND);
    work->Add(canvas_, 1, wxEXPAND);
    root->Add(work, 1, wxEXPAND);
    auto* info = new wxPanel(this);
    auto* infoSizer = new wxBoxSizer(wxVERTICAL);
    instruction_ = new wxStaticText(info, wxID_ANY, "");
    details_ = new wxStaticText(info, wxID_ANY, "");
    infoSizer->Add(instruction_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 5);
    infoSizer->Add(details_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxBOTTOM, 5);
    info->SetSizer(infoSizer);
    root->Add(info, 0, wxEXPAND);
    SetSizer(root);

    Bind(wxEVT_MENU, &MainFrame::OnNew, this, wxID_NEW);
    Bind(wxEVT_MENU, &MainFrame::OnOpen, this, wxID_OPEN);
    Bind(wxEVT_MENU, &MainFrame::OnSave, this, wxID_SAVE);
    Bind(wxEVT_MENU, &MainFrame::OnSaveAs, this, wxID_SAVEAS);
    Bind(wxEVT_MENU, &MainFrame::OnExit, this, wxID_EXIT);
    Bind(wxEVT_MENU, &MainFrame::OnUndo, this, wxID_UNDO);
    Bind(wxEVT_MENU, &MainFrame::OnRedo, this, wxID_REDO);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Line); }, ID_Line);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Polyline); }, ID_Polyline);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::View); }, ID_ViewMode);
    Bind(wxEVT_MENU, &MainFrame::OnSnap, this, ID_Snap);
    Bind(wxEVT_MENU, [this](wxCommandEvent& event) {
        gridMode_ = event.IsChecked() ? vector2::GridMode::Visible : vector2::GridMode::Hidden;
        canvas_->Refresh(false);
    }, ID_GridVisible);
    Bind(wxEVT_MENU, &MainFrame::OnZoomIn, this, ID_ZoomIn);
    Bind(wxEVT_MENU, &MainFrame::OnZoomOut, this, ID_ZoomOut);
    Bind(wxEVT_MENU, &MainFrame::OnFit, this, ID_Fit);
    Bind(wxEVT_MENU, &MainFrame::OnAbout, this, wxID_ABOUT);
    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::OnClose, this);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Enable(state_.CanUndo()); }, wxID_UNDO);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Enable(state_.CanRedo()); }, wxID_REDO);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(snapEnabled_); }, ID_Snap);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::View); }, ID_ViewMode);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Line); }, ID_Line);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Polyline); }, ID_Polyline);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(gridMode_ == vector2::GridMode::Visible); }, ID_GridVisible);
    Centre();
    UpdateInformation();
}

void MainFrame::SetMode(Mode mode) {
    if (mode_ != mode) {
        state_.Cancel();
        mode_ = mode;
    }
    palette_->ToggleTool(ID_ViewMode, mode_ == Mode::View);
    palette_->ToggleTool(ID_Line, mode_ == Mode::Line);
    palette_->ToggleTool(ID_Polyline, mode_ == Mode::Polyline);
    canvas_->SetCursor(wxCursor(IsViewMode() ? wxCURSOR_HAND : wxCURSOR_CROSS));
    canvas_->SetFocus();
    canvas_->UpdateScrollbars();
    canvas_->RefreshCandidate();
}

void MainFrame::UpdateInformation() {
    instruction_->SetLabel(IsViewMode()
        ? "View: drag to pan. Wheel scrolls; Ctrl+wheel zooms."
        : IsPolylineMode()
            ? (state_.PendingPolyline().empty()
                ? "Polyline: choose the start point."
                : "Polyline: click for points; double-click to finish. Esc cancels.")
            : state_.PendingPoint()
                ? "Line: choose the endpoint. Esc cancels the line."
                : "Line: choose the start point. Wheel scrolls; Ctrl+wheel zooms.");
    auto pointText = [](const std::optional<vector2::Point>& p) -> wxString {
        return p ? wxString::Format("%.2f, %.2f mm", p->x, p->y) : wxString("--");
    };
    details_->SetLabel(wxString::Format("Mouse: %s    Last: %s    Snap: %s (5 mm)    Zoom: %.1f px/mm",
        pointText(canvas_->Candidate()), pointText(state_.LastPoint()),
        snapEnabled_ ? "on" : "off", canvas_->ZoomFactor()));
    wxString name = path_.empty() ? "Untitled" : wxFileName(path_).GetFullName();
    SetTitle("Vector2 - " + name + (state_.IsModified() ? " *" : ""));
}

bool MainFrame::ConfirmDiscard() {
    if (!state_.IsModified()) return true;
    int answer = wxMessageBox("Save changes to the current drawing?", "Vector2",
        wxYES_NO | wxCANCEL | wxICON_QUESTION, this);
    if (answer == wxCANCEL) return false;
    return answer == wxNO || Save(false);
}

bool MainFrame::Save(bool saveAs) {
    wxString target = path_;
    if (saveAs || target.empty()) {
        wxFileDialog dialog(this, "Save drawing", "", "", "SVG files (*.svg)|*.svg",
            wxFD_SAVE | wxFD_OVERWRITE_PROMPT);
        if (dialog.ShowModal() != wxID_OK) return false;
        target = dialog.GetPath();
        if (wxFileName(target).GetExt().empty()) {
            target += ".svg";
            if (wxFileExists(target) && wxMessageBox("Replace the existing file?", "Save drawing",
                wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) != wxYES) return false;
        }
    }
    wxString error;
    if (!vector2::SaveSvg(state_.GetDocument(), target, error)) {
        wxMessageBox(error, "Could not save drawing", wxOK | wxICON_ERROR, this);
        return false;
    }
    path_ = target;
    state_.MarkSaved();
    UpdateInformation();
    return true;
}

void MainFrame::OnNew(wxCommandEvent&) {
    if (!ConfirmDiscard()) return;
    state_.Reset();
    path_.clear();
    canvas_->ResetInteraction();
    canvas_->FitPage();
    UpdateInformation();
}

void MainFrame::OnOpen(wxCommandEvent&) {
    if (!ConfirmDiscard()) return;
    wxFileDialog dialog(this, "Open drawing", "", "", "SVG files (*.svg)|*.svg",
        wxFD_OPEN | wxFD_FILE_MUST_EXIST);
    if (dialog.ShowModal() != wxID_OK) return;
    vector2::Document document;
    wxString error;
    if (!vector2::LoadSvg(dialog.GetPath(), document, error)) {
        wxMessageBox(error, "Could not open drawing", wxOK | wxICON_ERROR, this);
        return;
    }
    state_.Reset(std::move(document));
    path_ = dialog.GetPath();
    canvas_->ResetInteraction();
    canvas_->FitPage();
    UpdateInformation();
}

void MainFrame::OnSave(wxCommandEvent&) { Save(false); }
void MainFrame::OnSaveAs(wxCommandEvent&) { Save(true); }
void MainFrame::OnExit(wxCommandEvent&) { Close(); }
void MainFrame::OnClose(wxCloseEvent& event) {
    if (event.CanVeto() && !ConfirmDiscard()) { event.Veto(); return; }
    Destroy();
}
void MainFrame::OnUndo(wxCommandEvent&) { state_.Undo(); canvas_->UpdateScrollbars(); canvas_->RefreshCandidate(); }
void MainFrame::OnRedo(wxCommandEvent&) { state_.Redo(); canvas_->UpdateScrollbars(); canvas_->RefreshCandidate(); }
void MainFrame::OnSnap(wxCommandEvent& event) { snapEnabled_ = event.IsChecked(); canvas_->RefreshCandidate(); }
void MainFrame::OnZoomIn(wxCommandEvent&) { canvas_->ZoomAtCentre(1.25); }
void MainFrame::OnZoomOut(wxCommandEvent&) { canvas_->ZoomAtCentre(1.0 / 1.25); }
void MainFrame::OnFit(wxCommandEvent&) { canvas_->FitPage(); }
void MainFrame::OnAbout(wxCommandEvent&) {
    wxMessageBox("Vector2\nA step-by-step vector drawing application.", "About Vector2", wxOK | wxICON_INFORMATION, this);
}

DrawingCanvas::DrawingCanvas(MainFrame* frame)
    : wxPanel(frame, wxID_ANY, wxDefaultPosition, wxDefaultSize, wxHSCROLL | wxVSCROLL | wxALWAYS_SHOW_SB), frame_(frame) {
    SetBackgroundStyle(wxBG_STYLE_PAINT);
    SetCursor(wxCursor(wxCURSOR_HAND));
    Bind(wxEVT_PAINT, &DrawingCanvas::OnPaint, this);
    Bind(wxEVT_LEFT_DOWN, &DrawingCanvas::OnLeftDown, this);
    Bind(wxEVT_LEFT_DCLICK, &DrawingCanvas::OnLeftDoubleClick, this);
    Bind(wxEVT_LEFT_UP, &DrawingCanvas::OnLeftUp, this);
    Bind(wxEVT_MIDDLE_DOWN, &DrawingCanvas::OnMiddleDown, this);
    Bind(wxEVT_MIDDLE_UP, &DrawingCanvas::OnMiddleUp, this);
    Bind(wxEVT_MOTION, &DrawingCanvas::OnMotion, this);
    Bind(wxEVT_LEAVE_WINDOW, &DrawingCanvas::OnLeave, this);
    Bind(wxEVT_MOUSEWHEEL, &DrawingCanvas::OnWheel, this);
    Bind(wxEVT_KEY_DOWN, &DrawingCanvas::OnKeyDown, this);
    Bind(wxEVT_MOUSE_CAPTURE_LOST, &DrawingCanvas::OnCaptureLost, this);
    Bind(wxEVT_SCROLLWIN_TOP, &DrawingCanvas::OnScroll, this);
    Bind(wxEVT_SCROLLWIN_BOTTOM, &DrawingCanvas::OnScroll, this);
    Bind(wxEVT_SCROLLWIN_LINEUP, &DrawingCanvas::OnScroll, this);
    Bind(wxEVT_SCROLLWIN_LINEDOWN, &DrawingCanvas::OnScroll, this);
    Bind(wxEVT_SCROLLWIN_PAGEUP, &DrawingCanvas::OnScroll, this);
    Bind(wxEVT_SCROLLWIN_PAGEDOWN, &DrawingCanvas::OnScroll, this);
    Bind(wxEVT_SCROLLWIN_THUMBTRACK, &DrawingCanvas::OnScroll, this);
    Bind(wxEVT_SCROLLWIN_THUMBRELEASE, &DrawingCanvas::OnScroll, this);
    Bind(wxEVT_SIZE, &DrawingCanvas::OnSize, this);
    CallAfter([this] { FitPage(); });
}

vector2::Point DrawingCanvas::ToDrawing(wxPoint screen) const {
    return {(screen.x - offsetX_) / pixelsPerUnit_, (screen.y - offsetY_) / pixelsPerUnit_};
}

vector2::Point DrawingCanvas::Snap(vector2::Point point) const {
    if (!frame_->SnapEnabled()) return point;
    double best = 8.0 / pixelsPerUnit_;
    std::optional<vector2::Point> endpoint;
    auto consider = [&](const vector2::Point& p) {
        double distance = std::hypot(point.x - p.x, point.y - p.y);
        if (distance < best) { best = distance; endpoint = p; }
    };
    for (const auto& element : frame_->State().GetDocument().elements)
        vector2::ForEachPoint(element, consider);
    for (const auto& p : frame_->State().PendingPolyline()) consider(p);
    if (endpoint) return *endpoint;
    return {std::round(point.x / vector2::GridSpacing) * vector2::GridSpacing,
            std::round(point.y / vector2::GridSpacing) * vector2::GridSpacing};
}

void DrawingCanvas::UpdateCandidate(wxPoint position) {
    candidate_ = Snap(ToDrawing(position));
    frame_->UpdateInformation();
    Refresh(false);
}

void DrawingCanvas::RefreshCandidate() {
    wxPoint position = ScreenToClient(wxGetMousePosition());
    if (GetClientRect().Contains(position)) candidate_ = Snap(ToDrawing(position));
    else candidate_.reset();
    frame_->UpdateInformation();
    Refresh(false);
}

void DrawingCanvas::FitPage() {
    const auto& doc = frame_->State().GetDocument();
    wxSize size = GetClientSize();
    if (size.x <= 0 || size.y <= 0) return;
    double width = doc.pageWidthMm * doc.drawingScale;
    double height = doc.pageHeightMm * doc.drawingScale;
    pixelsPerUnit_ = std::clamp(std::min(std::max(1, size.x - 80) / width,
        std::max(1, size.y - 80) / height), MinZoom, MaxZoom);
    offsetX_ = (size.x - width * pixelsPerUnit_) / 2;
    offsetY_ = (size.y - height * pixelsPerUnit_) / 2;
    candidate_.reset();
    UpdateScrollbars();
    frame_->UpdateInformation();
    Refresh(false);
}

void DrawingCanvas::Zoom(double factor, wxPoint anchor) {
    auto point = ToDrawing(anchor);
    pixelsPerUnit_ = std::clamp(pixelsPerUnit_ * factor, MinZoom, MaxZoom);
    offsetX_ = anchor.x - point.x * pixelsPerUnit_;
    offsetY_ = anchor.y - point.y * pixelsPerUnit_;
    candidate_.reset();
    UpdateScrollbars();
    frame_->UpdateInformation();
    Refresh(false);
}
void DrawingCanvas::ZoomAtCentre(double factor) {
    wxSize size = GetClientSize();
    Zoom(factor, wxPoint(size.x / 2, size.y / 2));
}
void DrawingCanvas::ResetInteraction() { candidate_.reset(); frame_->State().Cancel(); Refresh(false); }

void DrawingCanvas::UpdateScrollbars() {
    if (trackingScrollbar_) return;
    const wxSize size = GetClientSize();
    if (size.x <= 0 || size.y <= 0) return;
    const auto& document = frame_->State().GetDocument();
    double minX = 0, minY = 0;
    double maxX = document.pageWidthMm * document.drawingScale;
    double maxY = document.pageHeightMm * document.drawingScale;
    auto include = [&](const vector2::Point& point) {
        minX = std::min(minX, point.x);
        maxX = std::max(maxX, point.x);
        minY = std::min(minY, point.y);
        maxY = std::max(maxY, point.y);
    };
    for (const auto& element : document.elements) vector2::ForEachPoint(element, include);
    for (const auto& point : frame_->State().PendingPolyline()) include(point);
    auto update = [this](int orientation, int pixels, double offset, double low, double high, ScrollAxis& axis) {
        constexpr double limit = 1e100;
        const double visible = pixels / pixelsPerUnit_;
        const double start = std::clamp(-offset / pixelsPerUnit_, -limit, limit);
        low = std::clamp(low, -limit, limit);
        high = std::clamp(high, -limit, limit);
        const double margin = visible * 0.5;
        axis.minimum = std::min(low, start) - margin;
        const double maximum = std::max(high, start + visible) + margin;
        axis.span = maximum - axis.minimum;
        axis.thumb = std::clamp(static_cast<int>(std::round(ScrollRange * visible / axis.span)), 1, ScrollRange - 1);
        const int position = std::clamp(static_cast<int>(std::round(ScrollRange * (start - axis.minimum) / axis.span)), 0, ScrollRange - axis.thumb);
        SetScrollbar(orientation, position, axis.thumb, ScrollRange, true);
    };
    update(wxHORIZONTAL, size.x, offsetX_, minX, maxX, horizontal_);
    update(wxVERTICAL, size.y, offsetY_, minY, maxY, vertical_);
}

void DrawingCanvas::OnPaint(wxPaintEvent&) {
    wxAutoBufferedPaintDC dc(this);
    dc.SetBackground(wxBrush(wxColour(215, 215, 215)));
    dc.Clear();
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc) return;
    const auto& doc = frame_->State().GetDocument();
    auto x = [this](double value) { return offsetX_ + value * pixelsPerUnit_; };
    auto y = [this](double value) { return offsetY_ + value * pixelsPerUnit_; };
    gc->SetPen(wxPen(wxColour(130, 130, 130), 1));
    gc->SetBrush(*wxWHITE_BRUSH);
    gc->DrawRectangle(x(0), y(0), doc.pageWidthMm * doc.drawingScale * pixelsPerUnit_,
        doc.pageHeightMm * doc.drawingScale * pixelsPerUnit_);
    const wxSize size = GetClientSize();
    vector2::DrawGrid(*gc, frame_->GetGridMode(), size.x, size.y, offsetX_, offsetY_,
                      pixelsPerUnit_, FromDIP(2));
    wxGraphicsPenInfo linePen(*wxBLACK);
    linePen.Width(std::max(1.0, 0.25 * doc.drawingScale * pixelsPerUnit_));
    gc->SetPen(gc->CreatePen(linePen));
    auto strokePolyline = [&](const std::vector<vector2::Point>& points) {
        if (points.size() < 2) return;
        auto path = gc->CreatePath();
        path.MoveToPoint(x(points[0].x), y(points[0].y));
        for (size_t i = 1; i < points.size(); ++i) path.AddLineToPoint(x(points[i].x), y(points[i].y));
        gc->StrokePath(path);
    };
    std::function<void(const vector2::Element&)> drawElement = [&](const vector2::Element& element) {
        if (const auto* line = vector2::As<vector2::Line>(element))
            gc->StrokeLine(x(line->start.x), y(line->start.y), x(line->end.x), y(line->end.y));
        else if (const auto* polyline = vector2::As<vector2::Polyline>(element))
            strokePolyline(polyline->points);
        else
            for (const auto& child : std::get<vector2::Group>(element.shape).children) drawElement(child);
    };
    for (const auto& element : doc.elements) drawElement(element);
    const auto& pending = frame_->State().PendingPolyline();
    if (!pending.empty()) {
        gc->SetPen(wxPen(wxColour(40, 100, 210), 1, wxPENSTYLE_SHORT_DASH));
        strokePolyline(pending);
        if (candidate_) gc->StrokeLine(x(pending.back().x), y(pending.back().y), x(candidate_->x), y(candidate_->y));
    }
    if (frame_->State().PendingPoint() && candidate_) {
        const auto& start = *frame_->State().PendingPoint();
        gc->SetPen(wxPen(wxColour(40, 100, 210), 1, wxPENSTYLE_SHORT_DASH));
        gc->StrokeLine(x(start.x), y(start.y), x(candidate_->x), y(candidate_->y));
    }
    if (frame_->State().LastPoint()) {
        const auto& point = *frame_->State().LastPoint();
        double px = x(point.x), py = y(point.y);
        gc->SetPen(wxPen(wxColour(210, 45, 45), 1));
        gc->StrokeLine(px - 8, py, px + 8, py);
        gc->StrokeLine(px, py - 8, px, py + 8);
    }
}

void DrawingCanvas::StartPan(wxPoint position, bool leftButton) {
    if (panning_) return;
    SetFocus();
    panning_ = true;
    panWithLeft_ = leftButton;
    lastMouse_ = position;
    if (!HasCapture()) CaptureMouse();
    SetCursor(wxCursor(wxCURSOR_HAND));
}
void DrawingCanvas::EndPan(wxPoint position) {
    panning_ = false;
    if (HasCapture()) ReleaseMouse();
    SetCursor(wxCursor(frame_->IsViewMode() ? wxCURSOR_HAND : wxCURSOR_CROSS));
    UpdateScrollbars();
    UpdateCandidate(position);
}
void DrawingCanvas::OnLeftDown(wxMouseEvent& event) {
    if (frame_->IsViewMode()) {
        StartPan(event.GetPosition(), true);
        return;
    }
    if (panning_) return;
    SetFocus();
    UpdateCandidate(event.GetPosition());
    if (frame_->IsPolylineMode()) {
        frame_->State().ConfirmPolylinePoint(*candidate_);
    } else if (!frame_->State().ConfirmPoint(*candidate_)) {
        wxBell();
    }
    UpdateScrollbars();
    frame_->UpdateInformation();
    Refresh(false);
}
void DrawingCanvas::OnLeftDoubleClick(wxMouseEvent& event) {
    if (!frame_->IsPolylineMode()) {
        OnLeftDown(event);
        return;
    }
    if (panning_) return;
    if (!frame_->State().FinishPolyline()) wxBell();
    UpdateScrollbars();
    UpdateCandidate(event.GetPosition());
}
void DrawingCanvas::OnLeftUp(wxMouseEvent& event) {
    if (panning_ && panWithLeft_) EndPan(event.GetPosition());
}
void DrawingCanvas::OnMiddleDown(wxMouseEvent& event) {
    StartPan(event.GetPosition(), false);
}
void DrawingCanvas::OnMiddleUp(wxMouseEvent& event) {
    if (panning_ && !panWithLeft_) EndPan(event.GetPosition());
}
void DrawingCanvas::OnMotion(wxMouseEvent& event) {
    if (panning_) {
        wxPoint position = event.GetPosition();
        offsetX_ += position.x - lastMouse_.x;
        offsetY_ += position.y - lastMouse_.y;
        lastMouse_ = position;
        UpdateScrollbars();
    }
    UpdateCandidate(event.GetPosition());
}
void DrawingCanvas::OnLeave(wxMouseEvent&) {
    if (!panning_) { candidate_.reset(); frame_->UpdateInformation(); Refresh(false); }
}
void DrawingCanvas::OnWheel(wxMouseEvent& event) {
    if (event.GetWheelRotation() == 0 || event.GetWheelDelta() == 0) return;
    const double steps = static_cast<double>(event.GetWheelRotation()) / event.GetWheelDelta();
    if (event.ControlDown()) {
        Zoom(std::pow(1.25, steps), event.GetPosition());
    } else {
        const double distance = ScrollStep * steps;
        if (event.ShiftDown() || event.GetWheelAxis() == wxMOUSE_WHEEL_HORIZONTAL)
            offsetX_ += distance;
        else
            offsetY_ += distance;
        UpdateScrollbars();
    }
    UpdateCandidate(event.GetPosition());
}
void DrawingCanvas::OnKeyDown(wxKeyEvent& event) {
    if (event.GetKeyCode() == WXK_ESCAPE) {
        frame_->State().Cancel();
        UpdateScrollbars();
        RefreshCandidate();
    } else event.Skip();
}
void DrawingCanvas::OnCaptureLost(wxMouseCaptureLostEvent&) {
    panning_ = false;
    SetCursor(wxCursor(frame_->IsViewMode() ? wxCURSOR_HAND : wxCURSOR_CROSS));
    UpdateScrollbars();
}

void DrawingCanvas::OnScroll(wxScrollWinEvent& event) {
    const bool horizontal = event.GetOrientation() == wxHORIZONTAL;
    const ScrollAxis& axis = horizontal ? horizontal_ : vertical_;
    const int orientation = horizontal ? wxHORIZONTAL : wxVERTICAL;
    int position = GetScrollPos(orientation);
    const int line = std::max(1, static_cast<int>(std::round(ScrollStep / pixelsPerUnit_ / axis.span * ScrollRange)));
    const int page = std::max(1, axis.thumb - line);
    const wxEventType type = event.GetEventType();
    if (type == wxEVT_SCROLLWIN_TOP) position = 0;
    else if (type == wxEVT_SCROLLWIN_BOTTOM) position = ScrollRange - axis.thumb;
    else if (type == wxEVT_SCROLLWIN_LINEUP) position -= line;
    else if (type == wxEVT_SCROLLWIN_LINEDOWN) position += line;
    else if (type == wxEVT_SCROLLWIN_PAGEUP) position -= page;
    else if (type == wxEVT_SCROLLWIN_PAGEDOWN) position += page;
    else position = event.GetPosition();
    position = std::clamp(position, 0, ScrollRange - axis.thumb);
    const double start = axis.minimum + axis.span * position / ScrollRange;
    if (horizontal) offsetX_ = -start * pixelsPerUnit_;
    else offsetY_ = -start * pixelsPerUnit_;
    trackingScrollbar_ = type == wxEVT_SCROLLWIN_THUMBTRACK;
    if (trackingScrollbar_) SetScrollPos(orientation, position, true);
    else UpdateScrollbars();
    RefreshCandidate();
}

void DrawingCanvas::OnSize(wxSizeEvent& event) {
    UpdateScrollbars();
    event.Skip();
}
