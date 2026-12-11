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

struct Document {
    double pageWidthMm = 210;
    double pageHeightMm = 297;
    double drawingScale = 1;
    std::vector<Line> lines;
};

bool SaveSvg(const Document& document, const wxString& path, wxString& error);
bool LoadSvg(const wxString& path, Document& out, wxString& error);

} // namespace vector2
