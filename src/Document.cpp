#include "Document.h"

#include <wx/tokenzr.h>
#include <wx/wfstream.h>
#include <wx/xml/xml.h>

#include <charconv>
#include <cmath>
#include <initializer_list>
#include <limits>
#include <string>
#include <system_error>
#include <utility>
#include <vector>

namespace vector2 {
namespace {

constexpr const char* SvgNamespace = "http://www.w3.org/2000/svg";
constexpr const char* DocumentNamespace = "https://vector2.app/ns/document/1";

bool Fail(wxString& error, const wxString& message)
{
    error = message;
    return false;
}

constexpr int MaxGroupDepth = 64;

bool IsFinite(const Point& point)
{
    return std::isfinite(point.x) && std::isfinite(point.y);
}

bool IsValidElement(const Element& element, int depth)
{
    if (const auto* line = As<Line>(element))
        return IsFinite(line->start) && IsFinite(line->end);
    const auto* polyline = As<Polyline>(element);
    const auto* polygon = As<Polygon>(element);
    if (polyline || polygon) {
        const auto& points = polyline ? polyline->points : polygon->points;
        if (points.size() < 2) return false;
        for (const auto& point : points) {
            if (!IsFinite(point)) return false;
        }
        return true;
    }
    if (const auto* circle = As<Circle>(element))
        return IsFinite(circle->centre) && std::isfinite(circle->radius) && circle->radius > 0 &&
               std::isfinite(circle->centre.x - circle->radius) && std::isfinite(circle->centre.x + circle->radius) &&
               std::isfinite(circle->centre.y - circle->radius) && std::isfinite(circle->centre.y + circle->radius);
    if (const auto* arc = As<CentreArc>(element)) return Geometry(*arc).has_value();
    if (const auto* arc = As<ThreePointArc>(element)) return ValidThreePointArc(*arc);
    if (const auto* text = As<Text>(element)) return ValidText(*text);
    const auto& group = std::get<Group>(element.shape);
    if (group.children.empty() || depth >= MaxGroupDepth ||
        (group.symbol && (depth != 0 || !ValidSymbolInfo(*group.symbol)))) return false;
    for (const auto& child : group.children) {
        if (!IsValidElement(child, depth + 1)) return false;
    }
    return true;
}

bool IsValid(const Document& document)
{
    if (!std::isfinite(document.pageWidthMm) || document.pageWidthMm <= 0 ||
        !std::isfinite(document.pageHeightMm) || document.pageHeightMm <= 0 ||
        !std::isfinite(document.drawingScale) || document.drawingScale <= 0)
        return false;

    const double width = document.pageWidthMm * document.drawingScale;
    const double height = document.pageHeightMm * document.drawingScale;
    const double strokeWidth = document.drawingScale * 0.25;
    if (!std::isfinite(width) || width <= 0 || !std::isfinite(height) || height <= 0 ||
        !std::isfinite(strokeWidth) || strokeWidth <= 0)
        return false;

    if (document.layers.empty()) return false;
    std::vector<int> references;
    for (std::size_t i = 0; i < document.layers.size(); ++i) {
        const auto& layer = document.layers[i];
        if (layer.name.empty()) return false;
        for (std::size_t j = 0; j < i; ++j) {
            if (document.layers[j].name == layer.name) return false;
        }
        for (const auto& element : layer.elements) {
            if (!IsValidElement(element, 0)) return false;
            const auto* group = As<Group>(element);
            if (group && group->symbol) {
                const int ref = group->symbol->reference;
                if (std::find(references.begin(), references.end(), ref) != references.end()) return false;
                references.push_back(ref);
            }
        }
    }
    return true;
}

wxString FormatNumber(double value)
{
    char buffer[128];
    const auto result = std::to_chars(buffer, buffer + sizeof(buffer), value,
                                      std::chars_format::general,
                                      std::numeric_limits<double>::max_digits10);
    return wxString::FromAscii(buffer, static_cast<size_t>(result.ptr - buffer));
}

bool ParseNumber(const wxString& text, double& value)
{
    std::string ascii;
    ascii.reserve(text.length());
    for (size_t i = 0; i < text.length(); ++i) {
        const wxChar ch = text[i];
        if (ch > 127)
            return false;
        ascii.push_back(static_cast<char>(ch));
    }
    if (ascii.empty())
        return false;
    const auto result = std::from_chars(ascii.data(), ascii.data() + ascii.size(),
                                        value, std::chars_format::general);
    return result.ec == std::errc() && result.ptr == ascii.data() + ascii.size() &&
           std::isfinite(value);
}

bool ParseReference(const wxString& text, int& value)
{
    std::string ascii;
    for (wxUniChar ch : text) {
        if (ch.GetValue() < '0' || ch.GetValue() > '9') return false;
        ascii.push_back(static_cast<char>(ch.GetValue()));
    }
    if (ascii.empty()) return false;
    const auto result = std::from_chars(ascii.data(), ascii.data() + ascii.size(), value);
    return result.ec == std::errc() && result.ptr == ascii.data() + ascii.size() && value > 0;
}

bool ParseMillimetres(const wxString& text, double& value)
{
    return text.EndsWith("mm") && ParseNumber(text.Left(text.length() - 2), value);
}

bool IsWhitespace(wxChar ch)
{
    return ch == ' ' || ch == '\t' || ch == '\r' || ch == '\n';
}

bool IsWhitespaceNode(const wxXmlNode* node)
{
    if (node->GetType() != wxXML_TEXT_NODE)
        return false;
    const wxString& text = node->GetContent();
    for (size_t i = 0; i < text.length(); ++i) {
        if (!IsWhitespace(text[i]))
            return false;
    }
    return true;
}

bool HasOnlyAttributes(const wxXmlNode* node, std::initializer_list<const char*> names)
{
    for (const wxXmlAttribute* attr = node->GetAttributes(); attr; attr = attr->GetNext()) {
        bool known = false;
        for (const char* name : names) {
            if (attr->GetName() == name) {
                known = true;
                break;
            }
        }
        if (!known)
            return false;
    }
    for (const char* name : names) {
        if (!node->HasAttribute(name))
            return false;
    }
    return true;
}

wxString TextTransform(const Text& text)
{
    wxString transform;
    if (text.angle != 0)
        transform = "rotate(" + FormatNumber(text.angle * 180 / ArcPi) + " " +
                    FormatNumber(text.position.x) + " " + FormatNumber(text.position.y) + ")";
    if (text.mirrored) {
        if (!transform.empty()) transform += " ";
        transform += "translate(0 " + FormatNumber(text.position.y) + ") scale(1 -1) translate(0 " +
                     FormatNumber(-text.position.y) + ")";
    }
    return transform;
}

bool ParseViewBox(const wxString& text, double (&values)[4])
{
    size_t pos = 0;
    for (double& value : values) {
        while (pos < text.length() && IsWhitespace(text[pos]))
            ++pos;
        const size_t start = pos;
        while (pos < text.length() && !IsWhitespace(text[pos]))
            ++pos;
        if (start == pos || !ParseNumber(text.Mid(start, pos - start), value))
            return false;
    }
    while (pos < text.length() && IsWhitespace(text[pos]))
        ++pos;
    return pos == text.length();
}

bool ParsePolylinePoints(const wxString& text, std::vector<Point>& points)
{
    size_t pos = 0;
    while (pos < text.length()) {
        while (pos < text.length() && IsWhitespace(text[pos])) ++pos;
        if (pos == text.length()) break;
        const size_t start = pos;
        while (pos < text.length() && !IsWhitespace(text[pos]) && text[pos] != ',') ++pos;
        Point point;
        if (pos == text.length() || text[pos] != ',' ||
            !ParseNumber(text.Mid(start, pos - start), point.x)) return false;
        ++pos;
        const size_t yStart = pos;
        while (pos < text.length() && !IsWhitespace(text[pos])) ++pos;
        if (!ParseNumber(text.Mid(yStart, pos - yStart), point.y)) return false;
        points.push_back(point);
    }
    return points.size() >= 2;
}

wxString ArcPath(const ArcGeometry& arc)
{
    const Point start = ArcPoint(arc, arc.start);
    const Point end = ArcPoint(arc, arc.start + arc.sweep);
    return "M " + FormatNumber(start.x) + " " + FormatNumber(start.y) + " A " +
           FormatNumber(arc.radius) + " " + FormatNumber(arc.radius) + " 0 " +
           (std::abs(arc.sweep) > ArcPi ? "1" : "0") + " " + (arc.sweep > 0 ? "1 " : "0 ") +
           FormatNumber(end.x) + " " + FormatNumber(end.y);
}

bool MatchesArcPath(const wxString& text, const ArcGeometry& arc)
{
    wxStringTokenizer tokenizer(text, " \t\r\n");
    std::vector<wxString> tokens;
    while (tokenizer.HasMoreTokens()) tokens.push_back(tokenizer.GetNextToken());
    if (tokens.size() != 11 || tokens[0] != "M" || tokens[3] != "A" || tokens[6] != "0" ||
        (tokens[7] != "0" && tokens[7] != "1") || tokens[8] != (arc.sweep > 0 ? "1" : "0")) return false;
    if (std::abs(std::abs(arc.sweep) - ArcPi) > 1e-12 && tokens[7] != (std::abs(arc.sweep) > ArcPi ? "1" : "0")) return false;
    const Point start = ArcPoint(arc, arc.start), end = ArcPoint(arc, arc.start + arc.sweep);
    const int indices[] = {1, 2, 4, 5, 9, 10};
    const double values[] = {start.x, start.y, arc.radius, arc.radius, end.x, end.y};
    for (int i = 0; i < 6; ++i) {
        double actual;
        if (!ParseNumber(tokens[indices[i]], actual)) return false;
        const double scale = std::max({1.0, std::abs(values[i]), std::abs(actual), arc.radius});
        if (std::abs(actual / scale - values[i] / scale) > 1e-12) return false;
    }
    return true;
}

wxString StraightArcPath(const ThreePointArc& arc)
{
    return "M " + FormatNumber(arc.start.x) + " " + FormatNumber(arc.start.y) +
           " L " + FormatNumber(arc.middle.x) + " " + FormatNumber(arc.middle.y) +
           " L " + FormatNumber(arc.end.x) + " " + FormatNumber(arc.end.y);
}

bool MatchesStraightArcPath(const wxString& text, const ThreePointArc& arc)
{
    wxStringTokenizer tokenizer(text, " \t\r\n");
    std::vector<wxString> tokens;
    while (tokenizer.HasMoreTokens()) tokens.push_back(tokenizer.GetNextToken());
    if (tokens.size() != 9 || tokens[0] != "M" || tokens[3] != "L" || tokens[6] != "L") return false;
    const int indices[] = {1, 2, 4, 5, 7, 8};
    const double values[] = {arc.start.x, arc.start.y, arc.middle.x, arc.middle.y, arc.end.x, arc.end.y};
    for (int i = 0; i < 6; ++i) {
        double actual;
        if (!ParseNumber(tokens[indices[i]], actual) || actual != values[i]) return false;
    }
    return true;
}

void AppendArc(wxXmlNode* parent, const wxString& path, const char* type, Point a, Point b, Point c)
{
    auto* node = new wxXmlNode(wxXML_ELEMENT_NODE, "path");
    parent->AddChild(node);
    node->AddAttribute("d", path);
    node->AddAttribute("fill", "none");
    node->AddAttribute("v2:arc", type);
    node->AddAttribute("v2:x1", FormatNumber(a.x)); node->AddAttribute("v2:y1", FormatNumber(a.y));
    node->AddAttribute("v2:x2", FormatNumber(b.x)); node->AddAttribute("v2:y2", FormatNumber(b.y));
    node->AddAttribute("v2:x3", FormatNumber(c.x)); node->AddAttribute("v2:y3", FormatNumber(c.y));
}

void AppendElement(wxXmlNode* parent, const Element& element)
{
    if (const auto* line = As<Line>(element)) {
        auto* node = new wxXmlNode(wxXML_ELEMENT_NODE, "line");
        parent->AddChild(node);
        node->AddAttribute("x1", FormatNumber(line->start.x));
        node->AddAttribute("y1", FormatNumber(line->start.y));
        node->AddAttribute("x2", FormatNumber(line->end.x));
        node->AddAttribute("y2", FormatNumber(line->end.y));
    } else if (As<Polyline>(element) || As<Polygon>(element)) {
        const auto* polyline = As<Polyline>(element);
        const auto& vertices = polyline ? polyline->points : As<Polygon>(element)->points;
        auto* node = new wxXmlNode(wxXML_ELEMENT_NODE, polyline ? "polyline" : "polygon");
        parent->AddChild(node);
        wxString points;
        for (const auto& point : vertices) {
            if (!points.empty()) points += " ";
            points += FormatNumber(point.x) + "," + FormatNumber(point.y);
        }
        node->AddAttribute("points", points);
        node->AddAttribute("fill", "none");
    } else if (const auto* circle = As<Circle>(element)) {
        auto* node = new wxXmlNode(wxXML_ELEMENT_NODE, "circle");
        parent->AddChild(node);
        node->AddAttribute("cx", FormatNumber(circle->centre.x));
        node->AddAttribute("cy", FormatNumber(circle->centre.y));
        node->AddAttribute("r", FormatNumber(circle->radius));
        node->AddAttribute("fill", "none");
    } else if (const auto* text = As<Text>(element)) {
        auto* node = new wxXmlNode(wxXML_ELEMENT_NODE, "text");
        parent->AddChild(node);
        node->AddAttribute("x", FormatNumber(text->position.x));
        node->AddAttribute("y", FormatNumber(text->position.y));
        node->AddAttribute("font-family", text->family);
        node->AddAttribute("font-size", FormatNumber(text->size));
        node->AddAttribute("font-weight", text->bold ? "bold" : "normal");
        node->AddAttribute("font-style", text->italic ? "italic" : "normal");
        node->AddAttribute("fill", "black");
        node->AddAttribute("stroke", "none");
        node->AddAttribute("xml:space", "preserve");
        node->AddAttribute("v2:top", FormatNumber(TextTop(*text)));
        node->AddAttribute("v2:width", FormatNumber(text->width));
        node->AddAttribute("v2:height", FormatNumber(text->height));
        node->AddAttribute("v2:descent", FormatNumber(text->descent));
        if (text->angle != 0 || text->mirrored) {
            node->AddAttribute("v2:angle", FormatNumber(text->angle));
            if (text->mirrored) node->AddAttribute("v2:mirrored", "true");
            node->AddAttribute("transform", TextTransform(*text));
        }
        node->AddChild(new wxXmlNode(wxXML_TEXT_NODE, "", text->content));
    } else if (const auto* arc = As<CentreArc>(element)) {
        AppendArc(parent, ArcPath(*Geometry(*arc)), "centre", arc->centre, arc->start, arc->end);
    } else if (const auto* arc = As<ThreePointArc>(element)) {
        const auto geometry = Geometry(*arc);
        AppendArc(parent, geometry ? ArcPath(*geometry) : StraightArcPath(*arc),
                  "three-point", arc->start, arc->end, arc->middle);
    } else {
        auto* node = new wxXmlNode(wxXML_ELEMENT_NODE, "g");
        parent->AddChild(node);
        const auto& group = std::get<Group>(element.shape);
        if (group.symbol) {
            node->AddAttribute("v2:symbol-name", group.symbol->name);
            node->AddAttribute("v2:symbol-ref", wxString::Format("%d", group.symbol->reference));
            node->AddAttribute("v2:hot-x", FormatNumber(group.symbol->hotspot.x));
            node->AddAttribute("v2:hot-y", FormatNumber(group.symbol->hotspot.y));
        }
        for (const auto& child : group.children)
            AppendElement(node, child);
    }
}

bool ParseElements(const wxXmlNode* parent, std::vector<Element>& out, wxString& error, int depth)
{
    for (const wxXmlNode* node = parent->GetChildren(); node; node = node->GetNext()) {
        if (IsWhitespaceNode(node))
            continue;
        if (node->GetType() != wxXML_ELEMENT_NODE)
            return Fail(error, "Unsupported SVG content.");
        if (node->GetName() == "g" && (HasOnlyAttributes(node, {}) ||
            HasOnlyAttributes(node, {"v2:symbol-name", "v2:symbol-ref", "v2:hot-x", "v2:hot-y"}))) {
            if (depth >= MaxGroupDepth)
                return Fail(error, "SVG groups are nested too deeply.");
            Group group;
            if (node->HasAttribute("v2:symbol-name")) {
                SymbolInfo symbol;
                symbol.name = node->GetAttribute("v2:symbol-name");
                if (depth != 0 || !ParseReference(node->GetAttribute("v2:symbol-ref"), symbol.reference) ||
                    !ParseNumber(node->GetAttribute("v2:hot-x"), symbol.hotspot.x) ||
                    !ParseNumber(node->GetAttribute("v2:hot-y"), symbol.hotspot.y))
                    return Fail(error, "Invalid or nested SVG symbol definition.");
                if (!ValidSymbolInfo(symbol)) return Fail(error, "Invalid SVG symbol metadata.");
                group.symbol = symbol;
            }
            if (!ParseElements(node, group.children, error, depth + 1))
                return false;
            if (group.children.empty())
                return Fail(error, "Empty SVG groups are not supported.");
            out.push_back(Element{std::move(group)});
            continue;
        }
        if (node->GetName() == "text" &&
            (HasOnlyAttributes(node, {"x", "y", "font-family", "font-size", "font-weight", "font-style", "fill", "stroke", "xml:space",
                                      "v2:top", "v2:width", "v2:height", "v2:descent"}) ||
             HasOnlyAttributes(node, {"x", "y", "font-family", "font-size", "font-weight", "font-style", "fill", "stroke", "xml:space",
                                      "v2:top", "v2:width", "v2:height", "v2:descent", "v2:angle", "transform"}) ||
             HasOnlyAttributes(node, {"x", "y", "font-family", "font-size", "font-weight", "font-style", "fill", "stroke", "xml:space",
                                      "v2:top", "v2:width", "v2:height", "v2:descent", "v2:angle", "v2:mirrored", "transform"}))) {
            Text text;
            double top;
            const wxString weight = node->GetAttribute("font-weight"), style = node->GetAttribute("font-style");
            const wxXmlNode* content = node->GetChildren();
            if (!content || content->GetType() != wxXML_TEXT_NODE || content->GetNext() ||
                !ParseNumber(node->GetAttribute("x"), text.position.x) ||
                !ParseNumber(node->GetAttribute("y"), text.position.y) ||
                !ParseNumber(node->GetAttribute("v2:top"), top) ||
                !ParseNumber(node->GetAttribute("font-size"), text.size) ||
                !ParseNumber(node->GetAttribute("v2:width"), text.width) ||
                !ParseNumber(node->GetAttribute("v2:height"), text.height) ||
                !ParseNumber(node->GetAttribute("v2:descent"), text.descent) ||
                (weight != "normal" && weight != "bold") || (style != "normal" && style != "italic") ||
                node->GetAttribute("fill") != "black" || node->GetAttribute("stroke") != "none" ||
                node->GetAttribute("xml:space") != "preserve")
                return Fail(error, "Invalid SVG text attributes.");
            text.family = node->GetAttribute("font-family");
            text.content = content->GetContent();
            text.bold = weight == "bold";
            text.italic = style == "italic";
            if (node->HasAttribute("v2:angle") || node->HasAttribute("transform")) {
                text.mirrored = node->HasAttribute("v2:mirrored");
                if (!ParseNumber(node->GetAttribute("v2:angle"), text.angle) ||
                    (text.mirrored && node->GetAttribute("v2:mirrored") != "true") ||
                    (!text.mirrored && text.angle == 0) || node->GetAttribute("transform") != TextTransform(text))
                    return Fail(error, "Invalid or inconsistent SVG text transform.");
            }
            const double expectedBaseline = top + text.height - text.descent;
            const double scale = std::max({1.0, std::abs(top), std::abs(text.position.y), text.height});
            if (!ValidText(text) || !std::isfinite(expectedBaseline) ||
                std::abs(expectedBaseline / scale - text.position.y / scale) > 4 * std::numeric_limits<double>::epsilon())
                return Fail(error, "Invalid or inconsistent SVG text.");
            out.push_back(Element{std::move(text)});
            continue;
        }
        if (node->GetChildren())
            return Fail(error, "Unsupported SVG content.");
        if (node->GetName() == "line" && HasOnlyAttributes(node, {"x1", "y1", "x2", "y2"})) {
            Line line;
            if (!ParseNumber(node->GetAttribute("x1"), line.start.x) ||
                !ParseNumber(node->GetAttribute("y1"), line.start.y) ||
                !ParseNumber(node->GetAttribute("x2"), line.end.x) ||
                !ParseNumber(node->GetAttribute("y2"), line.end.y))
                return Fail(error, "Invalid SVG line coordinates.");
            out.push_back(Element{line});
        } else if ((node->GetName() == "polyline" || node->GetName() == "polygon") &&
                   HasOnlyAttributes(node, {"points", "fill"}) && node->GetAttribute("fill") == "none") {
            std::vector<Point> points;
            if (!ParsePolylinePoints(node->GetAttribute("points"), points))
                return Fail(error, "Invalid SVG polyline or polygon coordinates.");
            if (node->GetName() == "polygon") out.push_back(Element{Polygon{std::move(points)}});
            else out.push_back(Element{Polyline{std::move(points)}});
        } else if (node->GetName() == "circle" && HasOnlyAttributes(node, {"cx", "cy", "r", "fill"}) &&
                   node->GetAttribute("fill") == "none") {
            Circle circle;
            if (!ParseNumber(node->GetAttribute("cx"), circle.centre.x) ||
                !ParseNumber(node->GetAttribute("cy"), circle.centre.y) ||
                !ParseNumber(node->GetAttribute("r"), circle.radius) || circle.radius <= 0 ||
                !std::isfinite(circle.centre.x - circle.radius) || !std::isfinite(circle.centre.x + circle.radius) ||
                !std::isfinite(circle.centre.y - circle.radius) || !std::isfinite(circle.centre.y + circle.radius))
                return Fail(error, "Invalid SVG circle coordinates or radius.");
            out.push_back(Element{circle});
        } else if (node->GetName() == "path" &&
                   HasOnlyAttributes(node, {"d", "fill", "v2:arc", "v2:x1", "v2:y1", "v2:x2", "v2:y2", "v2:x3", "v2:y3"}) &&
                   node->GetAttribute("fill") == "none") {
            Point a, b, c;
            if (!ParseNumber(node->GetAttribute("v2:x1"), a.x) || !ParseNumber(node->GetAttribute("v2:y1"), a.y) ||
                !ParseNumber(node->GetAttribute("v2:x2"), b.x) || !ParseNumber(node->GetAttribute("v2:y2"), b.y) ||
                !ParseNumber(node->GetAttribute("v2:x3"), c.x) || !ParseNumber(node->GetAttribute("v2:y3"), c.y))
                return Fail(error, "Invalid SVG arc coordinates.");
            if (node->GetAttribute("v2:arc") == "centre") {
                CentreArc arc{a, b, c};
                const auto geometry = Geometry(arc);
                if (!geometry || !MatchesArcPath(node->GetAttribute("d"), *geometry)) return Fail(error, "Invalid or inconsistent SVG arc.");
                out.push_back(Element{arc});
            } else if (node->GetAttribute("v2:arc") == "three-point") {
                ThreePointArc arc{a, b, c};
                const auto geometry = Geometry(arc);
                if (!ValidThreePointArc(arc) ||
                    !(geometry ? MatchesArcPath(node->GetAttribute("d"), *geometry) :
                                 MatchesStraightArcPath(node->GetAttribute("d"), arc)))
                    return Fail(error, "Invalid or inconsistent SVG arc.");
                out.push_back(Element{arc});
            } else return Fail(error, "Unsupported SVG arc type.");
        } else {
            return Fail(error, "Unsupported SVG content or drawing attributes.");
        }
    }
    return true;
}

bool ParseLayers(const wxXmlNode* root, std::vector<Layer>& out, wxString& error)
{
    for (const wxXmlNode* node = root->GetChildren(); node; node = node->GetNext()) {
        if (IsWhitespaceNode(node))
            continue;
        const bool hidden = node->GetType() == wxXML_ELEMENT_NODE && node->GetName() == "g" &&
                            HasOnlyAttributes(node, {"v2:layer", "display"}) &&
                            node->GetAttribute("display") == "none";
        if (node->GetType() != wxXML_ELEMENT_NODE || node->GetName() != "g" ||
            !(hidden || HasOnlyAttributes(node, {"v2:layer"})))
            return Fail(error, "Expected layers (<g v2:layer=\"...\">) in the SVG.");
        Layer layer;
        layer.name = node->GetAttribute("v2:layer");
        layer.visible = !hidden;
        if (layer.name.empty())
            return Fail(error, "SVG layers must have a name.");
        for (const auto& existing : out) {
            if (existing.name == layer.name)
                return Fail(error, "SVG layer names must be unique.");
        }
        if (!ParseElements(node, layer.elements, error, 0))
            return false;
        out.push_back(std::move(layer));
    }
    if (out.empty())
        return Fail(error, "The SVG contains no layers.");
    return true;
}

} // namespace

bool ValidElement(const Element& element) { return IsValidElement(element, 0); }

bool SaveSvg(const Document& document, const wxString& path, wxString& error)
{
    error.clear();
    if (!IsValid(document))
        return Fail(error, "Document has invalid geometry, metadata, or duplicate symbol references.");

    wxXmlDocument xml;
    auto* root = new wxXmlNode(wxXML_ELEMENT_NODE, "svg");
    xml.SetRoot(root);
    root->AddAttribute("xmlns", SvgNamespace);
    root->AddAttribute("xmlns:v2", DocumentNamespace);
    root->AddAttribute("version", "1.1");
    root->AddAttribute("width", FormatNumber(document.pageWidthMm) + "mm");
    root->AddAttribute("height", FormatNumber(document.pageHeightMm) + "mm");
    root->AddAttribute("viewBox", "0 0 " + FormatNumber(document.pageWidthMm * document.drawingScale) +
                                  " " + FormatNumber(document.pageHeightMm * document.drawingScale));
    root->AddAttribute("v2:drawingScale", FormatNumber(document.drawingScale));
    root->AddAttribute("stroke", "black");
    root->AddAttribute("stroke-width", FormatNumber(document.drawingScale * 0.25));

    for (const auto& layer : document.layers) {
        auto* node = new wxXmlNode(wxXML_ELEMENT_NODE, "g");
        root->AddChild(node);
        node->AddAttribute("v2:layer", layer.name);
        if (!layer.visible) node->AddAttribute("display", "none");
        for (const auto& element : layer.elements)
            AppendElement(node, element);
    }

    wxTempFileOutputStream stream(path);
    if (!stream.IsOk())
        return Fail(error, "Could not open SVG file for writing: " + path);
    if (!xml.Save(stream)) {
        stream.Discard();
        return Fail(error, "Could not write SVG file: " + path);
    }
    if (!stream.Commit())
        return Fail(error, "Could not replace SVG file: " + path);
    return true;
}

bool LoadSvg(const wxString& path, Document& out, wxString& error)
{
    error.clear();
    wxFileInputStream stream(path);
    if (!stream.IsOk())
        return Fail(error, "Could not open SVG file for reading: " + path);
    wxXmlDocument xml;
    if (!xml.Load(stream, "UTF-8", wxXMLDOC_KEEP_WHITESPACE_NODES))
        return Fail(error, "Could not parse SVG XML: " + path);
    if (stream.GetLastError() != wxSTREAM_EOF && stream.GetLastError() != wxSTREAM_NO_ERROR)
        return Fail(error, "Could not read SVG file: " + path);
    if (xml.GetDoctype().IsValid())
        return Fail(error, "SVG document types are not supported.");

    const wxXmlNode* root = xml.GetRoot();
    if (!root || root->GetName() != "svg")
        return Fail(error, "Expected an SVG root element.");
    for (const wxXmlNode* node = xml.GetDocumentNode()->GetChildren(); node; node = node->GetNext()) {
        if (node != root && !IsWhitespaceNode(node))
            return Fail(error, "Unsupported content outside the SVG root.");
    }
    if (!HasOnlyAttributes(root, {"xmlns", "xmlns:v2", "version", "width", "height",
                                  "viewBox", "v2:drawingScale", "stroke", "stroke-width"}) ||
        root->GetAttribute("xmlns") != SvgNamespace ||
        root->GetAttribute("xmlns:v2") != DocumentNamespace ||
        root->GetAttribute("version") != "1.1" || root->GetAttribute("stroke") != "black")
        return Fail(error, "Unsupported SVG root attributes or namespace.");

    Document document;
    double viewBox[4];
    double strokeWidth;
    if (!ParseMillimetres(root->GetAttribute("width"), document.pageWidthMm) ||
        !ParseMillimetres(root->GetAttribute("height"), document.pageHeightMm) ||
        !ParseNumber(root->GetAttribute("v2:drawingScale"), document.drawingScale) ||
        !ParseNumber(root->GetAttribute("stroke-width"), strokeWidth) ||
        strokeWidth != document.drawingScale * 0.25 || strokeWidth <= 0 ||
        !ParseViewBox(root->GetAttribute("viewBox"), viewBox) || !IsValid(document) ||
        viewBox[0] != 0 || viewBox[1] != 0 ||
        viewBox[2] != document.pageWidthMm * document.drawingScale ||
        viewBox[3] != document.pageHeightMm * document.drawingScale)
        return Fail(error, "Invalid SVG dimensions, scale, or viewBox.");

    document.layers.clear();
    if (!ParseLayers(root, document.layers, error))
        return false;
    if (!IsValid(document))
        return Fail(error, "Invalid SVG geometry or duplicate symbol reference.");
    out = std::move(document);
    return true;
}

} // namespace vector2
