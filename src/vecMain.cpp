#include "Editor.h"

class App : public wxApp {
public:
    bool OnInit() override {
        SetAppName("Vector2");
        auto* frame = new MainFrame();
        frame->Show();
        return true;
    }
};

wxIMPLEMENT_APP(App);
