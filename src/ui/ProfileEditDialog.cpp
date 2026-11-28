#include "ui/ProfileEditDialog.h"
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

    Fl_Window win(520, 520, isNew ? "Nouvelle connexion" : "Modifier la connexion");
    int y=10, lh=28, lbl=140, fx=160, fw=340;
    auto addLbl=[&](int yy,const char* t){ auto* b=new Fl_Box(10,yy,lbl,lh,t); b->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE); };
    addLbl(y,"Nom"); Fl_Input inName(fx,y,fw,lh); inName.value(p.name.c_str()); y+=36;
    addLbl(y,"Hôte"); Fl_Input inHost(fx,y,fw,lh); inHost.value(p.host.c_str()); y+=36;
    addLbl(y,"Port"); Fl_Int_Input inPort(fx,y,fw,lh); auto ps=std::to_string(p.port); inPort.value(ps.c_str()); y+=36;
    addLbl(y,"Utilisateur"); Fl_Input inUser(fx,y,fw,lh); inUser.value(p.user.c_str()); y+=36;
    addLbl(y,"Auth"); Fl_Choice chAuth(fx,y,fw,lh); chAuth.add("Mot de passe"); chAuth.add("Clé privée"); chAuth.value(p.useKey?1:0); y+=36;
    addLbl(y,"Fichier clé"); Fl_Input inKey(fx,y,fw-90,lh); inKey.value(p.keyLabel.c_str()); inKey.deactivate();
    Fl_Button btnKey(fx+fw-85,y,85,lh,"Importer..."); y+=36;
    addLbl(y,"Commande démarrage"); Fl_Input inCmd(fx,y,fw,lh); inCmd.value(p.startCommand.c_str()); y+=36;
    addLbl(y,"Icône (emoji)"); Fl_Input inIcon(fx,y,fw,lh); inIcon.value(p.icon.c_str()); y+=36;
    addLbl(y,"Couleur icône (-1=auto)"); Fl_Int_Input inCol(fx,y,fw,lh); auto cs=std::to_string(p.iconColor); inCol.value(cs.c_str()); y+=50;

    std::string keyFile = p.keyFile;
    std::string keyLabel = p.keyLabel;
    std::string importedNow;

    // simpler: use static-less capture via userdata struct
    struct Ctx { ProfileEditDialog* dlg; std::string* keyFile; std::string* keyLabel; std::string* importedNow; Fl_Input* inKey; };
    Ctx ctx{this, &keyFile, &keyLabel, &importedNow, &inKey};
    btnKey.callback([](Fl_Widget*, void* u){
        auto* c=(Ctx*)u;
        const char* fn = fl_file_chooser("Importer une clé privée", "*", nullptr, 0);
        if (!fn) return;
        try {
            auto [kf, kl] = c->dlg->app.store().importKeyFile(fn);
            if (!c->importedNow->empty()) c->dlg->app.store().deleteKey(*c->importedNow);
            *c->importedNow = kf; *c->keyFile = kf; *c->keyLabel = kl;
            c->inKey->value(kl.c_str());
        } catch (const std::exception& e) { fl_alert("Erreur: %s", e.what()); }
    }, &ctx);

    Fl_Button btnCancel(fx, y, 100, 30, "Annuler");
    Fl_Button btnSave(fx+110, y, 100, 30, "Enregistrer");
    bool saved = false;
    btnCancel.callback([](Fl_Widget*, void* w){ ((Fl_Window*)w)->hide(); }, &win);
    struct SaveCtx { Fl_Window* win; bool* saved; ProfileEditDialog* dlg; sm::Profile orig; bool isNew;
        Fl_Input *n,*h,*u,*cmd,*ic; Fl_Int_Input *port,*col; Fl_Choice* auth; std::string* keyFile; std::string* keyLabel; std::string* importedNow; };
    SaveCtx sc{&win,&saved,this,p,isNew,&inName,&inHost,&inUser,&inCmd,&inIcon,&inPort,&inCol,&chAuth,&keyFile,&keyLabel,&importedNow};
    btnSave.callback([](Fl_Widget*, void* u){
        auto* c=(SaveCtx*)u;
        std::string host = c->h->value(); std::string user = c->u->value();
        int port = atoi(c->port->value());
        if (host.empty() || user.empty() || port < 1 || port > 65535) { fl_alert("Hôte, utilisateur et port (1-65535) requis."); return; }
        bool useKey = c->auth->value() == 1;
        if (useKey && c->keyFile->empty()) { fl_alert("Importez une clé privée."); return; }
        sm::Profile np = c->orig;
        np.name = c->n->value(); np.host = host; np.port = port; np.user = user; np.useKey = useKey;
        np.keyFile = useKey ? *c->keyFile : ""; np.keyLabel = useKey ? *c->keyLabel : "";
        np.startCommand = c->cmd->value(); np.icon = sm::IconStyle::sanitize(c->ic->value());
        np.iconColor = atoi(c->col->value());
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

    win.end();
    win.set_modal();
    win.show();
    while (win.shown()) Fl::wait();
    if (!saved && !importedNow.empty()) app.store().deleteKey(importedNow);
    return saved;
}

} // namespace smui
