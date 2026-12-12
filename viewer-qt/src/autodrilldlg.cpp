#include "autodrilldlg.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QDialog>
#include "icons.h"
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QRegularExpression>
#include <QTabWidget>
#include <cmath>
#include <cstdio>

extern "C" double cam_tool_tip_length(double dia, double ang);
/* CDrillTip (mcmill FUN_18008fb10, mcmillres dialog 184 "Drill tip compensation") as Auto Drill opens it (decomp/mcmill_all.c: FUN_180019d00 l.19360 finish,
   FUN_18001a950 l.19814 pre-drill): mode +0x4e28 = 0 (FUN_18008fe80): Tool diameter, Tip length and Tip angle 0, Tip angle greyed; the breakthrough amount in and, on OK, out
   (its OnOK l.96060: only +0x3020 is taken back). A diameter typed recomputes the tip length (FUN_18008ff50 / ff90: tool_tip_length(diameter, angle)). */
static bool drillTip(QWidget *parent, double *bt) {
    QDialog d(parent); d.setWindowTitle("Drill tip compensation");
    auto R = [&](int x, int y, int w, int h) { return chainDu(&d, x, y, w, h); };
    auto *fr = new QLabel(&d); fr->setGeometry(R(10, 7, 135, 126)); fr->setFrameShape(QFrame::Box);   /* the frame -1 and the picture button 1346 (bitmap 0x9f) */
    if (Icons::hasImage("mcmillres_BMP_159")) { QPixmap px = Icons::image("mcmillres_BMP_159"); auto *pic = new QLabel(&d); pic->setGeometry(R(12, 12, 131, 118)); pic->setPixmap(px); pic->setAlignment(Qt::AlignCenter); }
    auto lab = [&](const char *t, QRect r) { auto *l = new QLabel(t, &d); l->setGeometry(r); l->setWordWrap(true); };
    auto ed = [&](QRect r, double v) { auto *e = new QLineEdit(QString::number(v, 'g', 10), &d); e->setGeometry(r); return e; };
    lab("Tool diameter", R(148, 29, 48, 8)); auto *dia = ed(R(200, 29, 40, 14), 0);
    lab("Breakthrough amount", R(150, 52, 47, 18)); auto *b = ed(R(200, 54, 40, 14), *bt); b->setObjectName("breakthrough");
    lab("Tip length", R(148, 102, 46, 8)); auto *len = ed(R(200, 102, 40, 14), 0);
    lab("Tip angle", R(148, 118, 48, 8)); auto *ang = ed(R(200, 116, 40, 14), 0); ang->setEnabled(false);
    QObject::connect(dia, &QLineEdit::editingFinished, &d, [=] { len->setText(QString::number(cam_tool_tip_length(dia->text().toDouble(), ang->text().toDouble()), 'g', 10)); });
    auto *ok = new QPushButton("OK", &d), *cancel = new QPushButton("Cancel", &d), *help = new QPushButton("Help", &d);
    ok->setGeometry(R(123, 143, 36, 18)); cancel->setGeometry(R(163, 143, 36, 18)); help->setGeometry(R(203, 143, 36, 18)); help->setEnabled(false); ok->setDefault(true);
    QObject::connect(ok, &QPushButton::clicked, &d, &QDialog::accept); QObject::connect(cancel, &QPushButton::clicked, &d, &QDialog::reject);
    d.setFixedSize(R(0, 0, 245, 164).size());
    if (d.exec() != QDialog::Accepted) return false;
    bool okv; double v = b->text().toDouble(&okv); if (okv) *bt = v;
    return true;
}
static const char *const NP = "Not ported: the operations are made with their defaults here";
AutoDrillDialog::AutoDrillDialog(QWidget *parent) : FloatDlg("Automatic Arc Drilling", parent) {   /* mcmillres 2525 */
    setObjectName("autodrill");
    auto R = [this](int x, int y, int w, int h) { return chainDu(this, x * 5 / 4, y, w * 5 / 4, h); };   /* wider than the template: the text needs it here */
    auto *tabs = new QTabWidget(body()); tabs->setObjectName("autodrilltabs");
    QWidget *pg[4]; const char *TT[4] = { "Tool Parameters", "Depths, Group and Library", "Custom Drill Parameters", "Pre-drilling" };   /* 2314, 2372, 1747, 2373 */
    for (int i = 0; i < 4; i++) { pg[i] = new QWidget; tabs->addTab(pg[i], TT[i]); }
    tabs->setGeometry(R(4, 4, 376, 224));
    QWidget *p = pg[0];
    auto grp = [&](const char *t, QRect r) { auto *g = new QGroupBox(t, p); g->setGeometry(r); g->lower(); };
    auto lab = [&](const char *t, QRect r) { auto *l = new QLabel(t, p); l->setGeometry(r); return l; };
    auto grey = [](QWidget *w, const char *tip) { w->setEnabled(false); w->setToolTip(tip); };
    auto chk = [&](const char *t, QRect r, int *v) { auto *x = new QCheckBox(t, p); x->setGeometry(r);
        if (v) { connect(x, &QCheckBox::toggled, this, [this, v](bool on) { if (filling_) return; *v = on; ad_norm(); refresh(); }); fill_.push_back([x, v] { x->setChecked(*v != 0); }); }
        return x; };
    auto rad = [&](const char *t, QRect r, QButtonGroup *g, int *v, int to) { auto *x = new QRadioButton(t, p); x->setGeometry(r); g->addButton(x);
        connect(x, &QRadioButton::toggled, this, [this, v, to](bool on) { if (filling_ || !on) return; *v = to; ad_norm(); refresh(); }); fill_.push_back([x, v, to] { if (*v == to) x->setChecked(true); }); return x; };
    auto btn = [&](const char *t, QRect r) { auto *x = new QPushButton(t, p); x->setGeometry(r); x->setAutoDefault(false); return x; };
    auto num = [&](QRect r, double *v, bool neg = false) { auto *x = new QLineEdit(p); x->setGeometry(r);   /* NEG: shown positive (1097) */
        connect(x, &QLineEdit::editingFinished, this, [this, x, v, neg] { if (filling_) return; bool ok; double d = x->text().toDouble(&ok); if (ok) *v = neg ? -std::fabs(d) : d; ad_norm(); refresh(); });
        fill_.push_back([x, v, neg] { if (!x->hasFocus()) x->setText(QString::number(neg ? -*v : *v, 'g', 10)); }); return x; };
    auto onlyIf = [this](QWidget *w, std::function<bool()> f) { fill_.push_back([w, f] { w->setEnabled(f()); }); };
    /* ---- 543 Tool Parameters */
    grp("Parameters", R(6, 8, 154, 74)); lab("Finish tool type", R(12, 24, 64, 10));
    auto *ft = new QComboBox(p); ft->setObjectName("finish"); ft->setGeometry(R(78, 21, 76, 14));
    ft->addItems({ "Drill", "Tap RH Coarse", "Tap RH Fine", "Tap LH Coarse", "Tap LH Fine", "Reamer", "Boring Bar", "End Mill - Flat" });   /* FUN_1800150c0 l.16205-16236 (decomp/mcmill_all.c): mcmillres 2302, 2310..2313, 2305, 2309, 2308 */
    connect(ft, qOverload<int>(&QComboBox::activated), this, [this](int i) { ad_o.finish = i; ad_norm(); refresh(); });
    fill_.push_back([ft] { ft->setCurrentIndex(ad_o.finish); });
    lab("Create arcs on selected points", R(12, 40, 102, 12)); num(R(114, 40, 40, 12), &ad_o.arc_dia);   /* enabled for a new Auto Drill (FUN_18000dd10 l.11345: sheet +0x2ec0) */
    chk("Suppress 'Accept closest matching tool' prompts", R(12, 58, 146, 18), &ad_o.nowarn);
    grp("Spot drilling operation", R(6, 86, 154, 90)); chk("Generate spot drilling operation", R(12, 104, 142, 10), &ad_o.spot);
    auto *l1 = lab("Maximum tool depth", R(12, 122, 100, 8)); auto *e1 = num(R(114, 120, 40, 12), &ad_o.spot_max, true);
    onlyIf(l1, [] { return ad_o.spot != 0; }); onlyIf(e1, [] { return ad_o.spot != 0; });
    lab("Default spot drill diameter", R(12, 138, 100, 8)); num(R(114, 136, 40, 12), &ad_o.spot_dia);
    grey(btn("Select default spot drill...", R(12, 154, 142, 14)), "Not ported: type the diameter of a spot drill of the part or the library");
    grp("Chamfering with the spot drill", R(168, 8, 194, 74)); auto *g0 = new QButtonGroup(this);
    rad("None", R(174, 22, 184, 10), g0, &ad_o.chamfer, 0);
    auto *c1 = rad("Add depth to spot drilling operation", R(174, 36, 184, 10), g0, &ad_o.chamfer, 1); onlyIf(c1, [] { return ad_o.spot != 0; });
    rad("Make separate operation", R(174, 50, 184, 10), g0, &ad_o.chamfer, 2);
    auto *l2 = lab("Chamfer size", R(174, 66, 58, 8)); auto *e2 = num(R(236, 64, 40, 12), &ad_o.chamfer_size);
    onlyIf(l2, [] { return ad_o.chamfer > 0; }); onlyIf(e2, [] { return ad_o.chamfer > 0; });
    lab("Comment", R(168, 92, 134, 8)); auto *cm = new QPlainTextEdit(p); cm->setGeometry(R(168, 104, 194, 33));
    connect(cm, &QPlainTextEdit::textChanged, this, [this, cm] { if (!filling_) snprintf(ad_s.comment, sizeof ad_s.comment, "%s", cm->toPlainText().left(0x77).toUtf8().constData()); });
    fill_.push_back([cm] { QString t = QString::fromUtf8(ad_s.comment); if (!cm->hasFocus() && cm->toPlainText() != t) cm->setPlainText(t); });
    struct { const char *t; int x, y; } BB[] = { { "Home pos...", 180, 144 }, { "Rotary axis...", 180, 162 }, { "Ref point...", 246, 144 }, { "Planes...", 246, 162 }, { "Misc. values...", 312, 144 } };
    for (auto &b : BB) grey(btn(b.t, R(b.x, b.y, 50, 14)), NP);
    /* ---- 545 Depths, Group and Library: the Linking rows of the temporary op */
    p = pg[1];
    struct { int id; const char *t; int y; } RW[] = { { LK_CLR, "Clearance...", 10 }, { LK_RET, "Retract...", 64 }, { LK_TOP, "Top of stock...", 94 }, { LK_DEP, "Depth...", 124 } };
    auto row = [](int id, LkRow *o) { LkRow r[5]; int n = ad_rows(r); for (int i = 0; i < n; i++) if (r[i].id == id) { *o = r[i]; return true; } return false; };
    for (auto &w : RW) {
        int id = w.id; grey(btn(w.t, R(129, w.y, 63, 14)), "Not ported here: type the value");
        auto *e = new QLineEdit(p); e->setGeometry(R(197, w.y, 40, 14));
        connect(e, &QLineEdit::editingFinished, this, [this, e, id] { if (filling_) return; bool ok; double d = e->text().toDouble(&ok); if (ok) ad_row_set(id, LK_VAL, d); refresh(); });
        auto *g = new QButtonGroup(this); auto *a = new QRadioButton("Absolute", p), *n = new QRadioButton("Incremental", p); g->addButton(a); g->addButton(n);
        a->setGeometry(R(129, w.y + 17, 46, 10)); n->setGeometry(R(177, w.y + 17, 61, 10));
        connect(n, &QRadioButton::toggled, this, [this, id](bool on) { if (filling_) return; ad_row_set(id, LK_INC, on); refresh(); });
        fill_.push_back([=] { LkRow o; if (!row(id, &o)) return; if (!e->hasFocus()) e->setText(QString::number(o.shown, 'g', 10)); (o.inc ? n : a)->setChecked(true);
            e->setEnabled(o.live); a->setEnabled(o.live); n->setEnabled(o.live); });
    }
    auto *co = new QCheckBox(p); co->setGeometry(R(116, 13, 10, 10)); connect(co, &QCheckBox::toggled, this, [this](bool on) { if (filling_) return; ad_row_set(LK_CLR, LK_ON, on); refresh(); });
    auto *ce = new QCheckBox("Use clearance only at the\nstart and end of operation", p); ce->setGeometry(R(129, 40, 113, 18)); connect(ce, &QCheckBox::toggled, this, [this](bool on) { if (filling_) return; ad_clr_end(on); refresh(); });
    fill_.push_back([=] { const OpHFlags *h = ad_hflags(); co->setChecked(h->clr_on); ce->setChecked(h->clr_end); ce->setEnabled(h->clr_on); });
    auto *g1 = new QButtonGroup(this); auto inc = [] { return ad_hflags()->dep_inc != 0; };
    onlyIf(rad("From top arc", R(177, 154, 64, 10), g1, &ad_o.keep_top, 1), inc); onlyIf(rad("From bottom arc", R(177, 166, 64, 10), g1, &ad_o.keep_top, 0), inc);
    auto tip = [&](int x, int y, int *on, double *bt) {     /* 1337 + 1950: the tip comp's breakthrough amount (FUN_180019d00: dialog 184) */
        chk("", R(x, y + 3, 10, 10), on); auto *b = btn("Tip comp...", R(x + 15, y, 53, 14)); fill_.push_back([b, on] { b->setEnabled(*on != 0); });
        connect(b, &QPushButton::clicked, this, [this, bt] { drillTip(this, bt); }); };
    tip(20, 160, &ad_o.fin_tip, &ad_o.fin_bt);
    grp("Drill group and type", R(246, 6, 114, 112));
    { auto *a3 = new QRadioButton("3 axis", p); a3->setGeometry(R(254, 36, 98, 10)); a3->setChecked(true); auto *a5 = new QRadioButton("5 axis", p); a5->setGeometry(R(254, 102, 98, 10)); grey(a5, "Not ported");
      auto *gg = new QButtonGroup(this); gg->addButton(a3); gg->addButton(a5);
      auto *av = new QCheckBox("Use arc views", p); av->setGeometry(R(266, 50, 86, 10)); grey(av, "Not ported: the arcs of the Tplane's view are drilled");
      auto *gs = new QButtonGroup(this); const char *S[3] = { "No sorting or grouping", "Sort by plane", "Group by plane" };
      for (int i = 0; i < 3; i++) { auto *x = new QRadioButton(S[i], p); x->setGeometry(R(266, 64 + 12 * i, 90, 10)); gs->addButton(x); if (!i) x->setChecked(true); else grey(x, "Not ported: needs arc views"); } }
    grp("Tool library", R(246, 124, 114, 52)); auto *ll = lab("", R(254, 138, 100, 14)); fill_.push_back([ll] { ll->setText(tlib_ok ? QString::fromUtf8(tlib.path).section(QRegularExpression("[/\\\\]"), -1) : QString("(no library)")); });
    ll->setToolTip("The library open in the Tool Manager, else the machine group's; Select... is not ported here");
    lab("Diameter match tol", R(250, 160, 64, 8)); num(R(316, 158, 40, 12), &ad_o.dia_tol);
    /* ---- 398 */
    p = pg[2]; chk("Apply custom drill parameters", R(8, 10, 154, 10), &ad_s.cust_on);
    for (int i = 0; i < 10; i++) { int x = i < 5 ? 8 : 162, y = 30 + 18 * (i % 5); lab(QString("Parameter #%1").arg(i + 1).toUtf8().constData(), R(x, y + 2, 98, 8));
        onlyIf(num(R(x + 105, y, 40, 14), &ad_s.cust[i]), [] { return ad_s.cust_on != 0; }); }
    /* ---- 548 */
    p = pg[3]; grp("Pre-Drill operations", R(6, 8, 200, 98)); chk("Generate pre-drill operations", R(12, 22, 188, 10), &ad_o.pre);
    auto on = [] { return ad_o.pre != 0; };
    lab("Minimum pre-drill diameter", R(12, 38, 146, 8)); onlyIf(num(R(160, 36, 40, 12), &ad_o.pre_min), on);
    lab("Pre-drill diameter increment", R(12, 54, 146, 8)); onlyIf(num(R(160, 52, 40, 12), &ad_o.pre_inc), on);
    onlyIf(chk("Stock per side remaining for finish tool", R(12, 68, 146, 12), &ad_o.pre_stock_on), [] { return ad_o.pre && !ad_is_tap(); });
    onlyIf(num(R(160, 68, 40, 12), &ad_o.pre_stock), [] { return ad_o.pre && ad_o.pre_stock_on; });
    tip(12, 86, &ad_o.pre_tip, &ad_o.pre_bt);
    p = body();
    auto *ok = btn("OK", R(262, 234, 36, 18)), *cancel = btn("Cancel", R(301, 234, 36, 18)), *help = btn("Help", R(340, 234, 36, 18));
    help->setEnabled(false); ok->setObjectName("ok"); cancel->setObjectName("cancel");
    setBodySize(R(0, 0, 384, 258).size()); setClosable(true);
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { autodrill_cancel(); }); });
    connect(cancel, &QPushButton::clicked, this, [this] { run([] { autodrill_cancel(); }); });
    connect(ok, &QPushButton::clicked, this, [this] { ok_(); });
}
void AutoDrillDialog::ok_() { if (QWidget *f = focusWidget()) f->clearFocus(); run([] { autodrill_ok(); }); }   /* the edit being typed in is taken first */
void AutoDrillDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); emit changed(); }
void AutoDrillDialog::refresh() {
    if (!show_autodrill) return;
    if (ad_tab >= 0) { if (auto *t = findChild<QTabWidget *>()) t->setCurrentIndex(ad_tab); ad_tab = -1; }   /* tests (adtab) */
    filling_ = true; for (auto &f : fill_) f(); filling_ = false;
}
