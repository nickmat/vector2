#include "Properties.h"
#include "Document.h"

#include <wx/checklst.h>
#include <wx/listbox.h>
#include <wx/scrolwin.h>
#include <wx/sizer.h>
#include <wx/stattext.h>
#include <wx/textctrl.h>
#include <wx/button.h>
#include <wx/checkbox.h>
#include <wx/msgdlg.h>

#include <cmath>
#include <functional>
#include <limits>
#include <utility>

namespace vector2 {
namespace {
using Measure = std::function<bool(Text&)>;

wxString TypeName(const Element& e) {
    if (As<Line>(e)) return "Line";
    if (As<Polyline>(e)) return "Polyline";
    if (As<Polygon>(e)) return "Polygon";
    if (As<Circle>(e)) return "Circle";
    if (As<CentreArc>(e)) return "Centre arc";
    if (As<ThreePointArc>(e)) return "Three-point arc";
    if (As<Text>(e)) return "Text";
    const auto* group = As<Group>(e);
    return group && group->symbol ? "Symbol" : "Group";
}

bool EditElement(wxWindow* parent, Element& element, const Measure& measure);

bool EditList(wxWindow* parent, const wxString& title, const std::vector<Element*>& elements,
              const wxArrayString& labels, const Measure& measure) {
    wxDialog dialog(parent, wxID_ANY, title, wxDefaultPosition, wxDefaultSize, wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* list = new wxListBox(&dialog, wxID_ANY, wxDefaultPosition, wxSize(380, 200), labels);
    list->SetName("properties-list");
    layout->Add(list, 1, wxEXPAND | wxALL, 8);
    auto* open = new wxButton(&dialog, wxID_ANY, "Open...");
    layout->Add(open, 0, wxLEFT | wxRIGHT | wxBOTTOM, 8);
    layout->Add(dialog.CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 8);
    dialog.SetSizerAndFit(layout);
    dialog.SetMinSize(dialog.GetSize());
    if (!elements.empty()) list->SetSelection(0);
    const auto edit = [&](wxCommandEvent&) {
        const int index = list->GetSelection();
        if (index != wxNOT_FOUND) EditElement(&dialog, *elements[static_cast<std::size_t>(index)], measure);
    };
    open->Bind(wxEVT_BUTTON, edit);
    list->Bind(wxEVT_LISTBOX_DCLICK, edit);
    return dialog.ShowModal() == wxID_OK;
}

bool EditElement(wxWindow* parent, Element& element, const Measure& measure) {
    Element working = element;
    if (auto* group = std::get_if<Group>(&working.shape)) {
        std::vector<Element*> children;
        wxArrayString labels;
        for (std::size_t i = 0; i < group->children.size(); ++i) {
            children.push_back(&group->children[i]);
            labels.Add(wxString::Format("%zu. %s", i + 1, TypeName(group->children[i])));
        }
        if (group->symbol) {
            wxDialog dialog(parent, wxID_ANY, "Symbol properties");
            auto* layout = new wxBoxSizer(wxVERTICAL);
            auto* fields = new wxFlexGridSizer(2, 5, 8);
            fields->AddGrowableCol(1, 1);
            const auto addField = [&](const wxString& label, const wxString& value) {
                fields->Add(new wxStaticText(&dialog, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
                auto* input = new wxTextCtrl(&dialog, wxID_ANY, value);
                input->SetName(label);
                fields->Add(input, 1, wxEXPAND);
                return input;
            };
            auto* name = addField("Name", group->symbol->name);
            auto* reference = addField("Reference", wxString::Format("%d", group->symbol->reference));
            const wxString originalX = wxString::Format("%.17g", group->symbol->hotspot.x);
            const wxString originalY = wxString::Format("%.17g", group->symbol->hotspot.y);
            auto* x = addField("Hotspot X", originalX);
            auto* y = addField("Hotspot Y", originalY);
            layout->Add(fields, 0, wxEXPAND | wxALL, 10);
            auto* open = new wxButton(&dialog, wxID_ANY, "Edit contents...");
            layout->Add(open, 0, wxLEFT | wxRIGHT | wxBOTTOM, 10);
            layout->Add(dialog.CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 8);
            dialog.SetSizerAndFit(layout);
            open->Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
                auto edited = group->children;
                std::vector<Element*> editable;
                for (auto& child : edited) editable.push_back(&child);
                if (EditList(&dialog, "Symbol contents", editable, labels, measure)) group->children = std::move(edited);
            });
            dialog.Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
                long number;
                Point hotspot = group->symbol->hotspot;
                if (!reference->GetValue().ToLong(&number) || number <= 0 || number > std::numeric_limits<int>::max() ||
                    (x->GetValue() != originalX && !x->GetValue().ToDouble(&hotspot.x)) ||
                    (y->GetValue() != originalY && !y->GetValue().ToDouble(&hotspot.y))) {
                    wxMessageBox("Enter a positive reference and finite hotspot coordinates.", "Invalid properties", wxOK | wxICON_WARNING, &dialog);
                    return;
                }
                SymbolInfo symbol{name->GetValue(), static_cast<int>(number), hotspot};
                if (!ValidSymbolInfo(symbol)) {
                    wxMessageBox("Enter a valid name and finite hotspot coordinates.", "Invalid properties", wxOK | wxICON_WARNING, &dialog);
                    return;
                }
                group->symbol = std::move(symbol);
                dialog.EndModal(wxID_OK);
            }, wxID_OK);
            if (dialog.ShowModal() != wxID_OK) return false;
        } else if (!EditList(parent, "Group properties", children, labels, measure)) return false;
        element = std::move(working);
        return true;
    }

    wxDialog dialog(parent, wxID_ANY, TypeName(element) + " properties", wxDefaultPosition, wxDefaultSize,
                    wxDEFAULT_DIALOG_STYLE | wxRESIZE_BORDER);
    auto* layout = new wxBoxSizer(wxVERTICAL);
    auto* scroll = new wxScrolledWindow(&dialog, wxID_ANY, wxDefaultPosition, wxSize(420, 350), wxVSCROLL);
    scroll->SetScrollRate(0, 10);
    auto* fields = new wxFlexGridSizer(2, 5, 8);
    fields->AddGrowableCol(1, 1);
    struct NumberField { wxTextCtrl* control; double* value; wxString initial; double original; double multiplier; };
    std::vector<NumberField> numbers;
    const auto addNumber = [&](const wxString& label, double& value, double multiplier = 1.0) {
        fields->Add(new wxStaticText(scroll, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
        const wxString initial = wxString::Format("%.17g", value / multiplier);
        auto* input = new wxTextCtrl(scroll, wxID_ANY, initial);
        input->SetName(label);
        fields->Add(input, 1, wxEXPAND);
        numbers.push_back({input, &value, initial, value, multiplier});
    };
    const auto addPoint = [&](const wxString& label, Point& point) {
        addNumber(label + " X", point.x);
        addNumber(label + " Y", point.y);
    };
    if (auto* line = std::get_if<Line>(&working.shape)) {
        addPoint("Start", line->start); addPoint("End", line->end);
    } else if (auto* polyline = std::get_if<Polyline>(&working.shape)) {
        for (std::size_t i = 0; i < polyline->points.size(); ++i)
            addPoint(wxString::Format("Point %zu", i + 1), polyline->points[i]);
    } else if (auto* polygon = std::get_if<Polygon>(&working.shape)) {
        for (std::size_t i = 0; i < polygon->points.size(); ++i)
            addPoint(wxString::Format("Point %zu", i + 1), polygon->points[i]);
    } else if (auto* circle = std::get_if<Circle>(&working.shape)) {
        addPoint("Centre", circle->centre); addNumber("Radius", circle->radius);
    } else if (auto* arc = std::get_if<CentreArc>(&working.shape)) {
        addPoint("Centre", arc->centre); addPoint("Start", arc->start); addPoint("End direction", arc->end);
    } else if (auto* arc = std::get_if<ThreePointArc>(&working.shape)) {
        addPoint("Start", arc->start); addPoint("End", arc->end); addPoint("Middle", arc->middle);
    }
    auto* text = std::get_if<Text>(&working.shape);
    wxTextCtrl* content = nullptr;
    wxTextCtrl* family = nullptr;
    wxCheckBox* bold = nullptr;
    wxCheckBox* italic = nullptr;
    wxCheckBox* mirrored = nullptr;
    if (text) {
        addPoint("Baseline", text->position);
        const auto addString = [&](const wxString& label, const wxString& value) {
            fields->Add(new wxStaticText(scroll, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
            auto* input = new wxTextCtrl(scroll, wxID_ANY, value);
            input->SetName(label);
            fields->Add(input, 1, wxEXPAND);
            return input;
        };
        content = addString("Content", text->content);
        family = addString("Font family", text->family);
        addNumber("Size (drawing units)", text->size);
        addNumber("Angle (degrees clockwise)", text->angle, ArcPi / 180.0);
        const auto addCheck = [&](const wxString& label, bool value) {
            fields->Add(new wxStaticText(scroll, wxID_ANY, label), 0, wxALIGN_CENTER_VERTICAL);
            auto* check = new wxCheckBox(scroll, wxID_ANY, "");
            check->SetName(label);
            check->SetValue(value);
            fields->Add(check);
            return check;
        };
        bold = addCheck("Bold", text->bold);
        italic = addCheck("Italic", text->italic);
        mirrored = addCheck("Mirrored", text->mirrored);
    }
    scroll->SetSizer(fields);
    layout->Add(scroll, 1, wxEXPAND | wxALL, 10);
    layout->Add(dialog.CreateSeparatedButtonSizer(wxOK | wxCANCEL), 0, wxEXPAND | wxALL, 8);
    dialog.SetSizerAndFit(layout);
    dialog.SetMinSize(wxSize(350, 250));
    dialog.Bind(wxEVT_BUTTON, [&](wxCommandEvent&) {
        for (const auto& field : numbers) {
            if (field.control->GetValue() == field.initial) {
                *field.value = field.original;
                continue;
            }
            double value;
            if (!field.control->GetValue().ToDouble(&value) || !std::isfinite(value) || !std::isfinite(value * field.multiplier)) {
                wxMessageBox("Enter a finite number for " + field.control->GetName() + ".", "Invalid properties", wxOK | wxICON_WARNING, &dialog);
                field.control->SetFocus();
                return;
            }
            *field.value = value * field.multiplier;
        }
        if (text) {
            const Text original = *As<Text>(element);
            text->width = original.width;
            text->height = original.height;
            text->descent = original.descent;
            text->content = content->GetValue();
            text->family = family->GetValue();
            text->bold = bold->GetValue();
            text->italic = italic->GetValue();
            text->mirrored = mirrored->GetValue();
            if ((text->content != original.content || text->family != original.family || text->size != original.size ||
                 text->bold != original.bold || text->italic != original.italic) && !measure(*text)) {
                wxMessageBox("Could not measure the text. Check the content, font and size.", "Invalid properties", wxOK | wxICON_WARNING, &dialog);
                return;
            }
        }
        if (!ValidElement(working)) {
            wxMessageBox("These values do not produce a valid element. Check the geometry and text fields.", "Invalid properties", wxOK | wxICON_WARNING, &dialog);
            return;
        }
        dialog.EndModal(wxID_OK);
    }, wxID_OK);
    if (dialog.ShowModal() != wxID_OK) return false;
    element = std::move(working);
    return true;
}
}

bool ShowProperties(wxWindow* parent, std::vector<PropertyItem>& items, const Measure& measureText) {
    if (items.empty()) return false;
    auto working = items;
    if (working.size() == 1) {
        if (!EditElement(parent, working.front().element, measureText)) return false;
    } else {
        std::vector<Element*> elements;
        wxArrayString labels;
        for (std::size_t i = 0; i < working.size(); ++i) {
            elements.push_back(&working[i].element);
            labels.Add(wxString::Format("%zu. %s (layer %s)", i + 1, TypeName(working[i].element), working[i].layerName));
        }
        if (!EditList(parent, "Selection properties", elements, labels, measureText)) return false;
    }
    items = std::move(working);
    return true;
}

}
