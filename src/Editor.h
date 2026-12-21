#pragma once

#include "DrawingState.h"
#include "Grid.h"

#include <wx/wx.h>
#include <memory>
#include <optional>

class DrawingCanvas;
class wxToolBar;
class wxCheckListBox;

namespace vector2 {
enum class JumpKind { Absolute, CurrentXY, CurrentPolar, LastXY, LastPolar };
enum class NearestKind;
std::unique_ptr<wxMenu> CreateJumpMenu(bool hasCurrent, bool hasLast);
std::optional<Point> CalculateJump(JumpKind kind, double first, double second,
                                   const std::optional<Point>& current, const std::optional<Point>& last);
struct CoordinateReadout {
    wxString current;
    wxString last;
    wxString relative;
    wxString polar;
    wxString currentX;
    wxString currentY;
    wxString relativeX;
    wxString relativeY;
};
CoordinateReadout FormatCoordinates(const std::optional<Point>& current, const std::optional<Point>& last);
void DrawDrawingCursor(wxGraphicsContext& gc, double x, double y, int halfSize);
void DrawRotationGuide(wxGraphicsContext& gc, Point centre, Point candidate, double offsetX, double offsetY, double scale);
void DrawCirclePreview(wxGraphicsContext& gc, Point centre, Point candidate, double offsetX, double offsetY, double scale);
void DrawQuadrantPreview(wxGraphicsContext& gc, Point centre, Point candidate, double offsetX, double offsetY, double scale);
void DrawThreePointArc(wxGraphicsContext& gc, const ThreePointArc& arc, double offsetX, double offsetY, double scale);
void DrawPolylinePreview(wxGraphicsContext& gc, const std::vector<Point>& points, const std::optional<Point>& candidate,
                         bool closed, double offsetX, double offsetY, double scale);
void DrawDocumentElements(wxGraphicsContext& gc, const DrawingState& state, bool moveMode, bool groupMode,
                          const std::optional<Point>& candidate, double offsetX, double offsetY, double scale,
                          bool rotateMode = false, bool mirrorMode = false, bool scaleMode = false, bool stretchMode = false);
void DrawSelectionBox(wxGraphicsContext& gc, const DrawingState& state, const std::optional<Point>& candidate,
                      double offsetX, double offsetY, double scale, bool pointsOnly = false);
}

class MainFrame : public wxFrame {
public:
    MainFrame();
    void UpdateInformation();
    // A short message shown in place of the instruction until the next action; empty clears it.
    void SetNotice(const wxString& notice) { notice_ = notice; UpdateInformation(); }
    void RefreshLayerList();
    void LayerChanged();
    void OnLayerNew();
    void OnLayerRename();
    void OnLayerDelete();
    void OnLayerMove(bool up);
    void OnLayerVisibility(int row);
    void OnLayerSelected();
    void OnShowAllLayers();
    vector2::DrawingState& State() { return state_; }
    bool SnapEnabled() const { return snapEnabled_; }
    double JumpArea() const { return jumpArea_; }
    bool IsViewMode() const { return mode_ == Mode::View; }
    bool IsPolylineMode() const { return mode_ == Mode::Polyline; }
    bool IsPolygonMode() const { return mode_ == Mode::Polygon; }
    bool IsBoxMode() const { return mode_ == Mode::Box; }
    bool IsCircleMode() const { return mode_ == Mode::Circle; }
    bool IsCentreArcMode() const { return mode_ == Mode::CentreArc; }
    bool IsQuadrantMode() const { return mode_ == Mode::Quadrant; }
    bool IsThreePointArcMode() const { return mode_ == Mode::ThreePointArc; }
    bool IsTextMode() const { return mode_ == Mode::Text; }
    const wxFont& TextFont() const { return textFont_; }
    bool IsMoveMode() const { return mode_ == Mode::Move; }
    bool IsCopyMode() const { return mode_ == Mode::Copy; }
    bool IsRotateMode() const { return mode_ == Mode::Rotate; }
    bool IsScaleMode() const { return mode_ == Mode::Scale; }
    bool IsStretchMode() const { return mode_ == Mode::Stretch; }
    bool IsBreakMode() const { return mode_ == Mode::Break; }
    bool IsMirrorMode() const { return mode_ == Mode::Mirror; }
    bool IsGroupMode() const { return mode_ == Mode::Group; }
    bool IsSymbolMode() const { return mode_ == Mode::Symbol; }
    bool IsUngroupMode() const { return mode_ == Mode::Ungroup; }
    bool IsDeleteMode() const { return mode_ == Mode::Delete; }
    bool IsPropertiesMode() const { return mode_ == Mode::Properties; }
    bool IsSelectionMode() const { return IsMoveMode() || IsCopyMode() || IsRotateMode() || IsScaleMode() || IsStretchMode() || IsBreakMode() || IsMirrorMode() || IsGroupMode() || IsSymbolMode() || IsUngroupMode() || IsDeleteMode() || IsPropertiesMode(); }
    vector2::GridMode GetGridMode() const { return gridMode_; }

private:
    enum class Mode { View, Line, Polyline, Polygon, Box, Circle, CentreArc, Quadrant, ThreePointArc, Text, Move, Copy, Rotate, Scale, Stretch, Break, Mirror, Group, Symbol, Ungroup, Delete, Properties };
    void SetMode(Mode mode);
    void ChooseTextFont();
    void ChooseJumpArea();
    bool ConfirmDiscard();
    bool Save(bool saveAs);
    void OnNew(wxCommandEvent&);
    void OnOpen(wxCommandEvent&);
    void OnSave(wxCommandEvent&);
    void OnSaveAs(wxCommandEvent&);
    void OnExit(wxCommandEvent&);
    void OnClose(wxCloseEvent&);
    void OnUndo(wxCommandEvent&);
    void OnRedo(wxCommandEvent&);
    void OnSnap(wxCommandEvent& event);
    void OnZoomIn(wxCommandEvent&);
    void OnZoomOut(wxCommandEvent&);
    void OnFit(wxCommandEvent&);
    void OnAbout(wxCommandEvent&);

    vector2::DrawingState state_;
    DrawingCanvas* canvas_ = nullptr;
    wxToolBar* palette_ = nullptr;
    wxToolBar* editPalette_ = nullptr;
    wxCheckListBox* layerList_ = nullptr;
    wxString notice_;
    wxStaticText* instruction_ = nullptr;
    wxStaticText* details_ = nullptr;
    wxStaticText* currentX_ = nullptr;
    wxStaticText* currentY_ = nullptr;
    wxStaticText* lastCoordinates_ = nullptr;
    wxStaticText* relativeX_ = nullptr;
    wxStaticText* relativeY_ = nullptr;
    wxStaticText* polarCoordinates_ = nullptr;
    wxString path_;
    wxFont textFont_;
    bool textEntryActive_ = false;
    bool snapEnabled_ = true;
    double jumpArea_ = 30.0;
    Mode mode_ = Mode::View;
    vector2::GridMode gridMode_ = vector2::GridMode::Visible;
};

class DrawingCanvas : public wxPanel {
public:
    explicit DrawingCanvas(MainFrame* frame);
    void FitPage();
    void Zoom(double factor, wxPoint anchor);
    void ZoomAtCentre(double factor);
    void ResetInteraction();
    void StopSelectionDrag();
    void StopPan();
    void RefreshCandidate();
    void UpdateScrollbars();
    void Jump(vector2::JumpKind kind);
    const std::optional<vector2::Point>& Candidate() const { return candidate_; }
    double ZoomFactor() const { return pixelsPerUnit_; }

private:
    vector2::Point ToDrawing(wxPoint screen) const;
    vector2::Point Snap(vector2::Point point) const;
    void UpdateCandidate(wxPoint position);
    void SetJumpPoint(vector2::Point point);
    void JumpNearest(vector2::NearestKind kind);
    double TouchTolerance() const;
    bool SelectTouch(wxPoint position);
    void HandleSelectionResult(vector2::MoveResult result);
    void CompleteGrouping();
    void OnPaint(wxPaintEvent&);
    void StartPan(wxPoint position, bool leftButton);
    void EndPan(wxPoint position);
    void OnLeftDown(wxMouseEvent& event);
    void OnLeftDoubleClick(wxMouseEvent& event);
    void OnLeftUp(wxMouseEvent& event);
    void OnRightDown(wxMouseEvent& event);
    void OnMiddleDown(wxMouseEvent& event);
    void OnMiddleUp(wxMouseEvent& event);
    void OnMotion(wxMouseEvent& event);
    void OnLeave(wxMouseEvent&);
    void OnWheel(wxMouseEvent& event);
    void OnKeyDown(wxKeyEvent& event);
    void OnChar(wxKeyEvent& event);
    void OnCaptureLost(wxMouseCaptureLostEvent&);
    void OnScroll(wxScrollWinEvent& event);
    void OnSize(wxSizeEvent& event);

    std::optional<wxChar> pendingHighSurrogate_;

    struct ScrollAxis {
        double minimum = 0;
        double span = 1;
        int thumb = 1;
    };
    MainFrame* frame_;
    double pixelsPerUnit_ = 2.0;
    double offsetX_ = 40;
    double offsetY_ = 40;
    bool panning_ = false;
    bool panWithLeft_ = false;
    bool panDragged_ = false;
    wxPoint panStart_;
    bool selectionPress_ = false;
    bool selectionDragged_ = false;
    std::optional<vector2::DrawingState::SelectionCheckpoint> selectionBeforeBoxClick_;
    wxPoint selectionPressPosition_;
    std::optional<vector2::Point> selectionJumpPoint_;
    bool trackingScrollbar_ = false;
    bool jumpLocked_ = false;
    bool contextOpen_ = false;
    ScrollAxis horizontal_;
    ScrollAxis vertical_;
    wxPoint lastMouse_;
    std::optional<vector2::Point> candidate_;
};
