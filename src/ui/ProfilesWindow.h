#pragma once
#include "ui/App.h"
#include <FL/Fl_Window.H>
#include <FL/Fl_Hold_Browser.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Menu_Bar.H>
#include <FL/Fl_Box.H>
#include <string>

namespace smui {

class ProfilesWindow {
public:
    ProfilesWindow(App& app);
    ~ProfilesWindow();
    void show();
    void hide();
    void refresh();
    void retranslate();
    Fl_Window* window() { return win_; }
private:
    App& app;
    Fl_Window* win_ = nullptr;
    Fl_Box *title_ = nullptr, *slogan_ = nullptr;
    sm::WindowPosition savedPos_;
    Fl_Hold_Browser* list_ = nullptr;
    Fl_Button *btnAdd=nullptr,*btnEdit=nullptr,*btnDup=nullptr,*btnDel=nullptr,*btnConn=nullptr,*btnDebug=nullptr,*btnSet=nullptr;
    static void cbAdd(Fl_Widget*, void*);
    static void cbEdit(Fl_Widget*, void*);
    static void cbDup(Fl_Widget*, void*);
    static void cbDel(Fl_Widget*, void*);
    static void cbConn(Fl_Widget*, void*);
    static void cbDebug(Fl_Widget*, void*);
    static void cbSet(Fl_Widget*, void*);
    static void cbDbl(Fl_Widget*, void*);
    std::string selectedId() const;
    void updateButtons();
    void layout();
};

} // namespace smui
