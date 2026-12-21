#include "Editor.h"
#include "NearestGeometry.h"

#include <wx/artprov.h>
#include <wx/config.h>
#include <wx/checklst.h>
#include <wx/dcmemory.h>
#include <wx/dcbuffer.h>
#include <wx/filedlg.h>
#include <wx/filename.h>
#include <wx/fontdlg.h>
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
    ID_Polygon,
    ID_Box,
    ID_Circle,
    ID_CentreArc,
    ID_Quadrant,
    ID_ThreePointArc,
    ID_Text,
    ID_TextFont,
    ID_Move,
    ID_Copy,
    ID_Rotate,
    ID_Scale,
    ID_Stretch,
    ID_Break,
    ID_Mirror,
    ID_Group,
    ID_CreateSymbol,
    ID_Ungroup,
    ID_Delete,
    ID_ViewMode,
    ID_ZoomIn,
    ID_ZoomOut,
    ID_Fit,
    ID_GridVisible,
    ID_LayerList,
    ID_LayerNew,
    ID_LayerRename,
    ID_LayerDelete,
    ID_LayerUp,
    ID_LayerDown,
    ID_LayerShowAll,
    ID_Properties,
    ID_JumpAbsolute,
    ID_JumpCurrentXY,
    ID_JumpCurrentPolar,
    ID_JumpLastXY,
    ID_JumpLastPolar,
    ID_JumpNearestEndpoint,
    ID_JumpNearestMidpoint,
    ID_JumpNearestIntersection,
    ID_JumpNearestCentre,
    ID_JumpNearestQuadrant,
    ID_JumpNearestPerpendicular,
    ID_JumpNearestTangent,
    ID_JumpArea
};
constexpr double MinZoom = 0.001;
constexpr double MaxZoom = 100.0;
constexpr int ScrollRange = 100000;
constexpr int ScrollStep = 40;

enum class ToolIcon { Line, Polyline, Polygon, Box, Circle, CentreArc, Quadrant, ThreePointArc, Text, Move, Copy, Rotate, Scale, Stretch, Break, Mirror, Group, Ungroup, Delete, Properties };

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
        if (icon == ToolIcon::Polygon) {
            wxPoint points[] = {wxPoint(size / 2, m), wxPoint(hi, hi), wxPoint(m, hi), wxPoint(size / 2, m)};
            dc.DrawLines(4, points);
            for (int i = 0; i < 3; ++i)
                dc.DrawRectangle(points[i].x - dot / 2, points[i].y - dot / 2, dot, dot);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Box) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
            dc.DrawRectangle(m, m, hi - m, hi - m);
            dc.SetBrush(*wxBLACK_BRUSH);
            dc.DrawRectangle(m - dot / 2, m - dot / 2, dot, dot);
            dc.DrawRectangle(hi - dot / 2, hi - dot / 2, dot, dot);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Text) {
            dc.DrawLine(m, m, hi, m);
            dc.DrawLine(size / 2, m, size / 2, hi);
            dc.DrawLine(m, hi, hi, hi);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Rotate) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
            dc.DrawArc(hi, size / 2, size / 2, m, size / 2, size / 2);
            dc.DrawLine(hi, size / 2, hi - dot, size / 2 - dot);
            dc.DrawLine(hi, size / 2, hi - dot, size / 2 + dot);
            dc.DrawLine(size / 2, size / 2, size / 2, m);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Break) {
            const int c = size / 2;
            dc.DrawLine(m, c, c - dot, c);
            dc.DrawLine(c + dot, c, hi, c);
            dc.DrawLine(c - dot, hi, c + dot, m);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Stretch) {
            const int c = size / 2;
            dc.DrawLine(m, hi, c, c);
            dc.DrawLine(c, c, hi, m);
            dc.DrawLine(hi, m, hi - dot, m);
            dc.DrawLine(hi, m, hi, m + dot);
            dc.DrawRectangle(m - dot / 2, hi - dot / 2, dot, dot);
            dc.DrawRectangle(c - dot / 2, c - dot / 2, dot, dot);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Scale) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
            dc.DrawRectangle(m, m, size / 3, size / 3);
            dc.DrawRectangle(size / 2, size / 2, hi - size / 2, hi - size / 2);
            dc.DrawLine(m + size / 3, m + size / 3, hi, hi);
            dc.DrawLine(hi, hi, hi - dot, hi);
            dc.DrawLine(hi, hi, hi, hi - dot);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Mirror) {
            const int c = size / 2;
            dc.DrawLine(c, m / 2, c, size - m / 2);
            dc.DrawLine(m, hi, m, m);
            dc.DrawLine(m, m, c - 2, hi);
            dc.DrawLine(c - 2, hi, m, hi);
            dc.DrawLine(hi, hi, hi, m);
            dc.DrawLine(hi, m, c + 2, hi);
            dc.DrawLine(c + 2, hi, hi, hi);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Copy) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
            dc.DrawRectangle(m, m, hi - m - dot, hi - m - dot);
            dc.DrawRectangle(m + dot, m + dot, hi - m - dot, hi - m - dot);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Properties) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
            dc.DrawRectangle(m, m, hi - m, hi - m);
            dc.DrawLine(m + dot, m + dot, hi - dot, m + dot);
            dc.DrawLine(m + dot, size / 2, hi - dot, size / 2);
            dc.DrawLine(m + dot, hi - dot, hi - dot, hi - dot);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Delete) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
            dc.DrawRectangle(m + 1, m + 3, hi - m - 2, hi - m - 3);
            dc.DrawLine(m, m + 1, hi, m + 1);
            dc.DrawLine(size / 2 - dot, m - 1, size / 2 + dot, m - 1);
            dc.DrawLine(size / 2, m + 5, size / 2, hi - 2);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Move) {
            const int c = size / 2, a = std::max(2, size / 6);
            dc.DrawLine(m, c, hi, c);
            dc.DrawLine(c, m, c, hi);
            dc.DrawLine(m, c, m + a, c - a); dc.DrawLine(m, c, m + a, c + a);
            dc.DrawLine(hi, c, hi - a, c - a); dc.DrawLine(hi, c, hi - a, c + a);
            dc.DrawLine(c, m, c - a, m + a); dc.DrawLine(c, m, c + a, m + a);
            dc.DrawLine(c, hi, c - a, hi - a); dc.DrawLine(c, hi, c + a, hi - a);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Circle) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
            dc.DrawCircle(size / 2, size / 2, (hi - m) / 2);
            dc.SetBrush(*wxBLACK_BRUSH);
            dc.DrawRectangle(size / 2 - dot / 2, size / 2 - dot / 2, dot, dot);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Quadrant) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
            dc.DrawArc(hi, size / 2, size / 2, m, size / 2, size / 2);
            dc.SetBrush(*wxBLACK_BRUSH);
            dc.DrawRectangle(size / 2 - dot / 2, size / 2 - dot / 2, dot, dot);
            dc.DrawRectangle(hi - dot / 2, size / 2 - dot / 2, dot, dot);
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::CentreArc || icon == ToolIcon::ThreePointArc) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
            dc.DrawArc(hi, size / 2, m, size / 2, size / 2, size / 2);
            dc.SetBrush(*wxBLACK_BRUSH);
            if (icon == ToolIcon::CentreArc) dc.DrawRectangle(size / 2 - dot / 2, size / 2 - dot / 2, dot, dot);
            else {
                dc.DrawRectangle(m - dot / 2, size / 2 - dot / 2, dot, dot);
                dc.DrawRectangle(size / 2 - dot / 2, m - dot / 2, dot, dot);
                dc.DrawRectangle(hi - dot / 2, size / 2 - dot / 2, dot, dot);
            }
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
        if (icon == ToolIcon::Group || icon == ToolIcon::Ungroup) {
            dc.SetBrush(*wxTRANSPARENT_BRUSH);
            const int box = std::max(3, size / 4);
            const int y = size / 2 - box / 2;
            if (icon == ToolIcon::Group) {
                dc.DrawRectangle(m, y, box, box);
                dc.DrawRectangle(size - m - box, y, box, box);
                dc.DrawRectangle(m / 2, m / 2, size - m, size - m);
            } else {
                dc.DrawRectangle(m / 2, y, box, box);
                dc.DrawRectangle(size - m / 2 - box, y, box, box);
                const int centre = size / 2, arrow = std::max(2, size / 8);
                dc.DrawLine(centre, y - arrow, centre, m / 2);
                dc.DrawLine(centre, m / 2, centre - arrow, m / 2 + arrow);
                dc.DrawLine(centre, m / 2, centre + arrow, m / 2 + arrow);
                dc.DrawLine(centre, y + box + arrow, centre, size - m / 2);
                dc.DrawLine(centre, size - m / 2, centre - arrow, size - m / 2 - arrow);
                dc.DrawLine(centre, size - m / 2, centre + arrow, size - m / 2 - arrow);
            }
            dc.SelectObject(wxNullBitmap);
            bitmap.SetMask(new wxMask(bitmap, background));
            return bitmap;
        }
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

void vector2::DrawRotationGuide(wxGraphicsContext& gc, Point centre, Point candidate, double offsetX, double offsetY, double scale) {
    gc.SetPen(wxPen(wxColour(40, 100, 210), 1, wxPENSTYLE_SHORT_DASH));
    gc.StrokeLine(offsetX + centre.x * scale, offsetY + centre.y * scale,
                  offsetX + candidate.x * scale, offsetY + candidate.y * scale);
}

std::optional<vector2::Point> vector2::CalculateJump(JumpKind kind, double first, double second,
                                                       const std::optional<Point>& current, const std::optional<Point>& last) {
    if (!std::isfinite(first) || !std::isfinite(second)) return std::nullopt;
    if (kind == JumpKind::Absolute) return Point{first, second};
    const bool polar = kind == JumpKind::CurrentPolar || kind == JumpKind::LastPolar;
    const auto& origin = kind == JumpKind::LastXY || kind == JumpKind::LastPolar ? last : current;
    if (!origin || !FinitePoint(*origin) || (polar && first < 0)) return std::nullopt;
    Point result;
    if (polar) {
        const double angle = std::fmod(second, 360.0) * ArcPi / 180.0;
        result = {origin->x + first * std::cos(angle), origin->y + first * std::sin(angle)};
    } else result = {origin->x + first, origin->y + second};
    return FinitePoint(result) ? std::optional<Point>(result) : std::nullopt;
}

vector2::CoordinateReadout vector2::FormatCoordinates(const std::optional<Point>& current, const std::optional<Point>& last) {
    const auto number = [](double value) { return wxString::Format("%.2f", std::abs(value) < 0.005 ? 0.0 : value); };
    const auto point = [&](const std::optional<Point>& value) -> wxString {
        return value && FinitePoint(*value) ? number(value->x) + ", " + number(value->y) + " mm" : wxString("--");
    };
    CoordinateReadout result{point(current), point(last), "--", "--", "--", "--", "--", "--"};
    if (current && FinitePoint(*current)) {
        result.currentX = number(current->x);
        result.currentY = number(current->y);
    }
    if (!current || !last || !FinitePoint(*current) || !FinitePoint(*last)) return result;
    const double dx = current->x - last->x, dy = current->y - last->y;
    if (!std::isfinite(dx) || !std::isfinite(dy)) return result;
    result.relativeX = number(dx);
    result.relativeY = number(dy);
    result.relative = result.relativeX + ", " + result.relativeY + " mm";
    const double distance = std::hypot(dx, dy);
    if (!std::isfinite(distance)) return result;
    if (distance == 0) {
        result.polar = "0.00 mm, --";
    } else {
        double angle = std::atan2(dy, dx) * 180.0 / ArcPi;
        if (angle < 0) angle += 360;
        angle = std::fmod(std::round(angle * 100) / 100, 360.0);
        result.polar = number(distance) + " mm, " + number(angle) + wxString::FromUTF8("\xc2\xb0");
    }
    return result;
}

void vector2::DrawDrawingCursor(wxGraphicsContext& gc, double x, double y, int halfSize) {
    auto draw = [&] {
        gc.StrokeLine(x - halfSize, y - halfSize, x + halfSize, y + halfSize);
        gc.StrokeLine(x - halfSize, y + halfSize, x + halfSize, y - halfSize);
    };
    gc.SetPen(wxPen(*wxWHITE, std::max(3, halfSize / 2)));
    draw();
    gc.SetPen(wxPen(wxColour(30, 80, 190), std::max(1, halfSize / 4)));
    draw();
}

void vector2::DrawCirclePreview(wxGraphicsContext& gc, Point centre, Point candidate, double offsetX, double offsetY, double scale) {
    const double radius = std::hypot(candidate.x - centre.x, candidate.y - centre.y) * scale;
    if (radius <= 0 || !std::isfinite(radius)) return;
    auto path = gc.CreatePath();
    path.AddCircle(offsetX + centre.x * scale, offsetY + centre.y * scale, radius);
    gc.StrokePath(path);
}

namespace {
void StrokeArc(wxGraphicsContext& gc, const vector2::ArcGeometry& arc, double offsetX, double offsetY, double scale) {
    auto path = gc.CreatePath();
    const auto start = vector2::ArcPoint(arc, arc.start);
    path.MoveToPoint(offsetX + start.x * scale, offsetY + start.y * scale);
    path.AddArc(offsetX + arc.centre.x * scale, offsetY + arc.centre.y * scale, arc.radius * scale,
                arc.start, arc.start + arc.sweep, arc.sweep > 0);
    gc.StrokePath(path);
}
}

void vector2::DrawQuadrantPreview(wxGraphicsContext& gc, Point centre, Point candidate, double offsetX, double offsetY, double scale) {
    const auto arc = QuadrantArc(centre, candidate);
    if (arc) StrokeArc(gc, *Geometry(*arc), offsetX, offsetY, scale);
}

void vector2::DrawThreePointArc(wxGraphicsContext& gc, const ThreePointArc& arc, double offsetX, double offsetY, double scale) {
    const auto geometry = Geometry(arc);
    if (geometry) {
        const double halfSin = std::sin(geometry->sweep / 4);
        const double sagitta = 2 * geometry->radius * halfSin * halfSin * scale;
        if (std::abs(geometry->sweep) > ArcPi || !std::isfinite(sagitta) || sagitta > 0.5) {
            StrokeArc(gc, *geometry, offsetX, offsetY, scale);
            return;
        }
    }
    auto path = gc.CreatePath();
    path.MoveToPoint(offsetX + arc.start.x * scale, offsetY + arc.start.y * scale);
    path.AddLineToPoint(offsetX + arc.middle.x * scale, offsetY + arc.middle.y * scale);
    path.AddLineToPoint(offsetX + arc.end.x * scale, offsetY + arc.end.y * scale);
    gc.StrokePath(path);
}

namespace {
constexpr double TextFontPixels = 1000;

wxFont TextRenderFont(const vector2::Text& text) {
    wxFontInfo info(wxSize(0, static_cast<int>(TextFontPixels)));
    info.FaceName(text.family);
    if (text.bold) info.Bold();
    if (text.italic) info.Italic();
    return wxFont(info);
}

bool MeasureText(vector2::Text& text) {
    if (text.family.empty() || !std::isfinite(text.size) || text.size <= 0) return false;
    wxBitmap bitmap(1, 1);
    wxMemoryDC dc(bitmap);
    std::unique_ptr<wxGraphicsContext> gc(wxGraphicsContext::Create(dc));
    if (!gc) return false;
    const wxFont font = TextRenderFont(text);
    if (!font.IsOk()) return false;
    gc->SetFont(font, *wxBLACK);
    double width, height, descent, leading;
    gc->GetTextExtent(text.content.empty() ? " " : text.content, &width, &height, &descent, &leading);
    const double factor = text.size / TextFontPixels;
    text.width = width * factor;
    text.height = height * factor;
    text.descent = descent * factor;
    if (text.content.empty()) {
        vector2::Text probe = text;
        probe.content = " ";
        return vector2::ValidText(probe);
    }
    return vector2::ValidText(text);
}

void DrawTextElement(wxGraphicsContext& gc, const vector2::Text& text, const wxColour& colour,
                     double offsetX, double offsetY, double scale) {
    gc.PushState();
    gc.Translate(offsetX + text.position.x * scale, offsetY + text.position.y * scale);
    gc.Rotate(text.angle);
    if (text.mirrored) gc.Scale(1, -1);
    gc.Translate(0, (text.descent - text.height) * scale);
    gc.Scale(text.size * scale / TextFontPixels, text.size * scale / TextFontPixels);
    gc.SetFont(TextRenderFont(text), colour);
    gc.DrawText(text.content, 0, 0);
    gc.PopState();
}
}

void vector2::DrawPolylinePreview(wxGraphicsContext& gc, const std::vector<Point>& points, const std::optional<Point>& candidate,
                                  bool closed, double offsetX, double offsetY, double scale) {
    if (points.empty()) return;
    auto path = gc.CreatePath();
    const auto add = [&](Point p) { path.AddLineToPoint(offsetX + p.x * scale, offsetY + p.y * scale); };
    path.MoveToPoint(offsetX + points[0].x * scale, offsetY + points[0].y * scale);
    for (std::size_t i = 1; i < points.size(); ++i) add(points[i]);
    if (candidate) add(*candidate);
    if (closed && points.size() >= 2) path.CloseSubpath();
    gc.StrokePath(path);
}

void vector2::DrawDocumentElements(wxGraphicsContext& gc, const DrawingState& state, bool moveMode, bool groupMode,
                                   const std::optional<Point>& candidate, double offsetX, double offsetY, double scale,
                                   bool rotateMode, bool mirrorMode, bool scaleMode, bool stretchMode) {
    const auto& doc = state.GetDocument();
    const auto x = [=](double value) { return offsetX + value * scale; };
    const auto y = [=](double value) { return offsetY + value * scale; };
    wxColour textColour = *wxBLACK;
    std::function<void(const Element&)> draw = [&](const Element& element) {
        if (const auto* line = As<Line>(element)) {
            gc.StrokeLine(x(line->start.x), y(line->start.y), x(line->end.x), y(line->end.y));
        } else if (As<Polyline>(element) || As<Polygon>(element)) {
            const auto* polyline = As<Polyline>(element);
            const auto& points = polyline ? polyline->points : As<Polygon>(element)->points;
            if (points.size() < 2) return;
            auto path = gc.CreatePath();
            path.MoveToPoint(x(points[0].x), y(points[0].y));
            for (std::size_t i = 1; i < points.size(); ++i)
                path.AddLineToPoint(x(points[i].x), y(points[i].y));
            if (!polyline) path.CloseSubpath();
            gc.StrokePath(path);
        } else if (const auto* circle = As<Circle>(element)) {
            auto path = gc.CreatePath();
            path.AddCircle(x(circle->centre.x), y(circle->centre.y), circle->radius * scale);
            gc.StrokePath(path);
        } else if (const auto* arc = As<CentreArc>(element)) {
            if (const auto geometry = Geometry(*arc)) StrokeArc(gc, *geometry, offsetX, offsetY, scale);
        } else if (const auto* arc = As<ThreePointArc>(element)) {
            DrawThreePointArc(gc, *arc, offsetX, offsetY, scale);
        } else if (const auto* text = As<Text>(element)) {
            DrawTextElement(gc, *text, textColour, offsetX, offsetY, scale);
        } else {
            for (const auto& child : std::get<Group>(element.shape).children) draw(child);
        }
    };
    wxGraphicsPenInfo normal(*wxBLACK);
    normal.Width(std::max(1.0, 0.25 * doc.drawingScale * scale));
    const auto normalPen = gc.CreatePen(normal);
    const auto selectedPen = gc.CreatePen(wxGraphicsPenInfo(wxColour(130, 130, 130)).Width(1.0));
    const bool showSelection = moveMode || groupMode;
    std::size_t pointIndex = 0;
    for (const auto& layer : doc.layers) {
        for (const auto& element : layer.elements) {
            const bool selected = state.ElementSelected(element, pointIndex);
            if (!layer.visible) continue;
            gc.SetPen(showSelection && selected ? selectedPen : normalPen);
            textColour = showSelection && selected ? wxColour(130, 130, 130) : *wxBLACK;
            draw(element);
        }
    }
    if (moveMode && showSelection && state.MoveFrom() && candidate) {
        const Point delta{candidate->x - state.MoveFrom()->x, candidate->y - state.MoveFrom()->y};
        textColour = wxColour(40, 100, 210);
        gc.SetPen(wxPen(wxColour(40, 100, 210), 1, wxPENSTYLE_SHORT_DASH));
        for (const auto& element : state.MovedPreview(delta)) draw(element);
    }
    if ((rotateMode || mirrorMode || scaleMode || stretchMode) && state.MoveFrom() && candidate) {
        textColour = wxColour(40, 100, 210);
        gc.SetPen(wxPen(wxColour(40, 100, 210), 1, wxPENSTYLE_SHORT_DASH));
        const auto preview = stretchMode ? state.StretchedPreview(*candidate) : scaleMode ? state.ScaledPreview(*candidate)
            : mirrorMode ? state.MirroredPreview(*candidate) : state.RotatedPreview(*candidate);
        for (const auto& element : preview) draw(element);
    }
    if (stretchMode) {
        gc.SetPen(wxPen(wxColour(40, 100, 210), 1));
        gc.SetBrush(wxBrush(wxColour(40, 100, 210)));
        for (const auto& point : state.VisibleSelectedPoints())
            gc.DrawRectangle(x(point.x) - 3, y(point.y) - 3, 6, 6);
    }
}

void vector2::DrawSelectionBox(wxGraphicsContext& gc, const DrawingState& state, const std::optional<Point>& candidate,
                               double offsetX, double offsetY, double scale, bool pointsOnly) {
    if (!state.BoxStart() || state.BoxEnd() || !candidate) return;
    const Point a = *state.BoxStart(), b = *candidate;
    const wxColour colour = !pointsOnly && b.x < a.x ? wxColour(40, 160, 70) : wxColour(40, 100, 210);
    gc.SetPen(wxPen(colour, 1, wxPENSTYLE_SHORT_DASH));
    gc.SetBrush(wxBrush(wxColour(colour.Red(), colour.Green(), colour.Blue(), 30)));
    gc.DrawRectangle(offsetX + std::min(a.x, b.x) * scale, offsetY + std::min(a.y, b.y) * scale,
                     std::abs(b.x - a.x) * scale, std::abs(b.y - a.y) * scale);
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
    edit->AppendSeparator();
    edit->AppendCheckItem(ID_Move, "&Move\tM");
    edit->AppendCheckItem(ID_Copy, "&Copy\tShift+C");
    edit->AppendCheckItem(ID_Rotate, "&Rotate\tR");
    edit->AppendCheckItem(ID_Scale, "&Scale\tS");
    edit->AppendCheckItem(ID_Stretch, "S&tretch\tShift+S");
    edit->AppendCheckItem(ID_Break, "Brea&k\tShift+B");
    edit->AppendCheckItem(ID_Mirror, "Mi&rror\tShift+M");
    edit->AppendCheckItem(ID_Group, "&Group\tG");
    edit->AppendCheckItem(ID_CreateSymbol, "Create symbol");
    edit->AppendCheckItem(ID_Ungroup, "&Ungroup\tShift+G");
    edit->AppendCheckItem(ID_Delete, "&Delete\tD");
    edit->AppendCheckItem(ID_Properties, "&Properties\tCtrl+I");
    auto* draw = new wxMenu;
    draw->AppendCheckItem(ID_Line, "&Line\tL");
    draw->AppendCheckItem(ID_Polyline, "&Polyline\tP");
    draw->AppendCheckItem(ID_Polygon, "P&olygon\tShift+P");
    draw->AppendCheckItem(ID_Box, "&Box\tB");
    draw->AppendCheckItem(ID_Circle, "&Circle\tC");
    draw->AppendCheckItem(ID_CentreArc, "Arc (centre)");
    draw->AppendCheckItem(ID_Quadrant, "&Quadrant\tQ");
    draw->AppendCheckItem(ID_ThreePointArc, "Arc (3 point)");
    draw->AppendCheckItem(ID_Text, "&Text\tT");
    draw->Append(ID_TextFont, "Text &font...");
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
    auto* settings = new wxMenu;
    auto* preferences = new wxMenu;
    preferences->Append(ID_JumpArea, "Jump area...");
    settings->AppendSubMenu(preferences, "&Preferences");
    auto* help = new wxMenu;
    help->Append(wxID_ABOUT, "&About");
    auto* menus = new wxMenuBar;
    menus->Append(file, "&File");
    menus->Append(edit, "&Edit");
    menus->Append(draw, "&Draw");
    menus->Append(view, "&View");
    menus->Append(settings, "&Settings");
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
        wxNullBitmap, "View mode (V): click to measure, drag to pan");
    palette_->AddSeparator();
    palette_->AddCheckTool(ID_Line, "Line", MakeToolIcon(ToolIcon::Line, iconSize),
        wxNullBitmap, "Line (L)");
    palette_->AddCheckTool(ID_Polyline, "Polyline", MakeToolIcon(ToolIcon::Polyline, iconSize),
        wxNullBitmap, "Polyline (P)");
    palette_->AddCheckTool(ID_Polygon, "Polygon", MakeToolIcon(ToolIcon::Polygon, iconSize),
        wxNullBitmap, "Polygon (Shift+P): click vertices and double-click to close");
    palette_->AddCheckTool(ID_Box, "Box", MakeToolIcon(ToolIcon::Box, iconSize),
        wxNullBitmap, "Box (B): choose two opposite corners");
    palette_->AddCheckTool(ID_Circle, "Circle", MakeToolIcon(ToolIcon::Circle, iconSize),
        wxNullBitmap, "Circle (C): choose the centre, then the radius");
    palette_->AddCheckTool(ID_CentreArc, "Arc (centre)", MakeToolIcon(ToolIcon::CentreArc, iconSize),
        wxNullBitmap, "Arc (centre): choose centre, start and end angle");
    palette_->AddCheckTool(ID_Quadrant, "Quadrant", MakeToolIcon(ToolIcon::Quadrant, iconSize),
        wxNullBitmap, "Quadrant (Q): choose centre and start point");
    palette_->AddCheckTool(ID_ThreePointArc, "Arc (3 point)", MakeToolIcon(ToolIcon::ThreePointArc, iconSize),
        wxNullBitmap, "Arc (3 point): choose beginning, end and middle");
    palette_->AddCheckTool(ID_Text, "Text", MakeToolIcon(ToolIcon::Text, iconSize),
        wxNullBitmap, "Text (T): choose position, type, then press Enter");
    palette_->Realize();
    palette_->ToggleTool(ID_ViewMode, true);

    editPalette_ = new wxToolBar(this, wxID_ANY, wxDefaultPosition, wxDefaultSize,
        wxTB_VERTICAL | wxTB_FLAT);
    editPalette_->AddCheckTool(ID_Move, "Move", MakeToolIcon(ToolIcon::Move, iconSize),
        wxNullBitmap, "Move (M): click objects, double-click to finish, then pick from and to points");
    editPalette_->AddCheckTool(ID_Copy, "Copy", MakeToolIcon(ToolIcon::Copy, iconSize),
        wxNullBitmap, "Copy (Shift+C): select objects, then pick from and to points");
    editPalette_->AddCheckTool(ID_Rotate, "Rotate", MakeToolIcon(ToolIcon::Rotate, iconSize),
        wxNullBitmap, "Rotate (R): select objects, choose centre and angle");
    editPalette_->AddCheckTool(ID_Scale, "Scale", MakeToolIcon(ToolIcon::Scale, iconSize),
        wxNullBitmap, "Scale (S): select objects, then choose centre, base and scale points");
    editPalette_->AddCheckTool(ID_Stretch, "Stretch", MakeToolIcon(ToolIcon::Stretch, iconSize),
        wxNullBitmap, "Stretch (Shift+S): select points, then choose from and to points");
    editPalette_->AddCheckTool(ID_Break, "Break", MakeToolIcon(ToolIcon::Break, iconSize),
        wxNullBitmap, "Break (Shift+B): select elements, then choose two points on the cutting line");
    editPalette_->AddCheckTool(ID_Mirror, "Mirror", MakeToolIcon(ToolIcon::Mirror, iconSize),
        wxNullBitmap, "Mirror (Shift+M): select objects, then choose two points on the mirror line");
    editPalette_->AddCheckTool(ID_Group, "Group", MakeToolIcon(ToolIcon::Group, iconSize),
        wxNullBitmap, "Group (G): select objects, then click to create a group");
    editPalette_->AddCheckTool(ID_Ungroup, "Ungroup", MakeToolIcon(ToolIcon::Ungroup, iconSize),
        wxNullBitmap, "Ungroup (Shift+G): select groups, then click to release them");
    editPalette_->AddCheckTool(ID_Delete, "Delete", MakeToolIcon(ToolIcon::Delete, iconSize),
        wxNullBitmap, "Delete (D): select objects, then click to delete them");
    editPalette_->AddCheckTool(ID_Properties, "Properties", MakeToolIcon(ToolIcon::Properties, iconSize),
        wxNullBitmap, "Properties (Ctrl+I): select objects, then click to inspect or edit them");
    editPalette_->Realize();

    auto* root = new wxBoxSizer(wxVERTICAL);
    canvas_ = new DrawingCanvas(this);
    auto* work = new wxBoxSizer(wxHORIZONTAL);
    work->Add(palette_, 0, wxEXPAND);
    work->Add(editPalette_, 0, wxEXPAND);
    work->Add(canvas_, 1, wxEXPAND);
    auto* layers = new wxPanel(this);
    auto* layerSizer = new wxBoxSizer(wxVERTICAL);
    layerSizer->Add(new wxStaticText(layers, wxID_ANY, "Layers (top first)"), 0, wxALL, 5);
    layerList_ = new wxCheckListBox(layers, ID_LayerList, wxDefaultPosition, FromDIP(wxSize(170, 200)));
    layerSizer->Add(layerList_, 1, wxEXPAND | wxLEFT | wxRIGHT, 5);
    auto* buttons = new wxGridSizer(2, 2, 2);
    const std::pair<int, const char*> layerButtons[] = {
        {ID_LayerNew, "New"}, {ID_LayerRename, "Rename"}, {ID_LayerDelete, "Delete"},
        {ID_LayerShowAll, "Show all"}, {ID_LayerUp, "Up"}, {ID_LayerDown, "Down"}};
    for (const auto& [id, label] : layerButtons)
        buttons->Add(new wxButton(layers, id, label), 0, wxEXPAND);
    layerSizer->Add(buttons, 0, wxEXPAND | wxALL, 5);
    layers->SetSizer(layerSizer);
    work->Add(layers, 0, wxEXPAND);
    root->Add(work, 1, wxEXPAND);
    auto* info = new wxPanel(this);
    auto* infoSizer = new wxBoxSizer(wxVERTICAL);
    instruction_ = new wxStaticText(info, wxID_ANY, "");
    details_ = new wxStaticText(info, wxID_ANY, "");
    auto* coordinates = new wxBoxSizer(wxHORIZONTAL);
    auto* xy = new wxFlexGridSizer(2, 3, 0, FromDIP(8));
    xy->AddGrowableCol(1, 1);
    xy->AddGrowableCol(2, 1);
    const auto value = [&](const wxString& name) {
        auto* label = new wxStaticText(info, wxID_ANY, "X: --", wxDefaultPosition, FromDIP(wxSize(80, -1)),
                                       wxALIGN_RIGHT | wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
        label->SetName(name);
        return label;
    };
    currentX_ = value("current-x");
    currentY_ = value("current-y");
    relativeX_ = value("relative-x");
    relativeY_ = value("relative-y");
    xy->Add(new wxStaticText(info, wxID_ANY, "Current (absolute, mm):"), 0, wxALIGN_CENTER_VERTICAL);
    xy->Add(currentX_, 0, wxEXPAND);
    xy->Add(currentY_, 0, wxEXPAND);
    xy->Add(new wxStaticText(info, wxID_ANY, "Relative (mm):"), 0, wxALIGN_CENTER_VERTICAL);
    xy->Add(relativeX_, 0, wxEXPAND);
    xy->Add(relativeY_, 0, wxEXPAND);
    auto* other = new wxBoxSizer(wxVERTICAL);
    lastCoordinates_ = new wxStaticText(info, wxID_ANY, "Last (absolute X, Y): --", wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    polarCoordinates_ = new wxStaticText(info, wxID_ANY, "Polar (distance, angle): --", wxDefaultPosition, wxDefaultSize, wxST_NO_AUTORESIZE | wxST_ELLIPSIZE_END);
    lastCoordinates_->SetName("last-coordinates");
    polarCoordinates_->SetName("polar-coordinates");
    other->Add(lastCoordinates_, 0, wxEXPAND);
    other->Add(polarCoordinates_, 0, wxEXPAND);
    coordinates->Add(xy, 1, wxEXPAND | wxRIGHT, FromDIP(10));
    coordinates->Add(other, 1, wxEXPAND);
    infoSizer->Add(instruction_, 0, wxEXPAND | wxLEFT | wxRIGHT | wxTOP, 5);
    infoSizer->Add(coordinates, 0, wxEXPAND | wxLEFT | wxRIGHT, 5);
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
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Polygon); }, ID_Polygon);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Box); }, ID_Box);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Circle); }, ID_Circle);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::CentreArc); }, ID_CentreArc);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Quadrant); }, ID_Quadrant);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::ThreePointArc); }, ID_ThreePointArc);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Text); }, ID_Text);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { ChooseTextFont(); }, ID_TextFont);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Move); }, ID_Move);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Copy); }, ID_Copy);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Rotate); }, ID_Rotate);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Scale); }, ID_Scale);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Stretch); }, ID_Stretch);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Break); }, ID_Break);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Mirror); }, ID_Mirror);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Group); }, ID_Group);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Symbol); }, ID_CreateSymbol);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Ungroup); }, ID_Ungroup);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Delete); }, ID_Delete);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::Properties); }, ID_Properties);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { SetMode(Mode::View); }, ID_ViewMode);
    Bind(wxEVT_MENU, &MainFrame::OnSnap, this, ID_Snap);
    Bind(wxEVT_MENU, [this](wxCommandEvent& event) {
        gridMode_ = event.IsChecked() ? vector2::GridMode::Visible : vector2::GridMode::Hidden;
        canvas_->Refresh(false);
    }, ID_GridVisible);
    Bind(wxEVT_MENU, &MainFrame::OnZoomIn, this, ID_ZoomIn);
    Bind(wxEVT_MENU, &MainFrame::OnZoomOut, this, ID_ZoomOut);
    Bind(wxEVT_MENU, &MainFrame::OnFit, this, ID_Fit);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { ChooseJumpArea(); }, ID_JumpArea);
    Bind(wxEVT_MENU, &MainFrame::OnAbout, this, wxID_ABOUT);
    Bind(wxEVT_CLOSE_WINDOW, &MainFrame::OnClose, this);
    Bind(wxEVT_LISTBOX, [this](wxCommandEvent&) { OnLayerSelected(); }, ID_LayerList);
    Bind(wxEVT_CHECKLISTBOX, [this](wxCommandEvent& e) { OnLayerVisibility(e.GetInt()); }, ID_LayerList);
    Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnLayerNew(); }, ID_LayerNew);
    Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnLayerRename(); }, ID_LayerRename);
    Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnLayerDelete(); }, ID_LayerDelete);
    Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnLayerMove(true); }, ID_LayerUp);
    Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnLayerMove(false); }, ID_LayerDown);
    Bind(wxEVT_BUTTON, [this](wxCommandEvent&) { OnShowAllLayers(); }, ID_LayerShowAll);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Enable(state_.CanUndo()); }, wxID_UNDO);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Enable(state_.CanRedo()); }, wxID_REDO);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(snapEnabled_); }, ID_Snap);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::View); }, ID_ViewMode);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Line); }, ID_Line);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Polyline); }, ID_Polyline);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Polygon); }, ID_Polygon);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Box); }, ID_Box);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Circle); }, ID_Circle);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::CentreArc); }, ID_CentreArc);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Quadrant); }, ID_Quadrant);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::ThreePointArc); }, ID_ThreePointArc);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Text); }, ID_Text);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Move); }, ID_Move);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Copy); }, ID_Copy);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Rotate); }, ID_Rotate);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Scale); }, ID_Scale);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Stretch); }, ID_Stretch);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Break); }, ID_Break);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Mirror); }, ID_Mirror);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Group); }, ID_Group);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Symbol); }, ID_CreateSymbol);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Ungroup); }, ID_Ungroup);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Delete); }, ID_Delete);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(mode_ == Mode::Properties); }, ID_Properties);
    Bind(wxEVT_UPDATE_UI, [this](wxUpdateUIEvent& e) { e.Check(gridMode_ == vector2::GridMode::Visible); }, ID_GridVisible);
    auto* config = wxConfigBase::Get();
    if (config && config->HasEntry("JumpArea")) {
        double saved = 0;
        if (config->Read("JumpArea", &saved) && vector2::ValidJumpAreaWidth(saved)) jumpArea_ = saved;
        else wxLogWarning("Invalid saved jump area; using 30 mm.");
    }
    textFont_ = wxSystemSettings::GetFont(wxSYS_DEFAULT_GUI_FONT);
    textFont_.SetPointSize(12);
    Centre();
    RefreshLayerList();
    UpdateInformation();
}

namespace {
std::size_t LayerAtRow(const vector2::Document& document, int row) {
    return document.layers.size() - 1 - static_cast<std::size_t>(row);
}
}

void MainFrame::RefreshLayerList() {
    const auto& layers = state_.GetDocument().layers;
    const int count = static_cast<int>(layers.size());
    layerList_->Freeze();
    layerList_->Clear();
    for (int row = 0; row < count; ++row) {
        const auto& layer = layers[count - 1 - row];
        layerList_->Append(layer.name);
        layerList_->Check(row, layer.visible);
    }
    layerList_->SetSelection(count - 1 - static_cast<int>(state_.ActiveLayer()));
    layerList_->Thaw();
}

void MainFrame::LayerChanged() {
    if (state_.GetMoveStage() == vector2::MoveStage::BoxFirst) canvas_->StopSelectionDrag();
    RefreshLayerList();
    canvas_->UpdateScrollbars();
    canvas_->RefreshCandidate();
    canvas_->Refresh(false);
    UpdateInformation();
}

void MainFrame::OnLayerSelected() {
    const int row = layerList_->GetSelection();
    if (row == wxNOT_FOUND) return;
    state_.SetActiveLayer(LayerAtRow(state_.GetDocument(), row));
    notice_.clear();
    UpdateInformation();
    canvas_->SetFocus();
}

void MainFrame::OnLayerVisibility(int row) {
    if (row < 0 || row >= static_cast<int>(layerList_->GetCount())) return;
    state_.SetLayerVisible(LayerAtRow(state_.GetDocument(), row), layerList_->IsChecked(row));
    const bool drawing = state_.PendingPoint() || !state_.PendingPolyline().empty();
    notice_ = drawing && state_.DrawingLayerHidden()
        ? "The layer being drawn on is hidden; show it to finish this element." : wxString();
    canvas_->UpdateScrollbars();
    canvas_->RefreshCandidate();
    canvas_->Refresh(false);
    UpdateInformation();
}

void MainFrame::OnShowAllLayers() {
    for (std::size_t i = 0; i < state_.GetDocument().layers.size(); ++i) state_.SetLayerVisible(i, true);
    notice_.clear();
    LayerChanged();
}

void MainFrame::OnLayerNew() {
    wxString name = wxGetTextFromUser("Layer name:", "New layer", state_.NextLayerName(), this).Trim().Trim(false);
    if (name.empty()) return;
    if (!state_.AddLayer(name)) {
        wxMessageBox("A layer with that name already exists.", "New layer", wxOK | wxICON_WARNING, this);
        return;
    }
    notice_.clear();
    LayerChanged();
}

void MainFrame::OnLayerRename() {
    const std::size_t index = state_.ActiveLayer();
    wxString name = wxGetTextFromUser("Layer name:", "Rename layer",
        state_.GetDocument().layers[index].name, this).Trim().Trim(false);
    if (name.empty()) return;
    if (!state_.RenameLayer(index, name)) {
        wxMessageBox("A layer with that name already exists.", "Rename layer", wxOK | wxICON_WARNING, this);
        return;
    }
    notice_.clear();
    LayerChanged();
}

void MainFrame::OnLayerDelete() {
    const std::size_t index = state_.ActiveLayer();
    const auto& layer = state_.GetDocument().layers[index];
    if (state_.GetDocument().layers.size() < 2) {
        wxMessageBox("A drawing must keep at least one layer.", "Delete layer", wxOK | wxICON_WARNING, this);
        return;
    }
    if (!layer.elements.empty() &&
        wxMessageBox(wxString::Format("Delete layer \"%s\" and its %zu element(s)? This can be undone.",
            layer.name, layer.elements.size()), "Delete layer", wxYES_NO | wxNO_DEFAULT | wxICON_QUESTION, this) != wxYES)
        return;
    state_.RemoveLayer(index);
    notice_.clear();
    LayerChanged();
}

void MainFrame::OnLayerMove(bool up) {
    const std::size_t index = state_.ActiveLayer();
    const std::size_t count = state_.GetDocument().layers.size();
    // Up means towards the top of the list, which is the end of the drawing order.
    if (up ? index + 1 >= count : index == 0) return;
    state_.MoveLayer(index, up ? index + 1 : index - 1);
    notice_.clear();
    LayerChanged();
}

void MainFrame::SetMode(Mode mode) {
    if (mode_ != mode) {
        canvas_->StopSelectionDrag();
        canvas_->StopPan();
        state_.Cancel();
        notice_.clear();
        mode_ = mode;
    }
    palette_->ToggleTool(ID_ViewMode, mode_ == Mode::View);
    palette_->ToggleTool(ID_Line, mode_ == Mode::Line);
    palette_->ToggleTool(ID_Polyline, mode_ == Mode::Polyline);
    palette_->ToggleTool(ID_Polygon, mode_ == Mode::Polygon);
    palette_->ToggleTool(ID_Box, mode_ == Mode::Box);
    palette_->ToggleTool(ID_Circle, mode_ == Mode::Circle);
    palette_->ToggleTool(ID_CentreArc, mode_ == Mode::CentreArc);
    palette_->ToggleTool(ID_Quadrant, mode_ == Mode::Quadrant);
    palette_->ToggleTool(ID_ThreePointArc, mode_ == Mode::ThreePointArc);
    palette_->ToggleTool(ID_Text, mode_ == Mode::Text);
    editPalette_->ToggleTool(ID_Move, mode_ == Mode::Move);
    editPalette_->ToggleTool(ID_Copy, mode_ == Mode::Copy);
    editPalette_->ToggleTool(ID_Rotate, mode_ == Mode::Rotate);
    editPalette_->ToggleTool(ID_Scale, mode_ == Mode::Scale);
    editPalette_->ToggleTool(ID_Stretch, mode_ == Mode::Stretch);
    editPalette_->ToggleTool(ID_Break, mode_ == Mode::Break);
    editPalette_->ToggleTool(ID_Mirror, mode_ == Mode::Mirror);
    editPalette_->ToggleTool(ID_Group, mode_ == Mode::Group);
    editPalette_->ToggleTool(ID_Ungroup, mode_ == Mode::Ungroup);
    editPalette_->ToggleTool(ID_Delete, mode_ == Mode::Delete);
    editPalette_->ToggleTool(ID_Properties, mode_ == Mode::Properties);
    canvas_->SetCursor(wxCursor(IsViewMode() ? wxCURSOR_HAND : wxCURSOR_CROSS));
    canvas_->SetFocus();
    canvas_->UpdateScrollbars();
    canvas_->RefreshCandidate();
}

void MainFrame::ChooseTextFont() {
    wxFontData data;
    data.SetInitialFont(textFont_);
    data.EnableEffects(false);
    wxFontDialog dialog(this, data);
    if (dialog.ShowModal() == wxID_OK) textFont_ = dialog.GetFontData().GetChosenFont();
    canvas_->SetFocus();
}

void MainFrame::ChooseJumpArea() {
    wxDialog dialog(this, wxID_ANY, "Jump area");
    auto* layout = new wxBoxSizer(wxVERTICAL);
    layout->Add(new wxStaticText(&dialog, wxID_ANY, "Square width on paper (mm):"), 0, wxALL, 10);
    auto* input = new wxTextCtrl(&dialog, wxID_ANY, wxString::Format("%.17g", jumpArea_));
    input->SetName("jump-area");
    layout->Add(input, 0, wxEXPAND | wxLEFT | wxRIGHT, 10);
    layout->Add(dialog.CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 10);
    dialog.SetSizerAndFit(layout);
    dialog.Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        double value;
        if (!input->GetValue().ToDouble(&value) || !vector2::ValidJumpAreaWidth(value)) {
            wxMessageBox("Enter a positive finite width for the jump area.", "Invalid jump area", wxOK | wxICON_WARNING, &dialog);
            input->SetFocus();
            return;
        }
        auto* config = wxConfigBase::Get();
        if (!config || !config->Write("JumpArea", value) || !config->Flush()) {
            wxMessageBox("Could not save the jump area preference. It may not be retained after this session.",
                         "Jump area", wxOK | wxICON_WARNING, &dialog);
        }
        jumpArea_ = value;
        dialog.EndModal(wxID_OK);
    }, wxID_OK);
    dialog.ShowModal();
    canvas_->SetFocus();
}

void MainFrame::UpdateInformation() {
    const bool textEntryActive = IsTextMode() && state_.PendingText().has_value();
    if (textEntryActive != textEntryActive_) {
        const std::pair<int, const char*> labels[] = {
            {ID_Line, "&Line\tL"}, {ID_Polyline, "&Polyline\tP"}, {ID_Polygon, "P&olygon\tShift+P"},
            {ID_Box, "&Box\tB"}, {ID_Circle, "&Circle\tC"}, {ID_Quadrant, "&Quadrant\tQ"},
            {ID_Text, "&Text\tT"}, {ID_Move, "&Move\tM"}, {ID_Copy, "&Copy\tShift+C"}, {ID_Rotate, "&Rotate\tR"},
            {ID_Scale, "&Scale\tS"}, {ID_Stretch, "S&tretch\tShift+S"}, {ID_Break, "Brea&k\tShift+B"},
            {ID_Mirror, "Mi&rror\tShift+M"}, {ID_Group, "&Group\tG"},
            {ID_Ungroup, "&Ungroup\tShift+G"}, {ID_Delete, "&Delete\tD"},
            {ID_Properties, "&Properties\tCtrl+I"}, {ID_ViewMode, "&View mode\tV"}};
        for (const auto& entry : labels) {
            wxString label(entry.second);
            if (textEntryActive) label = label.BeforeFirst('\t');
            GetMenuBar()->FindItem(entry.first)->SetItemLabel(label);
        }
        textEntryActive_ = textEntryActive;
    }
    instruction_->SetLabel(!notice_.empty() ? notice_ : IsViewMode()
        ? "View: click to set the last point; drag to pan. Ctrl+wheel zooms."
        : IsPropertiesMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::From
                ? "Properties: click to inspect the selection. Esc cancels."
                : "Properties: click objects; double-click to finish, or use a box. Esc cancels.")
        : IsDeleteMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::From
                ? "Delete: click to delete the selected objects. Esc cancels."
                : "Delete: click objects; double-click to finish, or use a box. Esc cancels.")
        : IsGroupMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::From
                ? "Group: click to create the group. Esc cancels."
                : "Group: click objects; double-click an object or empty space to finish, or use a box. Esc cancels.")
        : IsSymbolMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::From
                ? "Create symbol: choose the hotspot. Esc cancels."
                : "Create symbol: select objects; double-click to finish, or use a box. Esc cancels.")
        : IsUngroupMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::From
                ? "Ungroup: click to release the selected groups. Esc cancels."
                : "Ungroup: click groups; double-click an object or empty space to finish, or use a box. Esc cancels.")
        : IsBreakMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::From
                ? "Break: choose the first point on the cutting line. Esc cancels."
                : state_.GetMoveStage() == vector2::MoveStage::To
                    ? "Break: choose the second point on the cutting line. Esc cancels."
                    : "Break: select elements; double-click to finish, or use a box. Groups and text are excluded.")
        : IsStretchMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::From
                ? "Stretch: choose the from point. Esc cancels."
                : state_.GetMoveStage() == vector2::MoveStage::To
                    ? "Stretch: choose the to point. Esc cancels."
                    : "Stretch: click points; double-click to finish, or use a box. Esc cancels.")
        : IsScaleMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::From
                ? "Scale: choose the centre point. Esc cancels."
                : state_.GetMoveStage() == vector2::MoveStage::To
                    ? (state_.ScaleBase() ? "Scale: choose the scale point. Esc cancels."
                                          : "Scale: choose the base point. Esc cancels.")
                    : "Scale: select objects; double-click to finish, or use a box. Esc cancels.")
        : IsMirrorMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::From
                ? "Mirror: choose the first point on the mirror line. Esc cancels."
                : state_.GetMoveStage() == vector2::MoveStage::To
                    ? "Mirror: choose the second point on the mirror line. Esc cancels."
                    : "Mirror: select objects; double-click to finish, or use a box. Esc cancels.")
        : IsRotateMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::From
                ? "Rotate: choose the rotation point. Esc cancels."
                : state_.GetMoveStage() == vector2::MoveStage::To
                    ? "Rotate: choose the angle; east is zero. Esc cancels."
                    : "Rotate: select objects; double-click to finish, or use a box. Esc cancels.")
        : IsCopyMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::BoxFirst
                ? "Copy: click objects; double-click to finish, or use a box."
                : state_.GetMoveStage() == vector2::MoveStage::BoxSecond
                    ? "Copy: choose the second box corner, or double-click to finish selection."
                    : state_.GetMoveStage() == vector2::MoveStage::From
                        ? "Copy: choose the 'from' point. Esc cancels."
                        : "Copy: choose the 'to' point to finish. Esc cancels.")
        : IsMoveMode()
            ? (state_.GetMoveStage() == vector2::MoveStage::BoxFirst
                ? "Move: click objects; double-click an object or empty space to finish, or use a box."
                : state_.GetMoveStage() == vector2::MoveStage::BoxSecond
                    ? "Move: choose the second box corner, or double-click to finish selection."
                    : state_.GetMoveStage() == vector2::MoveStage::From
                        ? "Move: choose the 'from' point. Esc cancels."
                        : "Move: choose the 'to' point to finish. Esc cancels.")
        : IsTextMode()
            ? (state_.PendingText() ? "Text: type, then press Enter to finish. Backspace deletes; Esc cancels."
                                    : "Text: choose the start of the baseline. Use Draw > Text font to change the font.")
        : IsPolygonMode()
            ? (state_.PendingPolyline().empty()
                ? "Polygon: choose the start point."
                : "Polygon: click for points; double-click to close. Esc cancels.")
        : IsPolylineMode()
            ? (state_.PendingPolyline().empty()
                ? "Polyline: choose the start point."
                : "Polyline: click for points; double-click to finish. Esc cancels.")
        : IsBoxMode()
            ? (state_.PendingPoint() ? "Box: choose the opposite corner. Esc cancels."
                                     : "Box: choose the first corner.")
        : IsCircleMode()
            ? (state_.PendingPoint() ? "Circle: choose a point on the circumference. Esc cancels."
                                     : "Circle: choose the centre.")
        : IsQuadrantMode()
            ? (state_.PendingPoint() ? "Quadrant: choose the start point and radius. Esc cancels."
                                     : "Quadrant: choose the centre.")
        : IsCentreArcMode()
            ? (!state_.PendingPoint() ? "Arc: choose the centre." : !state_.PendingArcSecond()
                ? "Arc: choose the start angle and radius. Esc cancels."
                : "Arc: choose the end angle. Esc cancels.")
        : IsThreePointArcMode()
            ? (!state_.PendingPoint() ? "Arc (3 point): choose the beginning." : !state_.PendingArcSecond()
                ? "Arc (3 point): choose the end. Esc cancels."
                : "Arc (3 point): choose a middle point on the arc. Esc cancels.")
            : state_.PendingPoint()
                ? "Line: choose the endpoint. Esc cancels the line."
                : "Line: choose the start point. Wheel scrolls; Ctrl+wheel zooms.");
    const auto coordinates = vector2::FormatCoordinates(canvas_->Candidate(), state_.LastPoint());
    currentX_->SetLabel("X: " + coordinates.currentX);
    currentY_->SetLabel("Y: " + coordinates.currentY);
    relativeX_->SetLabel("X: " + coordinates.relativeX);
    relativeY_->SetLabel("Y: " + coordinates.relativeY);
    lastCoordinates_->SetLabel("Last (absolute X, Y): " + coordinates.last);
    polarCoordinates_->SetLabel("Polar (distance, angle): " + coordinates.polar);
    currentX_->SetToolTip("Current X: " + coordinates.currentX + " mm");
    currentY_->SetToolTip("Current Y: " + coordinates.currentY + " mm");
    relativeX_->SetToolTip("Relative X: " + coordinates.relativeX + " mm");
    relativeY_->SetToolTip("Relative Y: " + coordinates.relativeY + " mm");
    lastCoordinates_->SetToolTip(lastCoordinates_->GetLabel());
    polarCoordinates_->SetToolTip(polarCoordinates_->GetLabel());
    const auto& activeLayer = state_.GetDocument().layers[state_.DrawingLayer()];
    details_->SetLabel(wxString::Format("Layer: %s%s    Snap: %s (5 mm)    Zoom: %.1f px/mm",
        activeLayer.name, activeLayer.visible ? "" : " (hidden)",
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
    notice_.clear();
    RefreshLayerList();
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
    notice_.clear();
    RefreshLayerList();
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
void MainFrame::OnUndo(wxCommandEvent&) {
    const bool hidden = state_.Undo();
    notice_ = hidden ? "Undo changed a hidden layer." : wxString();
    LayerChanged();
}
void MainFrame::OnRedo(wxCommandEvent&) {
    const bool hidden = state_.Redo();
    notice_ = hidden ? "Redo changed a hidden layer." : wxString();
    LayerChanged();
}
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
    Bind(wxEVT_RIGHT_UP, &DrawingCanvas::OnRightDown, this);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Jump(vector2::JumpKind::Absolute); }, ID_JumpAbsolute);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Jump(vector2::JumpKind::CurrentXY); }, ID_JumpCurrentXY);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Jump(vector2::JumpKind::CurrentPolar); }, ID_JumpCurrentPolar);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Jump(vector2::JumpKind::LastXY); }, ID_JumpLastXY);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { Jump(vector2::JumpKind::LastPolar); }, ID_JumpLastPolar);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { JumpNearest(vector2::NearestKind::Endpoint); }, ID_JumpNearestEndpoint);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { JumpNearest(vector2::NearestKind::Midpoint); }, ID_JumpNearestMidpoint);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { JumpNearest(vector2::NearestKind::Intersection); }, ID_JumpNearestIntersection);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { JumpNearest(vector2::NearestKind::Centre); }, ID_JumpNearestCentre);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { JumpNearest(vector2::NearestKind::Quadrant); }, ID_JumpNearestQuadrant);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { JumpNearest(vector2::NearestKind::Perpendicular); }, ID_JumpNearestPerpendicular);
    Bind(wxEVT_MENU, [this](wxCommandEvent&) { JumpNearest(vector2::NearestKind::Tangent); }, ID_JumpNearestTangent);
    Bind(wxEVT_MIDDLE_DOWN, &DrawingCanvas::OnMiddleDown, this);
    Bind(wxEVT_MIDDLE_UP, &DrawingCanvas::OnMiddleUp, this);
    Bind(wxEVT_MOTION, &DrawingCanvas::OnMotion, this);
    Bind(wxEVT_LEAVE_WINDOW, &DrawingCanvas::OnLeave, this);
    Bind(wxEVT_MOUSEWHEEL, &DrawingCanvas::OnWheel, this);
    Bind(wxEVT_KEY_DOWN, &DrawingCanvas::OnKeyDown, this);
    Bind(wxEVT_CHAR, &DrawingCanvas::OnChar, this);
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
    for (const auto& layer : frame_->State().GetDocument().layers) {
        if (!layer.visible) continue;
        for (const auto& element : layer.elements) vector2::ForEachPoint(element, consider);
    }
    for (const auto& p : frame_->State().PendingPolyline()) consider(p);
    if (endpoint) return *endpoint;
    return {std::round(point.x / vector2::GridSpacing) * vector2::GridSpacing,
            std::round(point.y / vector2::GridSpacing) * vector2::GridSpacing};
}

void DrawingCanvas::UpdateCandidate(wxPoint position) {
    if (!jumpLocked_ && !contextOpen_) candidate_ = Snap(ToDrawing(position));
    frame_->UpdateInformation();
    Refresh(false);
}

void DrawingCanvas::RefreshCandidate() {
    wxPoint position = ScreenToClient(wxGetMousePosition());
    if (!jumpLocked_ && !contextOpen_) {
        if (GetClientRect().Contains(position)) candidate_ = Snap(ToDrawing(position));
        else candidate_.reset();
    }
    frame_->UpdateInformation();
    Refresh(false);
}

std::unique_ptr<wxMenu> vector2::CreateJumpMenu(bool hasCurrent, bool hasLast) {
    auto menu = std::make_unique<wxMenu>();
    auto* jump = new wxMenu;
    jump->Append(ID_JumpAbsolute, "Absolute X, Y...");
    jump->AppendSeparator();
    jump->Append(ID_JumpCurrentXY, "Relative to current: X, Y...");
    jump->Append(ID_JumpCurrentPolar, "Relative to current: polar...");
    jump->AppendSeparator();
    jump->Append(ID_JumpLastXY, "Relative to last: X, Y...");
    jump->Append(ID_JumpLastPolar, "Relative to last: polar...");
    jump->Enable(ID_JumpCurrentXY, hasCurrent);
    jump->Enable(ID_JumpCurrentPolar, hasCurrent);
    jump->Enable(ID_JumpLastXY, hasLast);
    jump->Enable(ID_JumpLastPolar, hasLast);
    menu->AppendSubMenu(jump, "Jump to");
    auto* nearest = new wxMenu;
    nearest->Append(ID_JumpNearestEndpoint, "End point");
    nearest->Append(ID_JumpNearestMidpoint, "Mid point");
    nearest->Append(ID_JumpNearestIntersection, "Intersect");
    nearest->Append(ID_JumpNearestCentre, "Centre");
    nearest->Append(ID_JumpNearestQuadrant, "Quadrant");
    nearest->Append(ID_JumpNearestPerpendicular, "Perpendicular to last");
    nearest->Append(ID_JumpNearestTangent, "Tangent from last");
    nearest->Enable(ID_JumpNearestEndpoint, hasCurrent);
    nearest->Enable(ID_JumpNearestMidpoint, hasCurrent);
    nearest->Enable(ID_JumpNearestIntersection, hasCurrent);
    nearest->Enable(ID_JumpNearestCentre, hasCurrent);
    nearest->Enable(ID_JumpNearestQuadrant, hasCurrent);
    nearest->Enable(ID_JumpNearestPerpendicular, hasCurrent && hasLast);
    nearest->Enable(ID_JumpNearestTangent, hasCurrent && hasLast);
    menu->AppendSubMenu(nearest, "Jump nearest");
    return menu;
}

void DrawingCanvas::OnRightDown(wxMouseEvent& event) {
    if (panning_ || selectionPress_) return;
    SetFocus();
    if (!jumpLocked_) UpdateCandidate(event.GetPosition());
    auto menu = vector2::CreateJumpMenu(candidate_.has_value(), frame_->State().LastPoint().has_value());
    contextOpen_ = true;
    PopupMenu(menu.get(), event.GetPosition());
    contextOpen_ = false;
}

void DrawingCanvas::Jump(vector2::JumpKind kind) {
    using vector2::JumpKind;
    const bool absolute = kind == JumpKind::Absolute;
    const bool polar = kind == JumpKind::CurrentPolar || kind == JumpKind::LastPolar;
    const bool fromLast = kind == JumpKind::LastXY || kind == JumpKind::LastPolar;
    const auto origin = fromLast ? frame_->State().LastPoint() : candidate_;
    if (!absolute && !origin) {
        frame_->SetNotice(fromLast ? "No last point is available for this jump." : "No current point is available for this jump.");
        return;
    }
    wxDialog dialog(this, wxID_ANY, absolute ? "Jump to absolute" : fromLast ? "Jump relative to last" : "Jump relative to current");
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* fields = new wxFlexGridSizer(2, 2, 5, 8);
    fields->AddGrowableCol(1, 1);
    fields->Add(new wxStaticText(&dialog, wxID_ANY, polar ? "Distance (mm):" : "X (mm):"), 0, wxALIGN_CENTER_VERTICAL);
    auto* first = new wxTextCtrl(&dialog, wxID_ANY, absolute && candidate_ ? wxString::Format("%.17g", candidate_->x) : "0");
    first->SetName("jump-first");
    fields->Add(first, 1, wxEXPAND);
    fields->Add(new wxStaticText(&dialog, wxID_ANY, polar ? "Angle (degrees clockwise):" : "Y (mm):"), 0, wxALIGN_CENTER_VERTICAL);
    auto* second = new wxTextCtrl(&dialog, wxID_ANY, absolute && candidate_ ? wxString::Format("%.17g", candidate_->y) : "0");
    second->SetName("jump-second");
    fields->Add(second, 1, wxEXPAND);
    layout->Add(fields, 0, wxEXPAND | wxALL, 10);
    layout->Add(dialog.CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 10);
    dialog.SetSizerAndFit(layout);
    first->SetFocus();
    std::optional<vector2::Point> target;
    dialog.Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        double a, b;
        if (!first->GetValue().ToDouble(&a) || !second->GetValue().ToDouble(&b) ||
            !std::isfinite(a) || !std::isfinite(b) || (polar && a < 0)) {
            wxMessageBox("Enter finite numbers; polar distance must not be negative.", "Invalid jump", wxOK | wxICON_WARNING, &dialog);
            return;
        }
        const auto point = vector2::CalculateJump(kind, a, b, candidate_, frame_->State().LastPoint());
        if (!point) {
            wxMessageBox("The resulting point is outside the supported coordinate range.", "Invalid jump", wxOK | wxICON_WARNING, &dialog);
            return;
        }
        const auto size = GetClientSize();
        const double px = point->x * pixelsPerUnit_, py = point->y * pixelsPerUnit_;
        if (!std::isfinite(px) || !std::isfinite(py) ||
            !std::isfinite(size.x / 2.0 - px) || !std::isfinite(size.y / 2.0 - py) ||
            std::abs((size.x / 2.0 - px) + px - size.x / 2.0) > 1 ||
            std::abs((size.y / 2.0 - py) + py - size.y / 2.0) > 1) {
            wxMessageBox("The resulting point is outside the supported coordinate range.", "Invalid jump", wxOK | wxICON_WARNING, &dialog);
            return;
        }
        target = *point;
        dialog.EndModal(wxID_OK);
    }, wxID_OK);
    if (dialog.ShowModal() != wxID_OK || !target) return;
    SetJumpPoint(*target);
}

void DrawingCanvas::JumpNearest(vector2::NearestKind kind) {
    if (!candidate_) {
        frame_->SetNotice("No current point is available for this jump.");
        return;
    }
    const auto last = frame_->State().LastPoint();
    if ((kind == vector2::NearestKind::Perpendicular || kind == vector2::NearestKind::Tangent) && !last) {
        frame_->SetNotice("No last point is available for this jump.");
        return;
    }
    const auto& document = frame_->State().GetDocument();
    const double width = frame_->JumpArea() * document.drawingScale;
    if (!vector2::ValidJumpAreaWidth(width)) {
        frame_->SetNotice("The jump area is outside the supported range at this drawing scale.");
        return;
    }
    const auto target = vector2::NearestPoint(document, *candidate_, width, kind, last);
    if (!target) {
        frame_->SetNotice(kind == vector2::NearestKind::Endpoint ? "No endpoint found in the jump area."
            : kind == vector2::NearestKind::Midpoint ? "No midpoint found in the jump area."
            : kind == vector2::NearestKind::Intersection ? "No intersection found in the jump area."
            : kind == vector2::NearestKind::Centre ? "No centre found in the jump area."
            : kind == vector2::NearestKind::Quadrant ? "No quadrant point found in the jump area."
            : kind == vector2::NearestKind::Perpendicular ? "No perpendicular point found in the jump area."
            : "No tangent point found in the jump area.");
        return;
    }
    SetJumpPoint(*target);
}

void DrawingCanvas::SetJumpPoint(vector2::Point target) {
    const wxSize size = GetClientSize();
    const double px = target.x * pixelsPerUnit_, py = target.y * pixelsPerUnit_;
    if (!std::isfinite(px) || !std::isfinite(py) ||
        std::abs((size.x / 2.0 - px) + px - size.x / 2.0) > 1 ||
        std::abs((size.y / 2.0 - py) + py - size.y / 2.0) > 1) {
        frame_->SetNotice("The jump point is outside the supported view range.");
        return;
    }
    candidate_ = target;
    jumpLocked_ = true;
    const double x = offsetX_ + px, y = offsetY_ + py;
    if (!std::isfinite(x) || !std::isfinite(y) || x < 0 || y < 0 || x >= size.x || y >= size.y) {
        offsetX_ = size.x / 2.0 - target.x * pixelsPerUnit_;
        offsetY_ = size.y / 2.0 - target.y * pixelsPerUnit_;
        UpdateScrollbars();
    }
    frame_->SetNotice("Jump set. Click to confirm, or press Escape to return to the mouse.");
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
    UpdateScrollbars();
    RefreshCandidate();
}

void DrawingCanvas::Zoom(double factor, wxPoint anchor) {
    auto point = ToDrawing(anchor);
    pixelsPerUnit_ = std::clamp(pixelsPerUnit_ * factor, MinZoom, MaxZoom);
    offsetX_ = anchor.x - point.x * pixelsPerUnit_;
    offsetY_ = anchor.y - point.y * pixelsPerUnit_;
    UpdateScrollbars();
    RefreshCandidate();
}
void DrawingCanvas::ZoomAtCentre(double factor) {
    wxSize size = GetClientSize();
    Zoom(factor, wxPoint(size.x / 2, size.y / 2));
}
void DrawingCanvas::StopSelectionDrag() {
    selectionBeforeBoxClick_.reset();
    if (!selectionPress_) return;
    selectionPress_ = false;
    selectionDragged_ = false;
    if (HasCapture()) ReleaseMouse();
}

void DrawingCanvas::StopPan() {
    if (!panning_) return;
    panning_ = false;
    panDragged_ = false;
    if (HasCapture()) ReleaseMouse();
    SetCursor(wxCursor(frame_->IsViewMode() ? wxCURSOR_HAND : wxCURSOR_CROSS));
}

void DrawingCanvas::ResetInteraction() {
    StopSelectionDrag();
    StopPan();
    jumpLocked_ = false;
    candidate_.reset();
    frame_->State().Cancel();
    Refresh(false);
}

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
    for (const auto& layer : document.layers) {
        if (!layer.visible) continue;
        for (const auto& element : layer.elements) vector2::ForEachExtentPoint(element, include);
    }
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
    vector2::DrawDocumentElements(*gc, frame_->State(), frame_->IsMoveMode() || frame_->IsCopyMode(),
                                  frame_->IsGroupMode() || frame_->IsSymbolMode() || frame_->IsUngroupMode() || frame_->IsDeleteMode() || frame_->IsPropertiesMode() || frame_->IsRotateMode() || frame_->IsMirrorMode() || frame_->IsScaleMode() || frame_->IsStretchMode() || frame_->IsBreakMode(), candidate_,
                                  offsetX_, offsetY_, pixelsPerUnit_, frame_->IsRotateMode(), frame_->IsMirrorMode(), frame_->IsScaleMode(), frame_->IsStretchMode());
    if ((frame_->IsRotateMode() || frame_->IsMirrorMode() || frame_->IsScaleMode() || frame_->IsBreakMode()) && frame_->State().MoveFrom() && candidate_)
        vector2::DrawRotationGuide(*gc, *frame_->State().MoveFrom(), *candidate_, offsetX_, offsetY_, pixelsPerUnit_);
    if (frame_->IsSelectionMode())
        vector2::DrawSelectionBox(*gc, frame_->State(), candidate_, offsetX_, offsetY_, pixelsPerUnit_, frame_->IsStretchMode());
    const auto& pending = frame_->State().PendingPolyline();
    if (!pending.empty()) {
        gc->SetPen(wxPen(wxColour(40, 100, 210), 1, wxPENSTYLE_SHORT_DASH));
        vector2::DrawPolylinePreview(*gc, pending, candidate_, frame_->IsPolygonMode(), offsetX_, offsetY_, pixelsPerUnit_);
    }
    if (frame_->State().PendingText()) {
        const auto& text = *frame_->State().PendingText();
        DrawTextElement(*gc, text, wxColour(40, 100, 210), offsetX_, offsetY_, pixelsPerUnit_);
        gc->SetPen(wxPen(wxColour(40, 100, 210), 1));
        gc->StrokeLine(x(text.position.x + (text.content.empty() ? 0 : text.width)), y(vector2::TextTop(text)),
                       x(text.position.x + (text.content.empty() ? 0 : text.width)), y(vector2::TextBottom(text)));
    }
    if (!frame_->IsTextMode() && frame_->State().PendingPoint() && candidate_) {
        const auto& start = *frame_->State().PendingPoint();
        gc->SetPen(wxPen(wxColour(40, 100, 210), 1, wxPENSTYLE_SHORT_DASH));
        if (frame_->IsBoxMode()) {
            vector2::DrawPolylinePreview(*gc, vector2::BoxPolygon(start, *candidate_).points, {}, true,
                                         offsetX_, offsetY_, pixelsPerUnit_);
        } else if (frame_->IsCircleMode()) {
            vector2::DrawCirclePreview(*gc, start, *candidate_, offsetX_, offsetY_, pixelsPerUnit_);
        } else if (frame_->IsQuadrantMode()) {
            vector2::DrawQuadrantPreview(*gc, start, *candidate_, offsetX_, offsetY_, pixelsPerUnit_);
        } else if ((frame_->IsCentreArcMode() || frame_->IsThreePointArcMode()) && frame_->State().PendingArcSecond()) {
            const auto second = *frame_->State().PendingArcSecond();
            if (frame_->IsCentreArcMode()) {
                const auto geometry = vector2::Geometry(vector2::CentreArc{start, second, *candidate_});
                if (geometry) StrokeArc(*gc, *geometry, offsetX_, offsetY_, pixelsPerUnit_);
            } else {
                vector2::DrawThreePointArc(*gc, {start, second, *candidate_}, offsetX_, offsetY_, pixelsPerUnit_);
            }
        } else {
            gc->StrokeLine(x(start.x), y(start.y), x(candidate_->x), y(candidate_->y));
        }
    }
    if (frame_->State().LastPoint()) {
        const auto& point = *frame_->State().LastPoint();
        double px = x(point.x), py = y(point.y);
        gc->SetPen(wxPen(wxColour(210, 45, 45), 1));
        gc->StrokeLine(px - 8, py, px + 8, py);
        gc->StrokeLine(px, py - 8, px, py + 8);
    }
    if (!panning_ && candidate_) {
        vector2::DrawDrawingCursor(*gc, x(candidate_->x), y(candidate_->y), FromDIP(6));
    }
}

void DrawingCanvas::StartPan(wxPoint position, bool leftButton) {
    if (panning_ || selectionPress_) return;
    SetFocus();
    panning_ = true;
    panWithLeft_ = leftButton;
    panDragged_ = false;
    panStart_ = position;
    lastMouse_ = position;
    if (!HasCapture()) CaptureMouse();
    SetCursor(wxCursor(wxCURSOR_HAND));
}
void DrawingCanvas::EndPan(wxPoint position) {
    panning_ = false;
    if (HasCapture()) ReleaseMouse();
    SetCursor(wxCursor(frame_->IsViewMode() ? wxCURSOR_HAND : wxCURSOR_CROSS));
    UpdateScrollbars();
    if (GetClientRect().Contains(position) || jumpLocked_) {
        UpdateCandidate(position);
    } else {
        candidate_.reset();
        frame_->UpdateInformation();
        Refresh(false);
    }
}
void DrawingCanvas::CompleteGrouping() {
    const auto result = frame_->IsGroupMode() ? frame_->State().GroupSelection() : frame_->State().UngroupSelection();
    switch (result) {
    case vector2::GroupResult::Done: frame_->SetNotice("Selection updated. Select more objects or switch tools."); break;
    case vector2::GroupResult::NotEnoughElements: frame_->SetNotice("Select at least two objects to group."); break;
    case vector2::GroupResult::NoGroups: frame_->SetNotice("The selection contains no groups."); break;
    case vector2::GroupResult::HiddenTarget: frame_->SetNotice("Show the active layer, then click to create the group."); break;
    case vector2::GroupResult::TooDeep: frame_->SetNotice("Grouping would exceed the maximum group depth."); break;
    case vector2::GroupResult::ContainsSymbol: frame_->SetNotice("Symbol definitions cannot be placed inside groups or other symbols."); break;
    case vector2::GroupResult::InvalidSymbol: frame_->SetNotice("Invalid symbol metadata."); break;
    case vector2::GroupResult::DuplicateReference: frame_->SetNotice("Symbol reference is already in use."); break;
    }
    if (result != vector2::GroupResult::Done && result != vector2::GroupResult::HiddenTarget)
        frame_->State().Cancel();
}

double DrawingCanvas::TouchTolerance() const {
    const double strokeWidth = std::max(1.0, 0.25 * frame_->State().GetDocument().drawingScale * pixelsPerUnit_);
    // Allow for rounding when converting screen coordinates to drawing units.
    return (std::max(static_cast<double>(FromDIP(6)), strokeWidth / 2) + 1e-7) / pixelsPerUnit_;
}

bool DrawingCanvas::SelectTouch(wxPoint position) {
    return frame_->State().SelectTouch(ToDrawing(position), TouchTolerance(), frame_->IsStretchMode(), frame_->IsBreakMode());
}

void DrawingCanvas::HandleSelectionResult(vector2::MoveResult result) {
    if (result == vector2::MoveResult::Rejected) {
        wxBell();
    } else if (result == vector2::MoveResult::EmptySelection) {
        frame_->SetNotice("Nothing selected. Click objects or choose another selection box.");
    }
}

void DrawingCanvas::OnLeftDown(wxMouseEvent& event) {
    if (frame_->IsViewMode()) {
        StartPan(event.GetPosition(), true);
        return;
    }
    if (panning_ || selectionPress_) return;
    selectionBeforeBoxClick_.reset();
    SetFocus();
    const bool jumped = jumpLocked_;
    UpdateCandidate(event.GetPosition());
    jumpLocked_ = false;
    frame_->SetNotice({});
    if (frame_->IsSelectionMode()) {
        if ((frame_->IsGroupMode() || frame_->IsSymbolMode() || frame_->IsUngroupMode() || frame_->IsDeleteMode() || frame_->IsPropertiesMode()) &&
            frame_->State().GetMoveStage() == vector2::MoveStage::From) {
            if (frame_->IsSymbolMode()) {
                const vector2::Point hotspot = *candidate_;
                wxDialog dialog(frame_, wxID_ANY, "Create symbol");
                auto* layout = new wxBoxSizer(wxVERTICAL);
                auto* fields = new wxFlexGridSizer(2, 5, 8);
                fields->AddGrowableCol(1, 1);
                fields->Add(new wxStaticText(&dialog, wxID_ANY, "Name:"), 0, wxALIGN_CENTER_VERTICAL);
                auto* name = new wxTextCtrl(&dialog, wxID_ANY);
                name->SetName("symbol-name");
                fields->Add(name, 1, wxEXPAND);
                fields->Add(new wxStaticText(&dialog, wxID_ANY, "Reference:"), 0, wxALIGN_CENTER_VERTICAL);
                auto* ref = new wxTextCtrl(&dialog, wxID_ANY, wxString::Format("%d", frame_->State().NextSymbolReference()));
                ref->SetName("symbol-reference");
                fields->Add(ref, 1, wxEXPAND);
                layout->Add(fields, 0, wxEXPAND | wxALL, 10);
                layout->Add(dialog.CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 10);
                dialog.SetSizerAndFit(layout);
                dialog.Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
                    long number;
                    if (!ref->GetValue().ToLong(&number) || number <= 0 || number > std::numeric_limits<int>::max() ||
                        !vector2::ValidSymbolInfo({name->GetValue(), static_cast<int>(number), hotspot})) {
                        wxMessageBox("Enter a name and a positive reference number.", "Invalid symbol", wxOK | wxICON_WARNING, &dialog);
                        return;
                    }
                    const auto result = frame_->State().GroupSelection(vector2::SymbolInfo{name->GetValue(), static_cast<int>(number), hotspot});
                    if (result != vector2::GroupResult::Done) {
                        const char* message = result == vector2::GroupResult::DuplicateReference ? "That reference is already in use."
                            : result == vector2::GroupResult::ContainsSymbol ? "Symbol definitions cannot be nested."
                            : result == vector2::GroupResult::HiddenTarget ? "Show the active layer first."
                            : result == vector2::GroupResult::TooDeep ? "The selection is nested too deeply."
                            : "Select at least one valid element.";
                        wxMessageBox(message, "Cannot create symbol", wxOK | wxICON_WARNING, &dialog);
                        return;
                    }
                    frame_->State().SetLastPoint(hotspot);
                    dialog.EndModal(wxID_OK);
                }, wxID_OK);
                if (dialog.ShowModal() == wxID_OK) frame_->SetNotice("Symbol created.");
                else frame_->SetNotice("Symbol creation cancelled; selection retained.");
            } else if (frame_->IsPropertiesMode()) {
                auto items = frame_->State().SelectedProperties();
                if (vector2::ShowProperties(frame_, items, MeasureText)) {
                    switch (frame_->State().ApplyProperties(items)) {
                    case vector2::PropertiesResult::Done: frame_->SetNotice("Properties updated."); break;
                    case vector2::PropertiesResult::HiddenLayer: frame_->SetNotice("Properties updated, including objects on a hidden layer."); break;
                    case vector2::PropertiesResult::NoChange: frame_->SetNotice("No properties changed."); break;
                    case vector2::PropertiesResult::Invalid: frame_->SetNotice("Cannot apply invalid properties or duplicate symbol references."); break;
                    case vector2::PropertiesResult::NotReady: frame_->SetNotice("No selection available for properties."); break;
                    }
                } else {
                    frame_->SetNotice("Properties cancelled.");
                }
                frame_->State().Cancel();
            } else if (frame_->IsDeleteMode()) {
                switch (frame_->State().DeleteSelection()) {
                case vector2::DeleteResult::Done:
                    frame_->SetNotice("Selection deleted. Select more objects or switch tools."); break;
                case vector2::DeleteResult::HiddenLayer:
                    frame_->SetNotice("Selection deleted, including objects on a hidden layer."); break;
                case vector2::DeleteResult::EmptySelection:
                    frame_->SetNotice("Nothing selected to delete."); break;
                }
            } else {
                CompleteGrouping();
            }
            UpdateScrollbars();
            frame_->UpdateInformation();
            Refresh(false);
            return;
        }
        const auto stage = frame_->State().GetMoveStage();
        if (frame_->IsBreakMode() && stage == vector2::MoveStage::To) {
            switch (frame_->State().BreakTo(*candidate_)) {
            case vector2::BreakResult::Done: break;
            case vector2::BreakResult::HiddenLayer: frame_->SetNotice("Broken elements, including elements on a hidden layer."); break;
            case vector2::BreakResult::NoIntersection: frame_->SetNotice("Nothing found to break."); break;
            case vector2::BreakResult::InvalidLine: frame_->SetNotice("Choose two distinct points for the cutting line."); break;
            case vector2::BreakResult::InvalidGeometry: frame_->SetNotice("Cannot break the selection with this line: invalid resulting geometry."); break;
            case vector2::BreakResult::NotReady: frame_->SetNotice("No elements selected to break."); break;
            }
            UpdateScrollbars();
            frame_->UpdateInformation();
            Refresh(false);
            return;
        }
        if (frame_->IsStretchMode() && stage == vector2::MoveStage::To) {
            switch (frame_->State().StretchTo(*candidate_)) {
            case vector2::RotateResult::Done: break;
            case vector2::RotateResult::HiddenLayer: frame_->SetNotice("Stretched points, including points on a hidden layer."); break;
            case vector2::RotateResult::NoChange: frame_->SetNotice("Choose a different to point."); break;
            case vector2::RotateResult::InvalidGeometry: frame_->SetNotice("Cannot stretch to that point: the resulting geometry is invalid."); break;
            case vector2::RotateResult::NotReady: frame_->SetNotice("No points selected to stretch."); break;
            }
            UpdateScrollbars();
            frame_->UpdateInformation();
            Refresh(false);
            return;
        }
        if (frame_->IsScaleMode() && stage == vector2::MoveStage::To) {
            if (!frame_->State().ScaleBase()) {
                if (!frame_->State().SetScaleBase(*candidate_))
                    frame_->SetNotice("Choose a base point distinct from the centre.");
            } else {
                switch (frame_->State().ScaleTo(*candidate_)) {
                case vector2::RotateResult::Done: break;
                case vector2::RotateResult::NoChange: frame_->SetNotice("Scale factor is one: no objects changed."); break;
                case vector2::RotateResult::HiddenLayer: frame_->SetNotice("Scaled selection, including objects on a hidden layer."); break;
                case vector2::RotateResult::InvalidGeometry: frame_->SetNotice("Choose a scale point that produces valid geometry."); break;
                case vector2::RotateResult::NotReady: frame_->SetNotice("Nothing selected to scale."); break;
                }
            }
            UpdateScrollbars();
            frame_->UpdateInformation();
            Refresh(false);
            return;
        }
        if (frame_->IsMirrorMode() && stage == vector2::MoveStage::To) {
            switch (frame_->State().MirrorTo(*candidate_)) {
            case vector2::CopyResult::Done: break;
            case vector2::CopyResult::HiddenLayer:
                frame_->SetNotice("Mirrored selection, including objects on a hidden layer."); break;
            case vector2::CopyResult::InvalidGeometry:
                frame_->SetNotice("Choose a distinct mirror-line point that produces valid geometry."); break;
            case vector2::CopyResult::NotReady:
                frame_->SetNotice("Nothing selected to mirror."); break;
            }
            UpdateScrollbars();
            frame_->UpdateInformation();
            Refresh(false);
            return;
        }
        if (frame_->IsRotateMode() && stage == vector2::MoveStage::To) {
            switch (frame_->State().RotateTo(*candidate_)) {
            case vector2::RotateResult::Done: break;
            case vector2::RotateResult::NoChange: frame_->SetNotice("Zero rotation: no objects changed."); break;
            case vector2::RotateResult::HiddenLayer: frame_->SetNotice("Rotated selection, including objects on a hidden layer."); break;
            case vector2::RotateResult::InvalidGeometry: frame_->SetNotice("Choose a valid angle point that produces valid geometry."); break;
            case vector2::RotateResult::NotReady: frame_->SetNotice("Nothing selected to rotate."); break;
            }
            UpdateScrollbars();
            frame_->UpdateInformation();
            Refresh(false);
            return;
        }
        if (frame_->IsCopyMode() && stage == vector2::MoveStage::To) {
            switch (frame_->State().CopyTo(*candidate_)) {
            case vector2::CopyResult::Done: break;
            case vector2::CopyResult::HiddenLayer:
                frame_->SetNotice("Copied selection, including objects on a hidden layer."); break;
            case vector2::CopyResult::InvalidGeometry:
                frame_->SetNotice("Cannot copy to that point: the resulting geometry is invalid."); break;
            case vector2::CopyResult::NotReady:
                frame_->SetNotice("Nothing selected to copy."); break;
            }
            UpdateScrollbars();
            frame_->UpdateInformation();
            Refresh(false);
            return;
        }
        const bool firstCorner = stage == vector2::MoveStage::BoxFirst;
        // A subsequent double-click must not commit this tentative box corner.
        if (stage == vector2::MoveStage::BoxSecond)
            selectionBeforeBoxClick_ = frame_->State().SaveSelection();
        const auto result = frame_->State().MoveClick(*candidate_, frame_->IsStretchMode(), frame_->IsBreakMode());
        if (firstCorner && result == vector2::MoveResult::Accepted) {
            selectionPressPosition_ = event.GetPosition();
            selectionJumpPoint_ = jumped ? candidate_ : std::nullopt;
            selectionPress_ = true;
            selectionDragged_ = false;
            CaptureMouse();
        }
        HandleSelectionResult(result);
        UpdateScrollbars();
        frame_->UpdateInformation();
        Refresh(false);
        return;
    }
    bool accepted;
    if (frame_->IsTextMode()) {
        if (frame_->State().PendingText()) return;
        pendingHighSurrogate_.reset();
        const wxFont& font = frame_->TextFont();
        vector2::Text text;
        text.position = *candidate_;
        text.family = font.GetFaceName();
        text.size = font.GetFractionalPointSize() * 25.4 / 72 * frame_->State().GetDocument().drawingScale;
        text.bold = font.GetWeight() >= wxFONTWEIGHT_BOLD;
        text.italic = font.GetStyle() != wxFONTSTYLE_NORMAL;
        accepted = MeasureText(text) && frame_->State().BeginText(std::move(text));
    } else if (frame_->IsPolylineMode() || frame_->IsPolygonMode())
        accepted = frame_->State().ConfirmPolylinePoint(*candidate_);
    else if (frame_->IsBoxMode())
        accepted = frame_->State().ConfirmBoxPoint(*candidate_);
    else if (frame_->IsCircleMode())
        accepted = frame_->State().ConfirmCirclePoint(*candidate_);
    else if (frame_->IsQuadrantMode())
        accepted = frame_->State().ConfirmQuadrantPoint(*candidate_);
    else if (frame_->IsCentreArcMode() || frame_->IsThreePointArcMode())
        accepted = frame_->State().ConfirmArcPoint(*candidate_, frame_->IsCentreArcMode());
    else
        accepted = frame_->State().ConfirmPoint(*candidate_);
    if (!accepted) {
        if (frame_->State().DrawingLayerHidden())
            frame_->SetNotice("The layer is hidden. Show it (or pick another layer) to draw.");
        else if (frame_->IsTextMode())
            frame_->SetNotice("Could not start text. Check the selected font and size.");
        else if (frame_->IsBoxMode())
            frame_->SetNotice("Choose a corner with a different horizontal and vertical position.");
        else if (!frame_->IsPolylineMode() && !frame_->IsPolygonMode())
            wxBell();
    }
    UpdateScrollbars();
    frame_->UpdateInformation();
    Refresh(false);
}
void DrawingCanvas::OnLeftDoubleClick(wxMouseEvent& event) {
    if (frame_->IsSelectionMode() && !panning_ && !selectionPress_) {
        auto& state = frame_->State();
        const auto stage = state.GetMoveStage();
        if (selectionBeforeBoxClick_) {
            state.FinishSelectionFromCheckpoint(std::move(*selectionBeforeBoxClick_));
            selectionBeforeBoxClick_.reset();
        } else if (stage == vector2::MoveStage::BoxSecond) {
            state.FinishSelectionWithoutBox();
        } else if (stage == vector2::MoveStage::BoxFirst) {
            if (jumpLocked_ && candidate_) {
                state.SelectTouch(*candidate_, TouchTolerance(), frame_->IsStretchMode(), frame_->IsBreakMode());
                jumpLocked_ = false;
            } else {
                SelectTouch(event.GetPosition());
            }
            state.FinishSelection();
        } else {
            OnLeftDown(event);
            return;
        }
        frame_->SetNotice({});
        UpdateScrollbars();
        UpdateCandidate(event.GetPosition());
        return;
    }
    if (!frame_->IsPolylineMode() && !frame_->IsPolygonMode()) {
        OnLeftDown(event);
        return;
    }
    if (panning_) return;
    if (!frame_->State().FinishPolyline(frame_->IsPolygonMode())) {
        if (frame_->State().DrawingLayerHidden())
            frame_->SetNotice(frame_->IsPolygonMode() ? "The layer is hidden. Show it to finish this polygon."
                                                     : "The layer is hidden. Show it to finish this polyline.");
        else
            wxBell();
    }
    UpdateScrollbars();
    UpdateCandidate(event.GetPosition());
}
void DrawingCanvas::OnLeftUp(wxMouseEvent& event) {
    if (selectionPress_) {
        const wxPoint distance = event.GetPosition() - selectionPressPosition_;
        const bool dragged = selectionDragged_ || std::hypot(distance.x, distance.y) >= FromDIP(4);
        const wxPoint pressPosition = selectionPressPosition_;
        const auto jumpPoint = selectionJumpPoint_;
        selectionJumpPoint_.reset();
        StopSelectionDrag();
        if (frame_->IsSelectionMode() && frame_->State().GetMoveStage() == vector2::MoveStage::BoxSecond) {
            if (dragged) {
                UpdateCandidate(event.GetPosition());
                HandleSelectionResult(frame_->State().MoveClick(*candidate_, frame_->IsStretchMode(), frame_->IsBreakMode()));
            } else if (jumpPoint) {
                frame_->State().SelectTouch(*jumpPoint, TouchTolerance(), frame_->IsStretchMode(), frame_->IsBreakMode());
            } else {
                SelectTouch(pressPosition);
            }
            UpdateScrollbars();
            frame_->UpdateInformation();
            Refresh(false);
        }
        return;
    }
    if (panning_ && panWithLeft_) {
        const wxPoint distance = event.GetPosition() - panStart_;
        const bool measure = frame_->IsViewMode() && !panDragged_ &&
            std::hypot(distance.x, distance.y) < FromDIP(4) && GetClientRect().Contains(event.GetPosition());
        EndPan(event.GetPosition());
        if (measure) {
            jumpLocked_ = false;
            if (!candidate_ || !frame_->State().SetLastPoint(*candidate_))
                frame_->SetNotice("Cannot set an invalid measurement point.");
            else
                frame_->SetNotice({});
        }
    }
}
void DrawingCanvas::OnMiddleDown(wxMouseEvent& event) {
    StartPan(event.GetPosition(), false);
}
void DrawingCanvas::OnMiddleUp(wxMouseEvent& event) {
    if (panning_ && !panWithLeft_) EndPan(event.GetPosition());
}
void DrawingCanvas::OnMotion(wxMouseEvent& event) {
    if (selectionPress_) {
        const wxPoint distance = event.GetPosition() - selectionPressPosition_;
        if (std::hypot(distance.x, distance.y) >= FromDIP(4)) selectionDragged_ = true;
    }
    if (panning_) {
        wxPoint position = event.GetPosition();
        const wxPoint distance = position - panStart_;
        if (panWithLeft_ && !panDragged_ && std::hypot(distance.x, distance.y) >= FromDIP(4))
            panDragged_ = true;
        if (!panWithLeft_ || panDragged_) {
            offsetX_ += position.x - lastMouse_.x;
            offsetY_ += position.y - lastMouse_.y;
            lastMouse_ = position;
            UpdateScrollbars();
        }
    }
    UpdateCandidate(event.GetPosition());
}
void DrawingCanvas::OnLeave(wxMouseEvent&) {
    if (!panning_ && !jumpLocked_ && !contextOpen_) { candidate_.reset(); frame_->UpdateInformation(); Refresh(false); }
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
        if (jumpLocked_) {
            jumpLocked_ = false;
            frame_->SetNotice({});
            RefreshCandidate();
            return;
        }
        StopSelectionDrag();
        StopPan();
        pendingHighSurrogate_.reset();
        frame_->State().Cancel();
        frame_->SetNotice({});
        UpdateScrollbars();
        RefreshCandidate();
    } else event.Skip();
}
void DrawingCanvas::OnChar(wxKeyEvent& event) {
    if (!frame_->IsTextMode() || !frame_->State().PendingText() ||
        (event.ControlDown() && !event.AltDown()) || event.MetaDown()) {
        event.Skip();
        return;
    }
    const int key = event.GetKeyCode();
    if (key == WXK_RETURN || key == WXK_NUMPAD_ENTER) {
        if (pendingHighSurrogate_) {
            pendingHighSurrogate_.reset();
            frame_->SetNotice("Incomplete Unicode character; please type it again.");
            return;
        }
        if (frame_->State().PendingText()->content.empty()) frame_->State().Cancel();
        else if (!frame_->State().FinishText()) {
            frame_->SetNotice("Cannot finish text. Show its layer and check the text is valid.");
            return;
        }
        UpdateScrollbars();
        frame_->UpdateInformation();
        Refresh(false);
        return;
    }
    vector2::Text text = *frame_->State().PendingText();
    if (key == WXK_BACK) {
        if (pendingHighSurrogate_) {
            pendingHighSurrogate_.reset();
            return;
        }
        if (!text.content.empty()) {
            std::wstring chars = text.content.ToStdWstring();
            const wchar_t last = chars.back();
            chars.pop_back();
            if (last >= 0xdc00 && last <= 0xdfff && !chars.empty() && chars.back() >= 0xd800 && chars.back() <= 0xdbff)
                chars.pop_back();
            text.content = wxString(chars);
        }
    } else {
        const int unicode = event.GetUnicodeKey();
        if (unicode == WXK_NONE || unicode < 32 || unicode == 127) { event.Skip(); return; }
        if (unicode >= 0xd800 && unicode <= 0xdbff) {
            pendingHighSurrogate_ = static_cast<wxChar>(unicode);
            return;
        }
        if (unicode >= 0xdc00 && unicode <= 0xdfff) {
            if (!pendingHighSurrogate_) {
                frame_->SetNotice("Incomplete Unicode character; please type it again.");
                return;
            }
            const unsigned long codepoint = 0x10000 +
                ((static_cast<unsigned long>(*pendingHighSurrogate_) - 0xd800) << 10) + (unicode - 0xdc00);
            pendingHighSurrogate_.reset();
            text.content += wxUniChar(codepoint);
        } else {
            if (pendingHighSurrogate_) {
                pendingHighSurrogate_.reset();
                frame_->SetNotice("Incomplete Unicode character; please type it again.");
                return;
            }
            text.content += wxUniChar(unicode);
        }
    }
    if (!MeasureText(text) || !frame_->State().UpdateText(text))
        frame_->SetNotice("Could not measure the text in the selected font.");
    else
        frame_->SetNotice({});
    Refresh(false);
}

void DrawingCanvas::OnCaptureLost(wxMouseCaptureLostEvent&) {
    if (selectionPress_) {
        selectionPress_ = false;
        selectionDragged_ = false;
        frame_->State().Cancel();
        frame_->SetNotice("Selection drag was interrupted; start the selection again.");
        Refresh(false);
    }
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
