#include "Document.h"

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

    for (const auto& line : document.lines) {
        if (!std::isfinite(line.start.x) || !std::isfinite(line.start.y) ||
            !std::isfinite(line.end.x) || !std::isfinite(line.end.y))
            return false;
    }
    for (const auto& polyline : document.polylines) {
        if (polyline.points.size() < 2) return false;
        for (const auto& point : polyline.points) {
            if (!std::isfinite(point.x) || !std::isfinite(point.y)) return false;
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

bool ParsePolylinePoints(const wxString& text, Polyline& polyline)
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
        polyline.points.push_back(point);
    }
    return polyline.points.size() >= 2;
}

} // namespace

bool SaveSvg(const Document& document, const wxString& path, wxString& error)
{
    error.clear();
    if (!IsValid(document))
        return Fail(error, "Document has invalid page dimensions, scale, or coordinates.");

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

    for (const auto& line : document.lines) {
        auto* node = new wxXmlNode(wxXML_ELEMENT_NODE, "line");
        root->AddChild(node);
        node->AddAttribute("x1", FormatNumber(line.start.x));
        node->AddAttribute("y1", FormatNumber(line.start.y));
        node->AddAttribute("x2", FormatNumber(line.end.x));
        node->AddAttribute("y2", FormatNumber(line.end.y));
    }
    for (const auto& polyline : document.polylines) {
        auto* node = new wxXmlNode(wxXML_ELEMENT_NODE, "polyline");
        root->AddChild(node);
        wxString points;
        for (const auto& point : polyline.points) {
            if (!points.empty()) points += " ";
            points += FormatNumber(point.x) + "," + FormatNumber(point.y);
        }
        node->AddAttribute("points", points);
        node->AddAttribute("fill", "none");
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

    for (const wxXmlNode* node = root->GetChildren(); node; node = node->GetNext()) {
        if (IsWhitespaceNode(node))
            continue;
        if (node->GetType() != wxXML_ELEMENT_NODE || node->GetChildren())
            return Fail(error, "Unsupported SVG content.");
        if (node->GetName() == "line" && HasOnlyAttributes(node, {"x1", "y1", "x2", "y2"})) {
            Line line;
            if (!ParseNumber(node->GetAttribute("x1"), line.start.x) ||
                !ParseNumber(node->GetAttribute("y1"), line.start.y) ||
                !ParseNumber(node->GetAttribute("x2"), line.end.x) ||
                !ParseNumber(node->GetAttribute("y2"), line.end.y))
                return Fail(error, "Invalid SVG line coordinates.");
            document.lines.push_back(line);
        } else if (node->GetName() == "polyline" && HasOnlyAttributes(node, {"points", "fill"}) &&
                   node->GetAttribute("fill") == "none") {
            Polyline polyline;
            if (!ParsePolylinePoints(node->GetAttribute("points"), polyline))
                return Fail(error, "Invalid SVG polyline coordinates.");
            document.polylines.push_back(std::move(polyline));
        } else {
            return Fail(error, "Unsupported SVG content or drawing attributes.");
        }
    }
    out = std::move(document);
    return true;
}

} // namespace vector2
