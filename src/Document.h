#pragma once

#include "Element.h"

#include <cstddef>
#include <vector>
#include <wx/string.h>

namespace vector2 {

// Layers are drawn in order, the last on top. Visibility is a view setting, not an edit.
struct Layer {
    wxString name;
    bool visible = true;
    std::vector<Element> elements;
};

struct Document {
    double pageWidthMm = 210;
    double pageHeightMm = 297;
    double drawingScale = 1;
    std::vector<Layer> layers = std::vector<Layer>(1, Layer{"Layer 1", true, {}});
};

template <class T>
std::size_t CountOf(const Document& document) {
    std::size_t count = 0;
    for (const auto& layer : document.layers) count += CountOf<T>(layer.elements);
    return count;
}

bool ValidElement(const Element& element);
bool SaveSvg(const Document& document, const wxString& path, wxString& error);
bool LoadSvg(const wxString& path, Document& out, wxString& error);

} // namespace vector2
