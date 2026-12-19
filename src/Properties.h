#pragma once

#include "Element.h"

#include <functional>
#include <vector>

class wxWindow;

namespace vector2 {

struct PropertyItem {
    std::size_t layer;
    std::size_t index;
    wxString layerName;
    Element element;
};

bool SameElement(const Element& a, const Element& b);
bool SameStructure(const Element& a, const Element& b);
bool ShowProperties(wxWindow* parent, std::vector<PropertyItem>& items,
                    const std::function<bool(Text&)>& measureText);

}
