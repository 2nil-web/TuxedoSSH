#include "ui/SettingsDialog.h"
#include "i18n/I18n.h"
#include <FL/Fl_Window.H>
#include <FL/Fl_Int_Input.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl.H>
#include <FL/fl_ask.H>
#include <algorithm>
#include <vector>

namespace smui {
SettingsDialog::SettingsDialog(App& app):app(app){}
void SettingsDialog::show() {
    sm::Settings s = app.settings();
    Fl_Window win(420,260,_("Settings"));
    int y=10,lh=28,lbl=220,fx=240,fw=160;
    auto L=[&](int yy,const char* t){ auto* b=new Fl_Box(10,yy,lbl,lh,t); b->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE); };
    L(y,_("JSON idle delay (s, 0=never)")); Fl_Int_Input inDelay(fx,y,fw,lh); auto d=std::to_string(s.autoSwitchSeconds); inDelay.value(d.c_str()); y+=36;
    L(y,_("Automatic return to Interpreted")); Fl_Check_Button ckRet(fx,y,fw,lh); ckRet.value(s.returnOnJson?1:0); y+=36;
    L(y,_("Terminal font size")); Fl_Int_Input inFont(fx,y,fw,lh); auto f=std::to_string(s.fontSize); inFont.value(f.c_str()); y+=36;
    L(y,_("PTY columns")); Fl_Int_Input inCols(fx,y,fw,lh); auto c=std::to_string(s.ptyCols); inCols.value(c.c_str()); y+=36;

    L(y,_("Language"));
    Fl_Choice lang(fx,y,fw,lh);
    std::vector<std::string> langCodes;
    int selected = 0;
    int index = 0;
    for (const auto& l : tuxssh::i18n::availableLanguages()) {
        langCodes.emplace_back(l.code);
        const char* name = (l.code == std::string("system")) ? _("System") : l.nativeName;
        lang.add(name);
        if (s.language == l.code) selected = index;
        ++index;
    }
    if (langCodes.empty()) langCodes.emplace_back("system");
    lang.value(std::min(selected, (int)langCodes.size() - 1));
    y += 46;

    Fl_Button btnCancel(fx-110,y,100,30,_("Cancel")); Fl_Button btnSave(fx,y,100,30,_("Save"));
    btnCancel.callback([](Fl_Widget*,void*w){((Fl_Window*)w)->hide();},&win);
    struct Ctx{Fl_Window* win; App* app; Fl_Int_Input *d,*f,*c; Fl_Check_Button* r; Fl_Choice* lang; std::vector<std::string>* codes;};
    Ctx ctx{&win,&app,&inDelay,&inFont,&inCols,&ckRet,&lang,&langCodes};
    btnSave.callback([](Fl_Widget*,void*u){
        auto* c=(Ctx*)u; sm::Settings ns=c->app->settings();
        ns.autoSwitchSeconds=std::max(0,atoi(c->d->value()));
        ns.returnOnJson=c->r->value()!=0;
        ns.fontSize=std::clamp(atoi(c->f->value()),8,30);
        ns.ptyCols=std::clamp(atoi(c->c->value()),40,250);
        int li = c->lang->value();
        if (li >= 0 && li < (int)c->codes->size()) ns.language = (*c->codes)[li];
        c->app->updateSettings(ns); c->win->hide();
    },&ctx);
    win.end(); win.set_modal(); win.show();
    while(win.shown()) Fl::wait();
}
} // namespace smui
