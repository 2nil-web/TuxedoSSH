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
#include <FL/fl_draw.H>
#include <algorithm>
#include <vector>

namespace smui {
SettingsDialog::SettingsDialog(App& app):app(app){}
void SettingsDialog::show() {
    sm::Settings s = app.settings();
    // Largeur des libellés mesurée sur la locale courante : une colonne fixe déborde sur les champs
    // dans certaines traductions (par exemple « Accepter JSON5 dans les blocs du serveur »).
    const char* lDelay = _("JSON idle delay (s, 0=never)");
    const char* lRet    = _("Automatic return to Interpreted");
    const char* lJson5  = _("Accept JSON5 in server blocks");
    const char* lFont   = _("Terminal font size");
    const char* lCols   = _("PTY columns");
    const char* lLang   = _("Language");
    const char* labels[] = {lDelay,lRet,lJson5,lFont,lCols,lLang};
    const int lh=28, fw=160, gap=16, margin=10, row=36, langRow=46, btnH=30;
    const int winH = margin + 5*row + langRow + btnH + margin;
    const int oldFont=fl_font(), oldSize=fl_size();
    fl_font(FL_HELVETICA,13);
    int lbl=0;
    for (const char* t : labels) lbl=std::max(lbl,(int)fl_width(t));
    fl_font(oldFont,oldSize);
    const int fx=margin+lbl+gap;
    Fl_Window win(std::max(420,fx+fw+margin),winH,_("Settings"));
    int y=margin;
    auto L=[&](int yy,const char* t){ auto* b=new Fl_Box(margin,yy,fx-margin,lh,t); b->labelfont(FL_HELVETICA); b->labelsize(13); b->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE); };
    L(y,lDelay); Fl_Int_Input inDelay(fx,y,fw,lh); auto d=std::to_string(s.autoSwitchSeconds); inDelay.value(d.c_str()); y+=row;
    L(y,lRet); Fl_Check_Button ckRet(fx,y,fw,lh); ckRet.value(s.returnOnJson?1:0); y+=row;
    L(y,lJson5); Fl_Check_Button ckJson5(fx,y,fw,lh); ckJson5.value(s.json5?1:0); y+=row;
    L(y,lFont); Fl_Int_Input inFont(fx,y,fw,lh); auto f=std::to_string(s.fontSize); inFont.value(f.c_str()); y+=row;
    L(y,lCols); Fl_Int_Input inCols(fx,y,fw,lh); auto c=std::to_string(s.ptyCols); inCols.value(c.c_str()); y+=row;

    L(y,lLang);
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
    y += langRow;

    Fl_Button btnCancel(fx-110,y,100,btnH,_("Cancel")); Fl_Button btnSave(fx,y,100,btnH,_("Save"));
    btnCancel.callback([](Fl_Widget*,void*w){((Fl_Window*)w)->hide();},&win);
    struct Ctx{Fl_Window* win; App* app; Fl_Int_Input *d,*f,*c; Fl_Check_Button *r,*j; Fl_Choice* lang; std::vector<std::string>* codes;};
    Ctx ctx{&win,&app,&inDelay,&inFont,&inCols,&ckRet,&ckJson5,&lang,&langCodes};
    btnSave.callback([](Fl_Widget*,void*u){
        auto* c=(Ctx*)u; sm::Settings ns=c->app->settings();
        ns.autoSwitchSeconds=std::max(0,atoi(c->d->value()));
        ns.returnOnJson=c->r->value()!=0;
        ns.json5=c->j->value()!=0;
        ns.fontSize=std::clamp(atoi(c->f->value()),8,30);
        ns.ptyCols=std::clamp(atoi(c->c->value()),40,250);
        int li = c->lang->value();
        if (li >= 0 && li < (int)c->codes->size()) ns.language = (*c->codes)[li];
        c->app->updateSettings(ns); c->win->hide();
    },&ctx);
    // La croix de la fenêtre (FL_CLOSE) a exactement le même effet que Annuler.
    win.callback([](Fl_Widget*,void*w){static_cast<Fl_Window*>(w)->hide();},&win);
    win.end(); win.set_modal(); win.show();
    while(win.shown()) Fl::wait();
}
} // namespace smui
