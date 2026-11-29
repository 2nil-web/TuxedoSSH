#include "ui/ProfileEditDialog.h"
#include "i18n/I18n.h"
#include "core/KeyFormat.h"
#include "core/IconStyle.h"
#include <FL/Fl_Window.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Int_Input.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Box.H>
#include <FL/Fl_File_Chooser.H>
#include <FL/fl_ask.H>
#include <FL/fl_draw.H>
#include <algorithm>
#include <random>

namespace smui {

static std::string genId() {
    static std::mt19937_64 rng{std::random_device{}()};
    static const char* hex="0123456789abcdef"; std::string s(32,'0'); for(int i=0;i<32;i++) s[i]=hex[rng()%16]; return s;
}

ProfileEditDialog::ProfileEditDialog(App& app, std::string id) : app(app), id(std::move(id)) {}

bool ProfileEditDialog::show() {
    sm::Profile p;
    bool isNew = id.empty();
    if (!isNew) {
        for (auto& x : app.profiles()) if (x.id == id) { p = x; break; }
    } else {
        p.id = genId(); p.port = 22;
    }

    // Largeur des libellés mesurée sur la locale courante : une colonne fixe déborde sur les champs
    // dans certaines traductions (par exemple « Commande de démarrage » ou « Accepter JSON5… »).
    const char* lName=_("Name"); const char* lHost=_("Host"); const char* lPort=_("Port");
    const char* lUser=_("User"); const char* lAuth=_("Auth"); const char* lKey=_("Key file");
    const char* lCmd=_("Startup command"); const char* lIcon=_("Icon (emoji)");
    const char* lCol=_("Icon color (-1=auto)"); const char* lJson5=_("Accept JSON5 in server blocks");
    const char* labels[]={lName,lHost,lPort,lUser,lAuth,lKey,lCmd,lIcon,lCol,lJson5};
    const int lh=28, fw=340, gap=16, margin=10, row=36, lastRow=50, btnH=30;
    const int winH = margin + 9*row + lastRow + btnH + margin;
    const int oldFont=fl_font(), oldSize=fl_size();
    fl_font(FL_HELVETICA,13);
    int lbl=0;
    for (const char* t : labels) lbl=std::max(lbl,(int)fl_width(t));
    fl_font(oldFont,oldSize);
    const int fx=margin+lbl+gap;
    Fl_Window win(std::max(520,fx+fw+margin), winH, isNew ? _("New connection") : _("Edit connection"));
    int y=margin;
    auto addLbl=[&](int yy,const char* t){ auto* b=new Fl_Box(margin,yy,fx-margin,lh,t); b->labelfont(FL_HELVETICA); b->labelsize(13); b->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE); };
    addLbl(y,lName); Fl_Input inName(fx,y,fw,lh); inName.value(p.name.c_str()); y+=row;
    addLbl(y,lHost); Fl_Input inHost(fx,y,fw,lh); inHost.value(p.host.c_str()); y+=row;
    addLbl(y,lPort); Fl_Int_Input inPort(fx,y,fw,lh); auto ps=std::to_string(p.port); inPort.value(ps.c_str()); y+=row;
    addLbl(y,lUser); Fl_Input inUser(fx,y,fw,lh); inUser.value(p.user.c_str()); y+=row;
    addLbl(y,lAuth); Fl_Choice chAuth(fx,y,fw,lh); chAuth.add(_("Password")); chAuth.add(_("Private key")); chAuth.value(p.useKey?1:0); y+=row;
    addLbl(y,lKey); Fl_Input inKey(fx,y,fw-90,lh); inKey.value(p.keyLabel.c_str()); inKey.deactivate();
    Fl_Button btnKey(fx+fw-85,y,85,lh,_("Import...")); y+=row;
    addLbl(y,lCmd); Fl_Input inCmd(fx,y,fw,lh); inCmd.value(p.startCommand.c_str()); y+=row;
    addLbl(y,lIcon); Fl_Input inIcon(fx,y,fw,lh); inIcon.value(p.icon.c_str()); y+=row;
    addLbl(y,lCol); Fl_Int_Input inCol(fx,y,fw,lh); auto cs=std::to_string(p.iconColor); inCol.value(cs.c_str()); y+=row;
    addLbl(y,lJson5); Fl_Choice chJson5(fx,y,fw,lh);
    chJson5.add(_("Use general setting")); chJson5.add(_("Enable JSON5")); chJson5.add(_("Strict JSON"));
    chJson5.value(!p.json5.has_value() ? 0 : (*p.json5 ? 1 : 2)); y+=lastRow;

    std::string keyFile = p.keyFile;
    std::string keyLabel = p.keyLabel;
    std::string importedNow;

    // simpler: use static-less capture via userdata struct
    struct Ctx { ProfileEditDialog* dlg; std::string* keyFile; std::string* keyLabel; std::string* importedNow; Fl_Input* inKey; };
    Ctx ctx{this, &keyFile, &keyLabel, &importedNow, &inKey};
    btnKey.callback([](Fl_Widget*, void* u){
        auto* c=(Ctx*)u;
        const char* fn = fl_file_chooser(_("Import a private key"), "*", nullptr, 0);
        if (!fn) return;
        try {
            auto [kf, kl] = c->dlg->app.store().importKeyFile(fn);
            if (!c->importedNow->empty()) c->dlg->app.store().deleteKey(*c->importedNow);
            *c->importedNow = kf; *c->keyFile = kf; *c->keyLabel = kl;
            c->inKey->value(kl.c_str());
        } catch (const std::exception& e) { fl_alert(_("Error: %s"), e.what()); }
    }, &ctx);

    Fl_Button btnCancel(fx, y, 100, btnH, _("Cancel"));
    Fl_Button btnSave(fx+110, y, 100, btnH, _("Save"));
    bool saved = false;
    btnCancel.callback([](Fl_Widget*, void* w){ ((Fl_Window*)w)->hide(); }, &win);
    struct SaveCtx { Fl_Window* win; bool* saved; ProfileEditDialog* dlg; sm::Profile orig; bool isNew;
        Fl_Input *n,*h,*u,*cmd,*ic; Fl_Int_Input *port,*col; Fl_Choice *auth,*json5; std::string* keyFile; std::string* keyLabel; std::string* importedNow; };
    SaveCtx sc{&win,&saved,this,p,isNew,&inName,&inHost,&inUser,&inCmd,&inIcon,&inPort,&inCol,&chAuth,&chJson5,&keyFile,&keyLabel,&importedNow};
    btnSave.callback([](Fl_Widget*, void* u){
        auto* c=(SaveCtx*)u;
        std::string host = c->h->value(); std::string user = c->u->value();
        int port = atoi(c->port->value());
        if (host.empty() || user.empty() || port < 1 || port > 65535) { fl_alert(_("Host, user and port (1-65535) are required.")); return; }
        bool useKey = c->auth->value() == 1;
        if (useKey && c->keyFile->empty()) { fl_alert(_("Import a private key first.")); return; }
        sm::Profile np = c->orig;
        np.name = c->n->value(); np.host = host; np.port = port; np.user = user; np.useKey = useKey;
        np.keyFile = useKey ? *c->keyFile : ""; np.keyLabel = useKey ? *c->keyLabel : "";
        np.startCommand = c->cmd->value(); np.icon = sm::IconStyle::sanitize(c->ic->value());
        np.iconColor = atoi(c->col->value());
        const int j = c->json5->value();
        np.json5 = (j == 1) ? std::optional<bool>(true) : (j == 2) ? std::optional<bool>(false) : std::nullopt;
        std::string prevKey = c->orig.keyFile;
        // save through app
        auto profiles = c->dlg->app.profiles();
        bool found=false; for (auto& x:profiles) if (x.id==np.id){x=np;found=true;break;} if(!found) profiles.push_back(np);
        c->dlg->app.store().saveProfiles(profiles);
        c->dlg->app.reloadProfiles();
        if (!prevKey.empty() && prevKey != np.keyFile) c->dlg->app.store().deleteKey(prevKey);
        if (!useKey && !c->importedNow->empty()) c->dlg->app.store().deleteKey(*c->importedNow);
        *c->importedNow = ""; // consumed
        *c->saved = true;
        c->win->hide();
    }, &sc);

    // La croix de la fenêtre (FL_CLOSE) a exactement le même effet que Annuler.
    win.callback([](Fl_Widget*, void* w){ static_cast<Fl_Window*>(w)->hide(); }, &win);
    win.end();
    win.set_modal();
    win.show();
    while (win.shown()) Fl::wait();
    if (!saved && !importedNow.empty()) app.store().deleteKey(importedNow);
    return saved;
}

} // namespace smui
