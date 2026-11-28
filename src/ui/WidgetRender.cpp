#include "ui/WidgetRender.h"
#include "i18n/I18n.h"
#include "ui/WindowLimits.h"
#include "core/Base64.h"
#include <FL/Fl_Box.H>
#include <FL/Fl_Button.H>
#include <FL/Fl_Input.H>
#include <FL/Fl_Secret_Input.H>
#include <FL/Fl_Check_Button.H>
#include <FL/Fl_Choice.H>
#include <FL/Fl_Progress.H>
#include <FL/Fl_Output.H>
#include <FL/Fl_Multiline_Output.H>
#include <FL/Fl_Table_Row.H>
#include <FL/Fl_SVG_Image.H>
#include <FL/Fl_PNG_Image.H>
#include <FL/Fl_Group.H>
#include <FL/fl_draw.H>
#include <FL/fl_ask.H>
#include <sstream>
#include <vector>

namespace smui {

struct BtnData { std::shared_ptr<sm::ButtonW> btn; ButtonCb cb; sm::SessionModel* model; };
static void btnCb(Fl_Widget*, void* u) {
    auto* d = (BtnData*)u;
    if (d->btn->confirm) {
        std::string msg = d->btn->confirm->empty() ? _("Confirm?") : *d->btn->confirm;
        if (fl_choice("%s", _("Cancel"), _("OK"), nullptr, msg.c_str()) != 1) return;
    }
    d->cb(d->btn);
}

static Fl_Image* decodeIcon(const sm::IconRef& icon, int sz) {
    try {
        if (icon.kind == sm::IconKind::PNG) {
            auto bytes = sm::Base64::decode(icon.data);
            if (bytes.empty()) return nullptr;
            auto* img = new Fl_PNG_Image(nullptr, bytes.data(), (int)bytes.size());
            if (img->fail()) { delete img; return nullptr; }
            Fl_Image* scaled = img->copy(sz, sz);
            delete img;
            return scaled;
        } else {
            std::string svg = icon.base64 ? std::string((char*)sm::Base64::decode(icon.data).data(), sm::Base64::decode(icon.data).size()) : icon.data;
            if (icon.base64) { auto b=sm::Base64::decode(icon.data); svg.assign((char*)b.data(), b.size()); }
            auto* img = new Fl_SVG_Image(nullptr, svg.c_str());
            if (img->fail()) { delete img; return nullptr; }
            img->resize(sz, sz);
            return img;
        }
    } catch (...) { return nullptr; }
}

class SimpleTable : public Fl_Table_Row {
public:
    std::vector<std::string> cols_;
    std::vector<std::vector<std::string>> rows_;
    SimpleTable(int X,int Y,int W,int H):Fl_Table_Row(X,Y,W,H){ end(); }
    void draw_cell(TableContext ctx, int R, int C, int X,int Y,int W,int H) override {
        if (ctx == CONTEXT_STARTPAGE) { fl_font(FL_HELVETICA, 12); }
        std::string s;
        if (ctx == CONTEXT_COL_HEADER) { if (C >= 0 && C < (int)cols_.size()) s = cols_[C]; }
        else if (ctx == CONTEXT_CELL) { if (R>=0 && R<(int)rows_.size() && C>=0 && C<(int)rows_[R].size()) s = rows_[R][C]; }
        else return;
        fl_push_clip(X,Y,W,H);
        fl_color(ctx==CONTEXT_COL_HEADER ? FL_LIGHT2 : windowBackground()); fl_rectf(X,Y,W,H);
        fl_color(FL_BLACK);
        if (ctx==CONTEXT_COL_HEADER) fl_font(FL_HELVETICA_BOLD,12); else fl_font(FL_HELVETICA,12);
        fl_draw(s.c_str(), X+4, Y, W-8, H, FL_ALIGN_LEFT);
        fl_color(dividerColor()); fl_rect(X,Y,W,H);
        fl_pop_clip();
    }
};

int renderScreen(Fl_Group* /*parent*/, const sm::Screen& screen, int x, int y, int W, ButtonCb onButton, sm::SessionModel& model, std::map<std::string,std::string>& values) {
    int curY = y;
    int pad = 8;
    int innerW = W - pad*2;
    // Carte sans fond blanc : elle reprend le fond gris clair de la fenêtre.
    // Le style définitif (bordure noire éventuelle en mode debug) est appliqué
    // par SessionWindow selon le mode courant.
    auto* card = new Fl_Group(x, curY, W, 10000);
    card->box(FL_NO_BOX);
    card->color(windowBackground());
    card->begin();
    curY += pad;

    if (screen.title || screen.icon) {
        int ix = x + pad;
        if (screen.icon) {
            Fl_Image* img = decodeIcon(*screen.icon, 28);
            if (img) { auto* ib=new Fl_Box(ix, curY, 32, 32); ib->image(img); ix += 36; }
        }
        if (screen.title) {
            auto* t = new Fl_Box(ix, curY, innerW - (ix - x - pad), 28);
            t->copy_label(screen.title->c_str());
            t->labelfont(FL_BOLD); t->labelsize(16); t->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
        }
        curY += 36;
    }

    // group consecutive buttons
    size_t i = 0;
    while (i < screen.widgets.size()) {
        auto w = screen.widgets[i];
        if (auto bw = std::dynamic_pointer_cast<sm::ButtonW>(w)) {
            // collect run
            std::vector<std::shared_ptr<sm::ButtonW>> run;
            while (i < screen.widgets.size()) { auto b2 = std::dynamic_pointer_cast<sm::ButtonW>(screen.widgets[i]); if(!b2) break; run.push_back(b2); i++; }
            int bx = x + pad;
            int rowH = 30;
            for (auto& b : run) {
                int bwid = std::max(80, (int)b->label.size() * 8 + 30);
                if (bx + bwid > x + W - pad) { bx = x + pad; curY += rowH + 6; }
                auto* btn = new Fl_Button(bx, curY, bwid, 28);
                btn->copy_label(b->label.c_str());
                if (b->style == "danger") btn->color(fl_rgb_color(200,60,60));
                else if (b->style == "secondary") btn->color(fl_rgb_color(220,220,230));
                auto* bd = new BtnData{b, onButton, &model};
                btn->callback(btnCb, bd);
                if (b->icon) { Fl_Image* img = decodeIcon(*b->icon, 18); if (img) { btn->image(img); btn->align(FL_ALIGN_IMAGE_NEXT_TO_TEXT); } }
                bx += bwid + 8;
            }
            curY += rowH + 8;
            continue;
        }

        if (auto tw = std::dynamic_pointer_cast<sm::TextW>(w)) {
            int h = 24;
            Fl_Font font = FL_HELVETICA; int sz = 13; Fl_Color col = FL_BLACK;
            if (tw->style=="title") { font=FL_HELVETICA_BOLD; sz=18; h=30; }
            else if (tw->style=="subtitle") { font=FL_HELVETICA_BOLD; sz=15; h=26; }
            else if (tw->style=="muted") { col=FL_DARK2; }
            else if (tw->style=="error") { col=fl_rgb_color(180,0,0); }
            else if (tw->style=="success") { col=fl_rgb_color(0,120,0); }
            else if (tw->style=="warning") { col=fl_rgb_color(160,90,0); }
            else if (tw->style=="code") { font=FL_COURIER; }
            auto* box = new Fl_Box(x+pad, curY, innerW, h);
            box->copy_label(tw->text.c_str());
            box->labelfont(font); box->labelsize(sz); box->labelcolor(col); box->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE|FL_ALIGN_WRAP);
            curY += h + 4;
        } else if (std::dynamic_pointer_cast<sm::DividerW>(w)) {
            auto* b = new Fl_Box(x+pad, curY+4, innerW, 2);
            b->box(FL_FLAT_BOX); b->color(dividerColor()); curY += 12;
        } else if (auto tb = std::dynamic_pointer_cast<sm::TableW>(w)) {
            int cols = std::max((int)tb->columns.size(), 0);
            for (auto& r:tb->rows) cols = std::max(cols,(int)r.size());
            if (cols < 1) cols = 1;
            int rowsN = (int)tb->rows.size();
            int th = std::min(300, 28 + rowsN * 24 + 28);
            auto* tbl = new SimpleTable(x+pad, curY, innerW, th);
            tbl->cols_ = tb->columns; tbl->rows_ = tb->rows;
            tbl->cols(cols); tbl->rows(rowsN);
            tbl->col_header(tb->columns.empty()?0:1); tbl->row_header(0);
            tbl->row_height_all(24);
            for (int c=0;c<cols;c++) tbl->col_width(c, std::max(80, innerW/cols));
            curY += th + 8;
        } else if (auto kv = std::dynamic_pointer_cast<sm::KvW>(w)) {
            for (auto& [k,vv] : kv->items) {
                auto* kbox = new Fl_Box(x+pad, curY, innerW/3, 22);
                kbox->copy_label(k.c_str());
                kbox->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE); kbox->labelcolor(FL_DARK2);
                auto* vbox = new Fl_Box(x+pad+innerW/3, curY, innerW*2/3, 22);
                vbox->copy_label(vv.c_str());
                vbox->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
                curY += 24;
            }
            curY += 4;
        } else if (auto iw = std::dynamic_pointer_cast<sm::InputW>(w)) {
            if (!iw->label.empty()) { auto* lb=new Fl_Box(x+pad, curY, innerW, 20); lb->copy_label(iw->label.c_str()); lb->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE); curY+=22; }
            Fl_Input* in = iw->secret ? (Fl_Input*)new Fl_Secret_Input(x+pad, curY, innerW, 28) : new Fl_Input(x+pad, curY, innerW, 28);
            std::string k = sm::Responses::valueKey(screen.id, iw->id);
            auto it = values.find(k); in->value(it!=values.end()?it->second.c_str():iw->defaultValue.c_str());
            struct ICtx{std::map<std::string,std::string>* v; std::string k; Fl_Input* in;};
            auto* ictx = new ICtx{&values,k,in};
            in->callback([](Fl_Widget*,void*u){ auto*c=(ICtx*)u; (*c->v)[c->k]=c->in->value(); }, ictx);
            in->when(FL_WHEN_CHANGED);
            curY += 34;
        } else if (auto sw = std::dynamic_pointer_cast<sm::SelectW>(w)) {
            if (!sw->label.empty()) { auto* lb=new Fl_Box(x+pad, curY, innerW, 20); lb->copy_label(sw->label.c_str()); lb->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE); curY+=22; }
            auto* ch = new Fl_Choice(x+pad, curY, innerW, 28);
            int sel=0, idx=0; std::string k = sm::Responses::valueKey(screen.id, sw->id);
            std::string cur = values.count(k)?values[k]:sw->effectiveDefault();
            for (auto& o : sw->options) { ch->add(o.label.c_str()); if (o.value == cur) sel=idx; idx++; }
            if (sw->options.size()) ch->value(sel);
            struct SCtx{std::map<std::string,std::string>* v; std::string k; Fl_Choice* ch; std::shared_ptr<sm::SelectW> sw;};
            auto* sctx = new SCtx{&values,k,ch,sw};
            ch->callback([](Fl_Widget*,void*u){ auto*c=(SCtx*)u; int i=c->ch->value(); if(i>=0 && i<(int)c->sw->options.size()) (*c->v)[c->k]=c->sw->options[i].value; }, sctx);
            curY += 34;
        } else if (auto cw = std::dynamic_pointer_cast<sm::CheckboxW>(w)) {
            auto* cbw = new Fl_Check_Button(x+pad, curY, innerW, 24);
            cbw->copy_label(cw->label.c_str());
            std::string k = sm::Responses::valueKey(screen.id, cw->id);
            bool val = cw->defaultValue; if(values.count(k)) val = values[k]=="true";
            cbw->value(val ? 1 : 0);
            struct CCtx{std::map<std::string,std::string>* v; std::string k; Fl_Check_Button* cb;};
            auto* cctx=new CCtx{&values,k,cbw};
            cbw->callback([](Fl_Widget*,void*u){ auto*c=(CCtx*)u; (*c->v)[c->k]=c->cb->value()?"true":"false"; }, cctx);
            curY += 30;
        } else if (auto pw = std::dynamic_pointer_cast<sm::ProgressW>(w)) {
            if (!pw->label.empty() || !pw->text.empty()) {
                std::string lbl = pw->label; if(!pw->text.empty()){ if(!lbl.empty()) lbl+=" - "; lbl+=pw->text; }
                auto* b=new Fl_Box(x+pad,curY,innerW,20); b->copy_label(lbl.c_str()); b->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE); curY+=22;
            }
            auto* pr = new Fl_Progress(x+pad, curY, innerW, 20);
            pr->minimum(0); pr->maximum(1);
            if (pw->fraction) pr->value(*pw->fraction); else { pr->value(0); }
            curY += 28;
        } else if (auto uw = std::dynamic_pointer_cast<sm::UnknownW>(w)) {
            std::string lbl = std::string(_("(unknown element: ")) + uw->type + ")";
            auto* b=new Fl_Box(x+pad,curY,innerW,22); b->copy_label(lbl.c_str()); b->labelcolor(FL_DARK2); b->align(FL_ALIGN_LEFT|FL_ALIGN_INSIDE);
            curY += 26;
        } else {
            curY += 4;
        }
        i++;
    }

    curY += pad;
    card->end();
    card->resizable(nullptr);
    card->size(W, curY - y);
    return curY - y;
}

} // namespace smui
