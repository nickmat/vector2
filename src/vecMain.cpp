
#include <wx/wx.h>
#include <wx/dcbuffer.h>
#include <vector>
#include <memory>

// ============================================================================
// 1. DATA MODEL: Node and Link Structures
// ============================================================================
struct Node {
    int id;
    wxPoint position;
    wxSize size;
    wxString label;
    wxColor color;

    bool HitTest(const wxPoint& pt) const {
        return pt.x >= position.x && pt.x <= (position.x + size.x) &&
               pt.y >= position.y && pt.y <= (position.y + size.y);
    }
};

struct Link {
    int fromNodeId;
    int toNodeId;
    wxColor color;
};

// ============================================================================
// 2. VIEW/CONTROLLER: Custom Drawing Canvas
// ============================================================================
class DrawingCanvas : public wxPanel {
public:
    DrawingCanvas(wxWindow* parent) : wxPanel(parent) {
        SetBackgroundStyle(wxBG_STYLE_PAINT); // Prevents screen flickering

        // Bind Window Events
        Bind(wxEVT_PAINT, &DrawingCanvas::OnPaint, this);
        Bind(wxEVT_LEFT_DOWN, &DrawingCanvas::OnLeftDown, this);
        Bind(wxEVT_LEFT_UP, &DrawingCanvas::OnLeftUp, this);
        Bind(wxEVT_MOTION, &DrawingCanvas::OnMotion, this);

        // Populate mock extensible data
        InitializeSampleData();
    }

private:
    std::vector<std::shared_ptr<Node>> m_nodes;
    std::vector<Link> m_links;
    
    // Drag and drop state management
    std::shared_ptr<Node> m_draggedNode = nullptr;
    wxPoint m_dragOffset;

    void InitializeSampleData() {
        m_nodes.push_back(std::make_shared<Node>(Node{1, wxPoint(100, 150), wxSize(100, 50), "Node A", *wxBLUE}));
        m_nodes.push_back(std::make_shared<Node>(Node{2, wxPoint(350, 100), wxSize(100, 50), "Node B", *wxGREEN}));
        m_nodes.push_back(std::make_shared<Node>(Node{3, wxPoint(350, 250), wxSize(100, 50), "Node C", wxColor(250, 128, 114)}));

        // Link A -> B and A -> C
        m_links.push_back(Link{1, 2, *wxBLACK});
        m_links.push_back(Link{1, 3, *wxLIGHT_GREY});
    }

    std::shared_ptr<Node> FindNodeById(int id) const {
        for (const auto& node : m_nodes) {
            if (node->id == id) return node;
        }
        return nullptr;
    }

    // --- Rendering Engine ---
    void OnPaint(wxPaintEvent& event) {
        wxAutoBufferedPaintDC dc(this);
        dc.Clear();

        // 1. Draw Links first (so they sit underneath nodes cleanly)
        for (const auto& link : m_links) {
            auto fromNode = FindNodeById(link.fromNodeId);
            auto toNode = FindNodeById(link.toNodeId);

            if (fromNode && toNode) {
                // Calculate center points for connection anchors
                wxPoint start = fromNode->position + wxPoint(fromNode->size.x / 2, fromNode->size.y / 2);
                wxPoint end = toNode->position + wxPoint(toNode->size.x / 2, toNode->size.y / 2);

                dc.SetPen(wxPen(link.color, 2, wxPENSTYLE_SOLID));
                dc.DrawLine(start, end);
            }
        }

        // 2. Draw Nodes
        for (const auto& node : m_nodes) {
            dc.SetBrush(wxBrush(node->color));
            dc.SetPen(wxPen(*wxBLACK, 1));
            
            // Draw node shape
            dc.DrawRoundedRectangle(node->position, node->size, 5.0);

            // Center text inside node
            dc.SetFont(*wxNORMAL_FONT);
            dc.SetTextForeground(*wxWHITE);
            wxSize textSize = dc.GetTextExtent(node->label);
            wxPoint textPos(
                node->position.x + (node->size.x - textSize.x) / 2,
                node->position.y + (node->size.y - textSize.y) / 2
            );
            dc.DrawText(node->label, textPos);
        }
    }

    // --- Mouse Interaction Event Handlers ---
    void OnLeftDown(wxMouseEvent& event) {
        wxPoint mousePos = event.GetPosition();
        
        // Reverse iterate so top-most visually rendered items are clicked first
        for (auto it = m_nodes.rbegin(); it != m_nodes.rend(); ++it) {
            if ((*it)->HitTest(mousePos)) {
                m_draggedNode = *it;
                m_dragOffset = mousePos - m_draggedNode->position;
                break;
            }
        }
    }

    void OnMotion(wxMouseEvent& event) {
        if (m_draggedNode && event.Dragging() && event.LeftIsDown()) {
            // Live update object positions
            m_draggedNode->position = event.GetPosition() - m_dragOffset;
            Refresh(); // Forces canvas to trigger OnPaint redraw loop
        }
    }

    void OnLeftUp(wxMouseEvent& event) {
        m_draggedNode = nullptr;
    }
};

// ============================================================================
// 3. MAIN APPLICATION SETUP
// ============================================================================
class MainFrame : public wxFrame {
public:
    MainFrame() : wxFrame(nullptr, wxID_ANY, "Linked Objects App", wxDefaultPosition, wxSize(600, 450)) {
        // Create full window drawing canvas layout
        wxBoxSizer* sizer = new wxBoxSizer(wxVERTICAL);
        sizer->Add(new DrawingCanvas(this), 1, wxEXPAND);
        SetSizer(sizer);
    }
};

class App : public wxApp {
public:
    virtual bool OnInit() {
        MainFrame* frame = new MainFrame();
        frame->Show(true);
        return true;
    }
};

wxIMPLEMENT_APP(App);
