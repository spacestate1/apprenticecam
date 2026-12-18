#include "lfacedlg.h"
#include "bpdlg.h"
#include "textfit.h"
#include <QTabBar>
#include "ltooldlg.h"
#include <QTableWidget>
#include <QHeaderView>
#include <QLineEdit>
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QRadioButton>
#include <QComboBox>
#include <QGroupBox>
#include <QTextEdit>
#include <QFrame>
#include <string>
#include <cstdio>
#include <cstring>


/* the sheet (CLTpSheet): the tab strip (the tool page's tab text = mclatheres 2093 "Toolpath parameters", the Face page's = its
   template title "Face Parameters"), the page (the larger template, 455 x 317 du), OK / Cancel (the property sheet's; Help and
   the sheet's own caption NOT DECODED: the caption is the op type's name) */
/* the Finish sheet: the tool page 2452 (450 x 285 du) and the Finish page 2454 (450 x 302), the tab text of the Finish page its template title
   "Finish Parameters"; the Plunge Cut Parameters dialog (2456, 337 x 305 du, modal over the sheet) as page 2 in the page area */
/* the Rough sheet: the tool page 2505 (450 x 300 du) and the Rough page 2455 (450 x 311), its tab text the template title "Rough Parameters"; the
   Plunge Cut Parameters dialog as on the Finish sheet */
/* the Drill sheet: the tool page 2452 (450 x 285 du), the Drill page 2453 and the custom parameters page 2471 (450 x 234 each); the tab texts of the
   last two follow the cycle (core_ui lface_tab_text: CLTpSheet::InitTabPages / CLDrillProp::OnSelchangeCycleCombo) */
/* the Cutoff sheet: the tool page 2452 (450 x 285 du) and the Cutoff page 2462 (461 x 259), its tab text mclatheres 2102 "Cutoff parameters"
   (CLTpSheet case 0x43) */
/* the Thread sheet: the tool page 2452 (450 x 285 du), the Thread shape page 2457 and the Thread cut page 2458 (450 x 234 each), their tab texts
   mclatheres 2105 / 2107 (CLTpSheet case 0x3f) */
/* the Groove sheet: the tool page 3911 (455 x 317 du), the Groove Shape / Rough / Finish pages 2467 / 2468 / 2469 (450 x 250, 455 x 326, 455 x 297) in
   the largest page area; tab texts mclatheres 2109 / 2113 / 2116 (core_ui lface_tab_text). The Grooving Options dialog 2476 (356 x 94 du) is an
   instance of its own (LGRVOPT: LF_GRVOPT's radios / buttons, no tabs) */
LfaceDialog::LfaceDialog(QWidget *parent, int opcode) : FloatDlg(opcode == LGRVOPT ? "Grooving Options" : opcode == 0x3c ? "Lathe Rough" : opcode == 0x3d ? "Lathe Finish" : opcode == 0x40 ? "Lathe Drill" : opcode == 0x43 ? "Lathe Cutoff" : opcode == 0x3f ? "Lathe Thread" : opcode == 0x44 ? "Lathe Groove" : opcode == 0x41 ? "Lathe Point" : opcode == 0xca ? "Lathe Canned Rough" : "Lathe Face", parent), opcode_(opcode) {
    setObjectName(opcode == LGRVOPT ? "lgrvopt" : opcode == 0x3c ? "lrough" : opcode == 0x3d ? "lfinish" : opcode == 0x40 ? "ldrill" : opcode == 0x43 ? "lcutoff" : opcode == 0x3f ? "lthread" : opcode == 0x44 ? "lgroove" : opcode == 0x41 ? "lpoint" : opcode == 0xca ? "lcanrough" : "lface");
    if (opcode == LGRVOPT) {
        QRect pg = chainDu(this, 0, 0, 356, 94);
        setBodySize(QSize(pg.width() + 8, pg.height() + 8));
        QWidget *b = body(); page_[0] = new QWidget(b); page_[0]->setGeometry(4, 4, pg.width(), pg.height());
        for (const LfCtl *c = LF_GRVOPT; c->text; c++) {
            QRect r = chainDu(this, c->x, c->y, c->w, c->h); QString t = QString::fromUtf8(c->text); QWidget *w = nullptr;
            if (c->role == LFR_GROUP) { auto *g = new QGroupBox(t, page_[0]); g->setGeometry(r); g->lower(); w = g; }
            else if (c->role == LFR_GRV_RADIO) { auto *x = new QRadioButton(t, page_[0]); x->setGeometry(r); x->setAutoExclusive(false);
                connect(x, &QRadioButton::clicked, this, [this, c] { if (filling_) return; run([c] { lgo_set(c, "1"); }); }); w = x; }
            else { auto *pb = new QPushButton(QString(t).replace("&", ""), page_[0]); pb->setGeometry(r);
                connect(pb, &QPushButton::clicked, this, [this, c] { run([c] { lgo_set(c, "1"); }); }); w = pb; }
            ctls_.push_back({ c, w });
        }
        connect(this, &FloatDlg::closeClicked, this, [this] { run([] { lgo_close(); }); });
        bp_widget_font(this);
        return;
    }
    const LfCtl *tbl = lface_ctls_of(opcode);
    QRect pg = opcode == 0x44 ? chainDu(this, 0, 0, 455, 326) : opcode == 0x3c ? chainDu(this, 0, 0, 450, 311) : opcode == 0x3d ? chainDu(this, 0, 0, 450, 302) : (opcode == 0x40 || opcode == 0x3f) ? chainDu(this, 0, 0, 450, 285) : opcode == 0x43 ? chainDu(this, 0, 0, 461, 285) : chainDu(this, 0, 0, 455, 317);
    int tabH = 26, btnH = chainDu(this, 0, 0, 36, 18).height();
    setBodySize(QSize(pg.width() + 8, tabH + pg.height() + btnH + 16));
    QWidget *b = body();
    tabs_ = new QTabBar(b); tabs_->addTab("Toolpath parameters"); if (opcode != 0x41) tabs_->addTab(opcode == 0x3c ? "Rough Parameters" : opcode == 0x3d ? "Finish Parameters" : "Face Parameters"); tabs_->setGeometry(4, 2, pg.width(), tabH);
    if (opcode == 0x40 || opcode == 0x3f || opcode == 0x44) tabs_->addTab("");
    if (opcode == 0x44) tabs_->addTab("");
    connect(tabs_, &QTabBar::currentChanged, this, [this](int i) { if (filling_) return; run([i] { lface_set_page(i); }); });
    for (int k = 0; k < (opcode == 0x43 ? 5 : opcode == 0x44 ? 4 : opcode != 0x42 ? 3 : 2); k++) { page_[k] = new QWidget(b); page_[k]->setGeometry(4, tabH + 2, pg.width(), pg.height()); }
    for (const LfCtl *c = tbl; c->text; c++) {
        QWidget *p = page_[c->page];
        QRect r = chainDu(this, c->x, c->y, c->w, c->h);
        QString t = QString::fromUtf8(c->text);
        QWidget *w = nullptr;
        switch (c->role) {
        case LFR_GROUP: case LFR_GRV_TEXT: { auto *g = new QGroupBox(t, p); g->setGeometry(r); g->lower(); w = g; break; }
        case LFR_STATIC: case LFR_DSTATIC: case LFR_DRL_TEXT: case LFR_DCU_TEXT: case LFR_THR_TEXT: { auto *l = new QLabel(t, p); l->setGeometry(r); w = l; break; }
        case LFR_LIST: {
            auto *tw = list_ = new QTableWidget(0, 4, p); tw->setGeometry(r);
            QStringList h; for (int k = 0; k < 4; k++) h << QString::fromUtf8(lface_tool_col_name(k));
            tw->setHorizontalHeaderLabels(h); tw->verticalHeader()->hide(); tw->setSelectionBehavior(QAbstractItemView::SelectRows);
            tw->setSelectionMode(QAbstractItemView::SingleSelection); tw->setEditTriggers(QAbstractItemView::NoEditTriggers);
            int cw[4] = { 56, 135, 62, 44 };                  /* ReadToolPageDisplayInfo 0x180177900 defaults (no registry key) */
            for (int k = 0; k < 4; k++) tw->setColumnWidth(k, cw[k]);
            connect(tw, &QTableWidget::cellClicked, this, [this](int row, int) { if (filling_) return; run([row] { lface_pick_tool(row); }); });
            w = tw; break; }
        case LFR_CHECK: case LFR_ROUGH: case LFR_FINISH: case LFR_AWAY: case LFR_NA_CHECK: case LFR_PLG_FCHK: case LFR_PLG_BCHK: case LFR_PFEEDCHK: case LFR_DRL_CHECK: case LFR_DCU_CHECK: case LFR_CUT_CHECK: case LFR_THR_CHECK: case LFR_GRV_CHECK: case LFR_LTL_CHECK: {
            auto *x = new QCheckBox(t, p); x->setGeometry(r.adjusted(0, 0, t.isEmpty() ? 6 : 0, 0));
            connect(x, &QCheckBox::clicked, this, [this, c](bool on) { if (filling_) return; run([c, on] { lface_ctl_set(c, on ? "1" : "0"); }); });
            w = x; break; }
        case LFR_SRCRADIO: case LFR_FEEDU: case LFR_FFEEDU: case LFR_CSS: case LFR_RPMR: case LFR_NA_RADIO: case LFR_PLG_MODE: case LFR_PLG_START: case LFR_DEPTHRB: case LFR_PFEEDU: case LFR_DRL_RADIO: case LFR_CUT_RADIO: case LFR_THR_RADIO: case LFR_GRV_RADIO: {
            auto *x = new QRadioButton(t, p); x->setGeometry(r.adjusted(0, 0, t.isEmpty() ? 6 : 0, 0)); x->setAutoExclusive(false);
            connect(x, &QRadioButton::clicked, this, [this, c] { if (filling_) return; run([c] { lface_ctl_set(c, "1"); }); });
            w = x; break; }
        case LFR_I32: case LFR_I16: case LFR_F64: case LFR_FEED: case LFR_RPM: case LFR_FINZ: case LFR_F64N: case LFR_NA_I32: case LFR_PLG_FANG: case LFR_PLG_BANG:
        case LFR_RREAL: case LFR_ANGLE: case LFR_PFEED: case LFR_DRL_EDIT: case LFR_DCU_EDIT: case LFR_CUT_EDIT: case LFR_THR_EDIT: case LFR_THR_INT: case LFR_GRV_EDIT: case LFR_GRV_SHORT: case LFR_GRV_LONG: {
            auto *e = new QLineEdit(p); e->setGeometry(r);
            connect(e, &QLineEdit::editingFinished, this, [this, c, e] { if (filling_) return; QByteArray v = e->text().toUtf8(); run([c, v] { lface_ctl_set(c, v.constData()); }); });
            w = e; break; }
        case LFR_COMMENT: {
            auto *e = new QLineEdit(p); e->setGeometry(r); e->setMaxLength(0x77);
            connect(e, &QLineEdit::editingFinished, this, [this, c, e] { if (filling_) return; QByteArray v = e->text().toUtf8(); run([c, v] { lface_ctl_set(c, v.constData()); }); });
            w = e; break; }
        case LFR_COMBO_DIR: case LFR_COMBO_ROLL: case LFR_COMBO_CTYPE: case LFR_NA_COMBO: case LFR_COMBO_DIR3: case LFR_COMBO_FDIR: case LFR_COMBO_METHOD: case LFR_COMBO_RDIR: case LFR_DRL_COMBO: case LFR_CUT_COMBO: case LFR_THR_COMBO: case LFR_GRV_COMBO: {
            auto *m = new QComboBox(p); m->setGeometry(r.x(), r.y(), r.width(), chainDu(this, 0, 0, 0, 14).height());
            const char *const *it; int n = lface_combo(c, &it); for (int i = 0; i < n; i++) m->addItem(it[i]);
            connect(m, QOverload<int>::of(&QComboBox::activated), this, [this, c](int i) { if (filling_) return; char v[16]; snprintf(v, sizeof v, "%d", i); std::string s(v); run([c, s] { lface_ctl_set(c, s.c_str()); }); });
            w = m; break; }
        case LFR_BTN: case LFR_NA: case LFR_SUB: case LFR_PLG_OK: case LFR_PLG_CANCEL: case LFR_DRL_PICK: case LFR_CUT_BTN: case LFR_THR_BTN: case LFR_GRV_BTN: case LFR_LTL_BTN: {
            auto *pb = new QPushButton(QString(t).replace("&", "&&").replace("&&", "&"), p); pb->setGeometry(r);
            connect(pb, &QPushButton::clicked, this, [this, c] { run([c] { lface_ctl_set(c, ""); }); });
            w = pb; break; }
        }
        if (w && c->page == 0 && c->id == 1740) w->setToolTip("Axis Combination / Spindle Origin");   /* (the template's button has no text) */
        if (w) ctls_.push_back({ c, w });
    }
    int y = tabH + pg.height() + 8, bw = chainDu(this, 0, 0, 50, 0).width();
    auto *ok = new QPushButton("OK", b); ok->setGeometry(pg.width() - 2 * bw - 6, y, bw, btnH);
    auto *cancel = new QPushButton("Cancel", b); cancel->setGeometry(pg.width() - bw, y, bw, btnH);
    okBtn_ = ok; cancelBtn_ = cancel;
    connect(ok, &QPushButton::clicked, this, [this] { run([] { lface_ok(); }); });
    connect(cancel, &QPushButton::clicked, this, [this] { run([] { lface_cancel_btn(); }); });
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { lface_cancel_btn(); }); });
    bp_widget_font(this);                                 /* the templates' font, MS Shell Dlg 8 = 11 px (the style sheet stops the inheritance; textfit, 2026-11-17) */
}
void LfaceDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); emit changed(); }
void LfaceDialog::refresh() {
    if (opcode_ == LGRVOPT) {                             /* the Grooving Options dialog (core_ui cui_lgroove.inc) */
        if (!lgo_show) return;
        filling_ = true;
        for (const Ctl &k : ctls_) {
            if (k.c->role == LFR_GROUP) continue;
            k.w->setEnabled(lgo_enabled(k.c) != 0);
            if (auto *rb = qobject_cast<QRadioButton *>(k.w)) rb->setChecked(lgo_checked(k.c) != 0);
        }
        filling_ = false;
        return;
    }
    if (!show_lface || lface_opcode != opcode_) return;
    setEnabled(!lts_show && !lsub_show);                                /* Tool Selection (ltooldlg) is modal over the sheet */
    filling_ = true;
    for (int k = 0; k < tabs_->count(); k++) { char tt[120]; lface_tab_text(k, tt, sizeof tt); tabs_->setTabText(k, QString::fromUtf8(tt)); }
    tabs_->setCurrentIndex(lface_page);
    /* the Plunge Cut Parameters dialog (lface_sub 2) is modal: it covers the pages, the tabs and the sheet's buttons wait */
    for (int k = 0; k < 5; k++) if (page_[k]) page_[k]->setVisible(lface_sub ? k == lface_sub : k == lface_page);   /* (Cutoff: 2 / 3 / 4 its sub-dialogs) */
    tabs_->setEnabled(!lface_sub); if (okBtn_) okBtn_->setEnabled(!lface_sub); if (cancelBtn_) cancelBtn_->setEnabled(!lface_sub);
    int nr = lface_tool_rows();
    list_->setRowCount(nr);
    for (int r = 0; r < nr; r++) for (int k = 0; k < 4; k++) { char t[200]; lface_tool_cell(r, k, t, sizeof t); auto *it = new QTableWidgetItem(QString::fromUtf8(t)); if (!k) it->setIcon(latheToolIcon(r, false)); list_->setItem(r, k, it); }
    TextFit::fitColumns(list_);                       /* ours, user decision UI-2: the columns fit their header / cells */
    if (lface_tool_row() >= 0) list_->selectRow(lface_tool_row());
    for (const Ctl &k : ctls_) {
        const LfCtl *c = k.c; char t[200];
        if (opcode_ == 0x43 && c->page >= 2) k.w->setVisible(lface_ctl_visible(c) != 0);
        if (opcode_ == 0x43 && c->page == 2) k.w->move(k.w->x(), chainDu(this, c->x, lcut_ctl_y(c), c->w, c->h).y());   /* SwapRadius (spindle 1) */
        if (c->role == LFR_GRV_TEXT) { lface_ctl_text(c, t, sizeof t); k.w->setVisible(lface_ctl_visible(c) != 0); if (auto *g = qobject_cast<QGroupBox *>(k.w)) { g->setTitle(QString::fromUtf8(t)); g->setEnabled(lface_ctl_enabled(c) != 0); } continue; }   /* (the corner dwell group's text) */
        if (opcode_ == 0x44 && (c->role == LFR_STATIC || c->role == LFR_GROUP)) { k.w->setVisible(lface_ctl_visible(c) != 0); continue; }   /* (Groove: the shape page hides its labels / group boxes for the chain) */
        if (c->role == LFR_STATIC || c->role == LFR_GROUP) continue;
        k.w->setVisible(lface_ctl_visible(c) != 0);       /* ShowWindow of the page (Rough's depth fields) */
        if (c->page == 0 && c->id == 5459) {              /* "Spindle origin: NAME   Z.." wider than its static: the name is shortened (ours), the whole text is the tooltip */
            lface_ctl_text(c, t, sizeof t); QString q = QString::fromUtf8(t); auto *l = static_cast<QLabel *>(k.w); QFontMetrics fm(l->font()); l->setToolTip(q);
            int over = fm.horizontalAdvance(q) - l->width(), i = q.indexOf(": "), j = q.lastIndexOf("   ");
            if (over > 0 && i > 0 && j > i) { QString nm = q.mid(i + 2, j - i - 2); q = q.left(i + 2) + fm.elidedText(nm, Qt::ElideMiddle, qMax(10, fm.horizontalAdvance(nm) - over)) + q.mid(j); }
            l->setText(q); continue;
        }
        if (c->role == LFR_DSTATIC) { lface_ctl_text(c, t, sizeof t); if (auto *l = qobject_cast<QLabel *>(k.w)) l->setText(QString::fromUtf8(t)); continue; }   /* UpdateDialogText */
        if (c->role == LFR_FEEDU || c->role == LFR_FFEEDU || c->role == LFR_PFEEDU) if (auto *rb = qobject_cast<QRadioButton *>(k.w)) rb->setText(QString::fromUtf8(lface_unit_label(c)));   /* SetDialogText: the metric texts */
        if (c->role == LFR_CUT_RADIO && (c->id == 405 || c->id == 416)) { lface_ctl_text(c, t, sizeof t); if (auto *rb = qobject_cast<QRadioButton *>(k.w)) rb->setText(QString::fromUtf8(t)); }   /* the Cutoff page's unit labels (SetDialogText) */
        if (c->role == LFR_DRL_TEXT || c->role == LFR_DCU_TEXT || c->role == LFR_DRL_PICK || c->role == LFR_THR_TEXT || c->role == LFR_THR_BTN
            || c->role == LFR_THR_RADIO || c->role == LFR_GRV_RADIO) {   /* (Groove: the metric unit labels, SetDialogText 747 / 749) */   /* the Drill sheet: the cycle's post text; the Thread sheet: SetPositionText, SetAdjusted, the metric labels */
            lface_ctl_text(c, t, sizeof t); QString s = QString::fromUtf8(t);
            if (auto *l = qobject_cast<QLabel *>(k.w)) l->setText(s); else if (auto *pb = qobject_cast<QAbstractButton *>(k.w)) pb->setText(s);
        }
        k.w->setEnabled(lface_ctl_enabled(c) || c->role == LFR_LIST);
        if (c->page == 0 && c->id == 1735) { lface_ctl_text(c, t, sizeof t); if (t[0]) static_cast<QAbstractButton *>(k.w)->setText(QString::fromUtf8(t)); continue; }   /* AssignCoolantTxt */
        if (c->role == LFR_LIST) continue;
        if (auto *ab = qobject_cast<QAbstractButton *>(k.w); ab && ab->isCheckable()) ab->setChecked(lface_ctl_checked(c));
        else if (auto *e = qobject_cast<QLineEdit *>(k.w)) {
            lface_ctl_text(c, t, sizeof t); if (!e->hasFocus()) e->setText(QString::fromUtf8(t));
            QFont fo = e->font(); fo.setItalic(lface_ctl_italic(c) != 0); e->setFont(fo);   /* a machine check changed it (L-12, WM_SETFONT italic) */
        }
        else if (auto *m = qobject_cast<QComboBox *>(k.w)) {
            if (c->role == LFR_NA_COMBO) { lface_ctl_text(c, t, sizeof t); m->clear(); m->addItem(QString::fromUtf8(t)); }
            else m->setCurrentIndex(lface_combo_index(c)); }
    }
    filling_ = false;
}

LsubDialog::LsubDialog(QWidget *parent) : FloatDlg("", parent) {
    setObjectName("lsub");
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { lsub_cancel(); }); });
}
void LsubDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); emit changed(); }
void LsubDialog::build() {
    ctls_.clear(); tabs_ = nullptr; if (inner_) { inner_->hide(); inner_->deleteLater(); }   /* (a button of the old controls may be the sender) */
    int dw = 0, dh = 0; const LsubCtl *tbl = lsub_ctls(&dw, &dh); QRect pg = chainDu(this, 0, 0, dw, dh);
    setTitle(QString::fromUtf8(lsub_title())); setBodySize(QSize(pg.width() + 8, pg.height() + 8));
    QWidget *p = inner_ = new QWidget(body()); p->setGeometry(4, 4, pg.width(), pg.height());
    int th = 0;
    for (const LsubCtl *c = tbl; c->text; c++) {
        QRect r = chainDu(this, c->x, c->y, c->w, c->h); QString t = QString::fromUtf8(c->text); QWidget *w = nullptr;
        switch (c->kind) {
        case 'T': { tabs_ = new QTabBar(p); th = 24; tabs_->setGeometry(r.x(), r.y(), r.width(), th); for (int k = 0; k < 2; k++) { char s[60]; lsub_tab_text(k, s, sizeof s); tabs_->addTab(QString::fromUtf8(s)); }
            connect(tabs_, &QTabBar::currentChanged, this, [this](int i) { if (filling_) return; lsub_page = i; refresh(); });
            auto *f = new QFrame(p); f->setFrameShape(QFrame::StyledPanel); f->setGeometry(r.x(), r.y() + th - 1, r.width(), r.height() - th + 1); f->lower(); break; }
        case 'G': { auto *g = new QGroupBox(t, p); g->setGeometry(r); g->lower(); w = g; break; }
        case 'S': { auto *l = new QLabel(t, p); l->setGeometry(r.adjusted(0, -1, 0, 3)); w = l; break; }
        case 'C': { auto *x = new QCheckBox(t, p); x->setGeometry(r.adjusted(0, 0, t.isEmpty() ? 6 : 0, 0)); if (r.height() > 30) x->setText("Automatically set to\npost values when\nposting");
            connect(x, &QCheckBox::clicked, this, [this, c](bool on) { if (filling_) return; run([c, on] { lsub_set(c, on ? "1" : "0"); }); }); w = x; break; }
        case 'R': { auto *x = new QRadioButton(t, p); x->setGeometry(r); x->setAutoExclusive(false);
            connect(x, &QRadioButton::clicked, this, [this, c] { if (filling_) return; run([c] { lsub_set(c, "1"); }); }); w = x; break; }
        case 'E': { auto *e = new QLineEdit(p); e->setGeometry(r);
            connect(e, &QLineEdit::editingFinished, this, [this, c, e] { if (filling_ || !e->isModified()) return; QByteArray v = e->text().toUtf8(); run([c, v] { lsub_set(c, v.constData()); }); }); w = e; break; }
        case 'L': { auto *m = new QComboBox(p); m->setGeometry(r.x(), r.y(), r.width(), chainDu(this, 0, 0, 0, 14).height());
            connect(m, QOverload<int>::of(&QComboBox::activated), this, [this, c](int i) { if (filling_) return; std::string s = std::to_string(i); run([c, s] { lsub_set(c, s.c_str()); }); }); w = m; break; }
        case 'V': { auto *v = new QTableWidget(0, lsub_list_cols(c), p); v->setGeometry(r); v->setSelectionBehavior(QAbstractItemView::SelectRows); v->setSelectionMode(QAbstractItemView::SingleSelection);
            v->setEditTriggers(QAbstractItemView::NoEditTriggers); v->verticalHeader()->hide(); v->setShowGrid(false); v->horizontalHeader()->setStretchLastSection(true);
            if (lsub_list_cols(c) == 1) v->horizontalHeader()->hide();
            for (int k = 0; k < lsub_list_cols(c); k++) { char s[80]; lsub_list_text(c, -1, k, s, sizeof s); v->setHorizontalHeaderItem(k, new QTableWidgetItem(QString::fromUtf8(s))); }
            connect(v, &QTableWidget::itemSelectionChanged, this, [this, c, v] { int i = v->currentRow(); if (filling_ || i < 0 || i == lsub_list_cur(c)) return; std::string s = std::to_string(i); run([c, s] { lsub_set(c, s.c_str()); }); }); w = v; break; }
        case 'B': { auto *pb = new QPushButton(t, p); pb->setGeometry(r); if (c->id == 776) { pb->setText("..."); pb->setToolTip(t); }   /* (19 du: "Select..." does not fit) */
            connect(pb, &QPushButton::clicked, this, [this, c] { run([c] { lsub_set(c, "1"); }); }); w = pb; break; }
        default: break;                                   /* 'D': the dial, not drawn */
        }
        if (w) ctls_.push_back({ c, w });
    }
    bp_widget_font(this);
    inner_->show(); shown_ = lsub_show;
}
void LsubDialog::refresh() {
    if (!lsub_show) { shown_ = 0; return; }
    if (shown_ != lsub_show) build();
    filling_ = true;
    if (tabs_) tabs_->setCurrentIndex(lsub_page);
    for (const Ctl &k : ctls_) {
        const LsubCtl *c = k.c; char t[200];
        k.w->setVisible(lsub_visible(c) != 0); k.w->setEnabled(lsub_enabled(c) != 0);
        if (c->kind == 'C' || c->kind == 'R') static_cast<QAbstractButton *>(k.w)->setChecked(lsub_checked(c) != 0);
        if (c->kind == 'E') { auto *e = static_cast<QLineEdit *>(k.w); lsub_text(c, t, sizeof t); if (!e->hasFocus() || !e->isModified()) { e->setText(QString::fromUtf8(t)); e->setCursorPosition(0); } }
        if (c->kind == 'V') { auto *v = static_cast<QTableWidget *>(k.w); int n = lsub_list_rows(c); v->setRowCount(n);
            for (int r = 0; r < n; r++) { for (int q = 0; q < lsub_list_cols(c); q++) { lsub_list_text(c, r, q, t, sizeof t); if (auto *it = v->item(r, q)) it->setText(QString::fromUtf8(t)); else v->setItem(r, q, new QTableWidgetItem(QString::fromUtf8(t))); } v->setRowHeight(r, 18); }
            if (lsub_list_cols(c) > 1) TextFit::fitColumns(v);
            if (lsub_list_cur(c) >= 0 && v->currentRow() != lsub_list_cur(c)) v->selectRow(lsub_list_cur(c)); }
        if (c->kind == 'S') { lsub_text(c, t, sizeof t); static_cast<QLabel *>(k.w)->setText(QString::fromUtf8(t)); }
        if (c->kind == 'R') { lsub_text(c, t, sizeof t); static_cast<QAbstractButton *>(k.w)->setText(QString::fromUtf8(t)); }
        if (c->kind == 'L') { auto *m = static_cast<QComboBox *>(k.w); const char *it[3]; int cur, n = lsub_combo(c, it, &cur); m->clear(); for (int i = 0; i < n; i++) m->addItem(QString::fromUtf8(it[i])); m->setCurrentIndex(cur); }
    }
    filling_ = false;
}
