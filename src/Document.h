#pragma once

#include <vector>
#include <wx/string.h>

namespace vector2 {

struct Point {
    double x = 0;
    double y = 0;
};

struct Line {
    Point start;
    Point end;
};

struct Polyline {
    std::vector<Point> points;
};

struct Document {
    double pageWidthMm = 210;
    double pageHeightMm = 297;
    double drawingScale = 1;
    std::vector<Line> lines;
    std::vector<Polyline> polylines;
};

bool SaveSvg(const Document& document, const wxString& path, wxString& error);
bool LoadSvg(const wxString& path, Document& out, wxString& error);

} // namespace vector2
