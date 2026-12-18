#include "filpanel.h"
#include "evalbox.h"
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QCheckBox>
#include <QComboBox>
#include <QPushButton>
#include <QGridLayout>
#include <QListWidget>
#include <QTabBar>
#include <QStackedWidget>
#include <QMenu>
#include <QRadioButton>
#include <QButtonGroup>
#include <QScrollArea>
#include <cstdio>
#include "core_ui/core_ui.h"

/* texts: the BAML's (solids/fillet/solidsfilletmanagerview.baml) without the access-key underscores, and the Solid Selection dialog's
   (mcgeomsldres dialog 1413). Layout ours: the expanders as group boxes; the Operation expander's advanced part (Overflow) always shown (its
   open state is NOT DECODED); the list's buttons labelled by their tooltip titles. Error state as the Extrude panel: a red border, the
   validator's text as the tooltip; the OK buttons are disabled while an error is shown (FunctionPanel HasError). */
static QString pnum(double v) { char b[64]; return QString::fromUtf8(cui_panel_num(v, b, sizeof b)); }   /* the EvaluatorBox text: F<n_places_an> (cui_panel_num, formats/units.md 11) */
static const char *ERR_CSS = "border: 1.5px solid rgb(200,30,30);";
static void setErr(QWidget *w, const char *err, QLabel *lab = nullptr) {
    w->setStyleSheet(err ? QString("%1 { %2 }").arg(w->metaObject()->className(), ERR_CSS) : QString());
    w->setToolTip(err ? QString::fromUtf8(err) : QString());
    if (lab) { lab->setStyleSheet(err ? "color: rgb(200,30,30);" : ""); lab->setToolTip(w->toolTip()); }
}

FilletPanel::FilletPanel(QWidget *parent) : QWidget(parent) {
    auto *v = new QVBoxLayout(this); v->setContentsMargins(4, 4, 4, 4); v->setSpacing(4);
    mode_ = new QStackedWidget; v->addWidget(mode_, 1);

    /* ---- the Solid Selection dialog (1413): Edge 2953, Face 2954, Body 2960 (toggles), UnSelect All 2961, OK 1 */
    auto *sel = new QWidget; auto *sv = new QVBoxLayout(sel); sv->setContentsMargins(0, 0, 0, 0);
    auto *sg = new QGroupBox("Solid Selection"); auto *sgl = new QVBoxLayout(sg);
    auto *r1 = new QHBoxLayout; bEdge_ = new QPushButton("Edge"); bFace_ = new QPushButton("Face"); r1->addWidget(bEdge_); r1->addWidget(bFace_); sgl->addLayout(r1);
    auto *r2 = new QHBoxLayout; bBody_ = new QPushButton("Body"); r2->addWidget(bBody_); r2->addStretch(1); sgl->addLayout(r2);
    for (auto *b : { bEdge_, bFace_, bBody_ }) b->setCheckable(true);
    unselAll_ = new QPushButton("UnSelect All"); sgl->addWidget(unselAll_);
    selCount_ = new QLabel; sgl->addWidget(selCount_);
    selOk_ = new QPushButton("OK"); sgl->addWidget(selOk_);
    sv->addWidget(sg); sv->addStretch(1);
    mode_->addWidget(sel);
    connect(bEdge_, &QPushButton::clicked, this, [this](bool on) { fl_selbtn[2] = on; edited(); });
    connect(bFace_, &QPushButton::clicked, this, [this](bool on) { fl_selbtn[1] = on; edited(); });
    connect(bBody_, &QPushButton::clicked, this, [this](bool on) { fl_selbtn[0] = on; edited(); });
    connect(unselAll_, &QPushButton::clicked, this, [this] { fl_unselect_all(); edited(); });
    connect(selOk_, &QPushButton::clicked, this, [this] { emit button(3); });

    /* ---- the panel */
    auto *pan = new QWidget; auto *pv = new QVBoxLayout(pan); pv->setContentsMargins(0, 0, 0, 0);
    tabs_ = new QTabBar; tabs_->addTab("Basic"); tabs_->addTab("Advanced"); tabs_->setExpanding(false); pv->addWidget(tabs_);
    pages_ = new QStackedWidget; pv->addWidget(pages_, 1);
    connect(tabs_, &QTabBar::currentChanged, this, [this](int i) { if (filling_) return; fl_tab = i; refresh(); });
    auto *basic = new QWidget; auto *bv = new QVBoxLayout(basic); bv->setContentsMargins(0, 0, 0, 0);
    auto *op = new QGroupBox("Operation"); auto *ol = new QVBoxLayout(op);
    { auto *h = new QHBoxLayout; nameLab_ = new QLabel("Name:"); h->addWidget(nameLab_); name_ = new QLineEdit; name_->setMaxLength(63); h->addWidget(name_, 1); ol->addLayout(h); }
    prop_ = new QCheckBox("Propagate along tangencies"); mitre_ = new QCheckBox("Mitered corners"); nonassoc_ = new QCheckBox("Non-associative"); ol->addWidget(nonassoc_); ol->addWidget(prop_); ol->addWidget(mitre_);
    connect(nonassoc_, &QCheckBox::clicked, this, [this](bool on) { if (fl_cham == FL_DRAFT) fl_draft_reverse(); else fl_set_nonassoc(on); edited(); });   /* Draft: Reverse (FUN_1801cb260) */
    { auto *h = new QHBoxLayout; ovLab_ = new QLabel("Overflow:"); h->addWidget(ovLab_); overflow_ = new QComboBox; overflow_->addItems({ "Default", "Maintain blend", "Maintain edges" });
      h->addWidget(overflow_, 1); ol->addLayout(h); }
    bv->addWidget(op);
    connect(name_, &QLineEdit::textEdited, this, [this](const QString &t) { snprintf(fl_name, sizeof fl_name, "%s", t.toUtf8().constData()); edited(); });
    connect(prop_, &QCheckBox::clicked, this, [this](bool on) { fl_set_check(0, on); edited(); });
    connect(mitre_, &QCheckBox::clicked, this, [this](bool on) { fl_set_check(1, on); edited(); });
    connect(overflow_, QOverload<int>::of(&QComboBox::activated), this, [this](int i) { fl_set_overflow(i); edited(); });
    /* Variable Fillet (solidsvariablefilletmanagerview.baml, formats/solid_fillet.md 12.2): Operation "Flow:" _Linear / _Smooth (SetFlowTypeCommand 0 / 1) */
    flowGroup_ = new QGroupBox("Flow"); { auto *h = new QHBoxLayout(flowGroup_); flowLin_ = new QRadioButton("Linear"); flowSmooth_ = new QRadioButton("Smooth"); h->addWidget(flowLin_); h->addWidget(flowSmooth_); h->addStretch(1);
      auto *bg = new QButtonGroup(flowGroup_); bg->addButton(flowLin_); bg->addButton(flowSmooth_); }
    connect(flowLin_, &QRadioButton::clicked, this, [this] { vr_flow = 0; edited(); });
    connect(flowSmooth_, &QRadioButton::clicked, this, [this] { vr_flow = 1; edited(); });
    bv->addWidget(flowGroup_);
    /* Face to Face (solidsfacefacefilletmanagerview.baml, 13.3): "Type:" _Radius / _Width / H_old line (SetOperationTypeCommand 0 / 1 / 2) */
    fxTypeGroup_ = new QGroupBox("Type"); { auto *h = new QHBoxLayout(fxTypeGroup_); auto *bg = new QButtonGroup(fxTypeGroup_); static const char *tn[3] = { "Radius", "Width", "Hold line" };
      for (int i = 0; i < 3; i++) { fxType_[i] = new QRadioButton(tn[i]); h->addWidget(fxType_[i]); bg->addButton(fxType_[i]); connect(fxType_[i], &QRadioButton::clicked, this, [this, i] { fx_set_type(i); edited(); }); } h->addStretch(1); }
    bv->addWidget(fxTypeGroup_);
    auto *sl = selGroup_ = new QGroupBox("Selection"); auto *sll = new QVBoxLayout(sl);
    list_ = new QListWidget; list_->setFixedHeight(110); list_->setSelectionMode(QAbstractItemView::ExtendedSelection);
    list_->setContextMenuPolicy(Qt::CustomContextMenu); sll->addWidget(list_);
    { auto *h = new QHBoxLayout; h->addStretch(1); addSel_ = new QPushButton("Add Selection"); reselAll_ = new QPushButton("Reselect All");
      h->addWidget(addSel_); h->addWidget(reselAll_); sll->addLayout(h); }
    bv->addWidget(sl);
    connect(list_, &QListWidget::itemSelectionChanged, this, [this] { if (filling_) return;
        int base = fl_cham == FL_FXF ? fl_npk[0] : 0;   /* Face to Face: this list is Selection 1 (fl_pk[1]) */
        for (int i = 0; i < list_->count(); i++) fl_list_select(base + i, list_->item(i)->isSelected()); edited(); });
    connect(list_, &QListWidget::customContextMenuRequested, this, [this](const QPoint &p) {
        QMenu m(this);
        m.addAction("Remove", this, [this] { fl_remove_sel(); edited(); })->setEnabled(!list_->selectedItems().isEmpty() && !fl_list_fixed());
        m.addAction("Add", this, [this] { fl_add_sel(0); edited(); })->setEnabled(!fl_list_fixed());
        m.addAction("Reselect all", this, [this] { fl_add_sel(1); edited(); })->setEnabled(!fl_list_fixed());
        m.exec(list_->mapToGlobal(p)); });
    connect(addSel_, &QPushButton::clicked, this, [this] { if (fl_cham == FL_FXF) fx_add(0, 0); else fl_add_sel(0); edited(); });
    connect(reselAll_, &QPushButton::clicked, this, [this] { if (fl_cham == FL_FXF) fx_add(0, 1); else fl_add_sel(1); edited(); });
    /* Face to Face: "Selection 2" (Selection2ListBox, AddSelection2 / ReselectAllSelection2), the list's selection = fl_lsel */
    sel2Group_ = new QGroupBox("Selection 2"); { auto *v2 = new QVBoxLayout(sel2Group_); list2_ = new QListWidget; list2_->setFixedHeight(80); list2_->setSelectionMode(QAbstractItemView::ExtendedSelection); v2->addWidget(list2_);
      auto *h = new QHBoxLayout; h->addStretch(1); add2_ = new QPushButton("Add Selection"); resel2_ = new QPushButton("Reselect All"); h->addWidget(add2_); h->addWidget(resel2_); v2->addLayout(h); }
    connect(add2_, &QPushButton::clicked, this, [this] { fx_add(1, 0); edited(); });
    connect(resel2_, &QPushButton::clicked, this, [this] { fx_add(1, 1); edited(); });
    bv->addWidget(sel2Group_);
    /* Variable: the "Vertices" expander (Midpoint / Dynamic / Position / Remove Vertex, labelled by their tooltip titles) */
    vertGroup_ = new QGroupBox("Vertices"); { auto *h = new QHBoxLayout(vertGroup_); static const char *vn[4] = { "Midpoint", "Dynamic", "Position", "Remove Vertex" }; static const int vb[4] = { 0, 1, 2, 3 };
      for (int i = 0; i < 4; i++) { vrBtn_[vb[i]] = new QPushButton(vn[i]); h->addWidget(vrBtn_[vb[i]]); int w = vb[i]; connect(vrBtn_[w], &QPushButton::clicked, this, [this, w] { vr_btn(w); edited(); }); } }
    bv->addWidget(vertGroup_);
    auto *rg = radGroup_ = new QGroupBox("Radius"); auto *rl = new QGridLayout(rg);
    radLab_ = new QLabel("Radius"); radius_ = new QLineEdit; evalBoxFocus(radius_); rl->addWidget(radLab_, 0, 0); rl->addWidget(radius_, 0, 1);
    d2Lab_ = new QLabel("Distance 2:"); d2_ = new QLineEdit; evalBoxFocus(d2_); rl->addWidget(d2Lab_, 1, 0); rl->addWidget(d2_, 1, 1);          /* Chamfer: Distance 2 / Angle (formats/solid_chamfer.md) */
    switch_ = new QPushButton("Switch All Reference Faces"); rl->addWidget(switch_, 2, 0, 1, 2);
    /* Variable: the "Radius" expander's Set _all / _Cycle / Single Vertex Radius (SetAllCommand 0x32a, CycleCommand 0x324, RadiusCommand 0x328) */
    { static const char *rn[3] = { "Set all", "Cycle", "Single Vertex Radius" }; static const int rb[3] = { 4, 5, 6 };
      for (int i = 0; i < 3; i++) { vrBtn_[rb[i]] = new QPushButton(rn[i]); rl->addWidget(vrBtn_[rb[i]], 3 + i, 0, 1, 2); int w = rb[i]; connect(vrBtn_[w], &QPushButton::clicked, this, [this, w] { vr_btn(w); edited(); }); } }
    /* Face to Face: "Width" expander (Wid_th, R_atio; IsContentEnabled = Width type) and "Hold Line" (Edges list, Contain: Single side / Double sided, both enabled for Hold line only;
       Propagate along tangencies, Continuous curvature, Help point) */
    widthGroup_ = new QGroupBox("Width"); { auto *g = new QGridLayout(widthGroup_); widthLab_ = new QLabel("Width:"); width_ = new QLineEdit; evalBoxFocus(width_); ratioLab_ = new QLabel("Ratio:"); ratio_ = new QLineEdit; evalBoxFocus(ratio_);
      g->addWidget(widthLab_, 0, 0); g->addWidget(width_, 0, 1); g->addWidget(ratioLab_, 1, 0); g->addWidget(ratio_, 1, 1); }
    connect(width_, &QLineEdit::textEdited, this, [this](const QString &t) { bool ok; double v = t.toDouble(&ok); fx_width = ok ? v : 0; edited(); });
    connect(ratio_, &QLineEdit::textEdited, this, [this](const QString &t) { bool ok; double v = t.toDouble(&ok); fx_ratio = ok ? v : 0; edited(); });
    holdGroup_ = new QGroupBox("Hold Line"); { auto *v3 = new QVBoxLayout(holdGroup_); v3->addWidget(new QLabel("Edges:")); list3_ = new QListWidget; list3_->setFixedHeight(70); list3_->setSelectionMode(QAbstractItemView::ExtendedSelection); v3->addWidget(list3_);
      auto *h = new QHBoxLayout; h->addStretch(1); add3_ = new QPushButton("Add Selection"); resel3_ = new QPushButton("Reselect All"); h->addWidget(add3_); h->addWidget(resel3_); v3->addLayout(h);
      auto *h2 = new QHBoxLayout; h2->addWidget(new QLabel("Contain:")); auto *bg = new QButtonGroup(holdGroup_); fxHold_[0] = new QRadioButton("Single side"); fxHold_[1] = new QRadioButton("Double sided");
      for (int i = 0; i < 2; i++) { h2->addWidget(fxHold_[i]); bg->addButton(fxHold_[i]); connect(fxHold_[i], &QRadioButton::clicked, this, [this, i] { fx_set_hold(i); edited(); }); } h2->addStretch(1); v3->addLayout(h2);
      curv_ = new QCheckBox("Continuous curvature"); v3->addWidget(curv_); helpBtn_ = new QPushButton("Help point"); v3->addWidget(helpBtn_); }
    connect(add3_, &QPushButton::clicked, this, [this] { fx_add(2, 0); edited(); });
    connect(resel3_, &QPushButton::clicked, this, [this] { fx_add(2, 1); edited(); });
    connect(curv_, &QCheckBox::clicked, this, [this](bool on) { fx_curv = on ? 1 : 0; edited(); });
    connect(helpBtn_, &QPushButton::clicked, this, [this] { fx_help_pick(); edited(); });
    for (QListWidget *lw : { list2_, list3_ }) connect(lw, &QListWidget::itemSelectionChanged, this, [this, lw] { if (filling_) return;
        int base = lw == list2_ ? 0 : fl_npk[0] + fl_npk[1]; for (int i = 0; i < lw->count(); i++) fl_list_select(base + i, lw->item(i)->isSelected()); edited(); });
    /* Trim by Plane (formats/solid_trim_plane.md): the plane typed as an origin and a normal (ours - the original takes a plane / the C-plane, NOT DECODED) */
    planeGroup_ = new QGroupBox("Plane"); { auto *gl = new QGridLayout(planeGroup_); plLab_[0] = new QLabel("Origin:"); plLab_[1] = new QLabel("Normal:"); gl->addWidget(plLab_[0], 0, 0); gl->addWidget(plLab_[1], 1, 0);
      for (int i = 0; i < 6; i++) { pl_[i] = new QLineEdit; pl_[i]->setMinimumWidth(48); gl->addWidget(pl_[i], i / 3, 1 + i % 3);
        connect(pl_[i], &QLineEdit::textEdited, this, [this, i](const QString &t) { bool ok; double v = t.toDouble(&ok); if (ok) fl_plane[i] = v; edited(); }); } }
    bv->addWidget(planeGroup_);
    /* Draft Faces (solidsdrafttofacemanagerview.baml): "_Reference Face" with its Select button */
    refGroup_ = new QGroupBox("Reference Face"); { auto *h = new QHBoxLayout(refGroup_); refLab_ = new QLabel; h->addWidget(refLab_, 1); refBtn_ = new QPushButton("Select Reference Face"); h->addWidget(refBtn_); }
    connect(refBtn_, &QPushButton::clicked, this, [this] { fl_draft_select_ref(); edited(); });
    bv->addWidget(refGroup_);
    /* Trim to Surface/Sheet (solidstrimtosurfacemanagerview.baml): Operation "Use trimmed surface for trim" / "Use parent surface for trim" (radios, P+0x41), "S_urface/Sheet"
       with its Select button (SelectSurfaceCommand -> 0x325) */
    surfGroup_ = new QGroupBox("Surface/Sheet"); { auto *g = new QVBoxLayout(surfGroup_); auto *h = new QHBoxLayout; surfLab_ = new QLabel; h->addWidget(surfLab_, 1);
      surfBtn_ = new QPushButton("Select Surface/Sheet"); h->addWidget(surfBtn_); g->addLayout(h);
      useTrimmed_ = new QCheckBox("Use trimmed surface for trim"); useParent_ = new QCheckBox("Use parent surface for trim"); g->addWidget(useTrimmed_); g->addWidget(useParent_); }
    connect(surfBtn_, &QPushButton::clicked, this, [this] { fl_trim_select_surf(); edited(); });
    connect(useTrimmed_, &QCheckBox::clicked, this, [this] { tr_parent = 0; edited(); });
    connect(useParent_, &QCheckBox::clicked, this, [this] { tr_parent = 1; edited(); });
    bv->addWidget(surfGroup_);
    /* Draft to Plane (solidsdrafttoplanemanagerview.baml): "_Plane" (ours: typed origin / normal; the plane by line / entities / named plane buttons NOT PORTED), "Make
       associative to plane" (shown, not ported: no named plane is made) */
    dplGroup_ = new QGroupBox("Plane"); { auto *gl = new QGridLayout(dplGroup_); gl->addWidget(new QLabel("Origin:"), 0, 0); gl->addWidget(new QLabel("Normal:"), 1, 0);
      for (int i = 0; i < 6; i++) { dpl_[i] = new QLineEdit; dpl_[i]->setMinimumWidth(48); gl->addWidget(dpl_[i], i / 3, 1 + i % 3);
        connect(dpl_[i], &QLineEdit::textEdited, this, [this, i](const QString &t) { bool ok; double v = t.toDouble(&ok); if (ok) { dr_dpl[3 + i] = v; if (i >= 3) dr_dpl[i - 3] = v; } edited(); }); }   /* FUN_1801cb330: +0x10 = the normal */
      dAssoc_ = new QCheckBox("Make associative to plane"); dAssoc_->setEnabled(false); dAssoc_->setToolTip("Not ported: no named plane is made here."); gl->addWidget(dAssoc_, 2, 0, 1, 4); }
    bv->addWidget(dplGroup_);
    /* Draft to Edge: the direction (FUN_1801cbba0: a planar face or a line edge; 0x323 picks it again) - ours: shown as a group */
    ddirGroup_ = new QGroupBox("Draft direction"); { auto *h = new QHBoxLayout(ddirGroup_); ddirLab_ = new QLabel; h->addWidget(ddirLab_, 1); ddirBtn_ = new QPushButton("Select Direction"); h->addWidget(ddirBtn_); }
    connect(ddirBtn_, &QPushButton::clicked, this, [this] { fl_draft_select_dir(); edited(); });
    bv->addWidget(ddirGroup_);
    /* Patterns (formats/solid_pattern.md): rect = Instances / Distance / Angle per direction; circ = Instances / Center X, Y / Angle + Full circle (ours: the layout) */
    patGroup_ = new QGroupBox("Pattern"); { auto *gl = new QGridLayout(patGroup_);
      for (int i = 0; i < 6; i++) { patLab_[i] = new QLabel; pat_[i] = new QLineEdit; gl->addWidget(patLab_[i], i, 0); gl->addWidget(pat_[i], i, 1);
        connect(pat_[i], &QLineEdit::textEdited, this, [this, i](const QString &t) { bool ok; double v = t.toDouble(&ok); if (ok) fl_set_pat(i, v); edited(); }); }
      patFull_ = new QCheckBox("Full circle"); gl->addWidget(patFull_, 6, 0, 1, 2); connect(patFull_, &QCheckBox::clicked, this, [this](bool on) { fl_set_pat(4, on ? 1 : 0); edited(); });
      for (int i = 0; i < 5; i++) { patFlag_[i] = new QCheckBox; gl->addWidget(patFlag_[i], 7 + i, 0, 1, 2);
        connect(patFlag_[i], &QCheckBox::clicked, this, [this, i](bool on) { int f = (int)fl_pat[6]; f = on ? f | (1 << i) : f & ~(1 << i); fl_set_pat(6, f); edited(); }); } }
    bv->addWidget(patGroup_);
    bv->addWidget(rg); bv->addWidget(widthGroup_); bv->addWidget(holdGroup_); bv->addStretch(1);
    connect(d2_, &QLineEdit::textEdited, this, [this](const QString &t) { bool ok; double r = t.toDouble(&ok); fl_set_d2(ok ? r : 0); edited(); });
    connect(switch_, &QPushButton::clicked, this, [this] { fl_switch_faces(); edited(); });
    connect(radius_, &QLineEdit::textEdited, this, [this](const QString &t) { bool ok; double r = t.toDouble(&ok); if (ok) fl_set_radius(r); else fl_set_radius(0); edited(); });   /* UpdateSourceTrigger=PropertyChanged */
    { auto *sa = new QScrollArea; sa->setWidget(basic); sa->setWidgetResizable(true); sa->setFrameShape(QFrame::NoFrame); sa->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff); pages_->addWidget(sa); }   /* ours: the Face to Face page is taller than the dock */
    auto *adv = new QWidget; auto *av = new QVBoxLayout(adv); av->setContentsMargins(0, 0, 0, 0);
    auto *pg = new QGroupBox("Preview"); auto *pgl = new QVBoxLayout(pg);
    autoPrev_ = new QCheckBox("Automatically preview results"); prevBtn_ = new QPushButton("Preview"); prevBtn_->setMinimumWidth(72);
    pgl->addWidget(autoPrev_); { auto *h = new QHBoxLayout; h->addWidget(prevBtn_); h->addStretch(1); pgl->addLayout(h); }
    av->addWidget(pg); av->addStretch(1); pages_->addWidget(adv);
    connect(autoPrev_, &QCheckBox::clicked, this, [this](bool on) { fl_set_check(2, on); edited(); });
    connect(prevBtn_, &QPushButton::clicked, this, [this] { fl_prev_req = 1; edited(); });
    warn_ = new QLabel; warn_->setWordWrap(true); warn_->setStyleSheet("color: rgb(160,90,0);"); pv->addWidget(warn_);
    { auto *h = new QHBoxLayout; ok_ = new QPushButton("OK"); okNew_ = new QPushButton("OK-New"); cancel_ = new QPushButton("Cancel");
      h->addStretch(1); h->addWidget(ok_); h->addWidget(okNew_); h->addWidget(cancel_); pv->addLayout(h); }
    connect(ok_, &QPushButton::clicked, this, [this] { emit button(0); });
    connect(okNew_, &QPushButton::clicked, this, [this] { emit button(1); });
    connect(cancel_, &QPushButton::clicked, this, [this] { emit button(2); });
    mode_->addWidget(pan);
}

void FilletPanel::edited() { refresh(); emit changed(); }
/* one Face to Face list: fl_pk[L] at the global list index base (fl_list_item order: fl_pk[0], fl_pk[1], fl_pk[2]) */
void FilletPanel::fillList(QListWidget *w, int L, int base) {
    w->clear();
    for (int k = 0; k < fl_npk[L]; k++) { auto *it = new QListWidgetItem(QString::asprintf("%s %d", L == 2 ? "Edge" : "Face", k + 1)); w->addItem(it); it->setSelected(fl_list_selected(base + k) != 0); }
}

void FilletPanel::refresh() {
    filling_ = true;
    mode_->setCurrentIndex(fl_phase == 1 ? 1 : 0);
    bEdge_->setChecked(fl_selbtn[2]); bFace_->setChecked(fl_selbtn[1]); bBody_->setChecked(fl_selbtn[0]);
    selCount_->setText(QString::asprintf("Bodies %d, faces %d, edges %d", fl_npk[0], fl_npk[1], fl_npk[2]));
    tabs_->setCurrentIndex(fl_tab); pages_->setCurrentIndex(fl_tab);
    if (name_->text() != QString::fromUtf8(fl_name)) name_->setText(QString::fromUtf8(fl_name));
    prop_->setChecked(fl_p.propagate); mitre_->setChecked(fl_p.mitered);
    /* Chamfer (solids/chamfer/*.baml, formats/solid_chamfer.md): no Overflow; One: "Distance"; Two: "Distance 1:" / "Distance 2:" + Switch All Reference Faces;
       Distance and Angle: "Distance:" / "Angle:" + Switch */
    bool shell = fl_cham == FL_SHELL, bl = fl_cham == FL_BOOL;
    /* Shell (formats/solid_shell.md): Direction 1 / 2 / Both in the Overflow combo's place, no Propagate / Mitered, no Edge button, a thickness per direction.
       Boolean (formats/solid_boolean.md, solidsbooleanmanagerview.baml): Type Add / Remove / Common in the same combo, Non-associative with its two Keep original checks, no radius group */
    int want = bl ? 2 : shell ? 1 : 0;
    if (want != comboMode_) {
        comboMode_ = want; overflow_->clear();
        if (bl) overflow_->addItems({ "Add", "Remove", "Common" }); else if (shell) overflow_->addItems({ "Direction 1", "Direction 2", "Both" }); else overflow_->addItems({ "Default", "Maintain blend", "Maintain edges" });
    }
    overflow_->setCurrentIndex(fl_p.overflow);
    ovLab_->setText(bl ? "Type:" : shell ? "Direction:" : "Overflow:");
    addSel_->setEnabled(!fl_list_fixed()); reselAll_->setEnabled(!fl_list_fixed());   /* BAML: IsEnabled = !ModifyParams */
    nonassoc_->setVisible(bl); nonassoc_->setChecked(fl_flip != 0);
    prop_->setVisible(!shell); mitre_->setVisible(!shell); bEdge_->setVisible(!shell && !bl); bFace_->setVisible(!bl);   /* Trim: set below */
    if (bl) { prop_->setText("Keep original tool solid"); mitre_->setText("Keep original target solid"); prop_->setEnabled(fl_flip != 0); mitre_->setEnabled(fl_flip != 0); }
    else { prop_->setText("Propagate along tangencies"); mitre_->setText("Mitered corners"); prop_->setEnabled(true); mitre_->setEnabled(true); }
    bool trim = fl_cham == FL_TRIM, tsurf = trim && fl_sub != 1;
    planeGroup_->setVisible(trim && !tsurf); surfGroup_->setVisible(tsurf);
    if (tsurf) { int t = fl_trim_surf_ent(); surfLab_->setText(t < 0 ? "(None)" : (t & 0x40000000) ? QString::asprintf("Sheet %d", (t & ~0x40000000) + 1) : QString::asprintf("Surface %d", t + 1));
                 useTrimmed_->setChecked(!tr_parent); useParent_->setChecked(tr_parent != 0); }
    for (int i = 0; i < 6; i++) if (!pl_[i]->hasFocus()) pl_[i]->setText(QString::asprintf("%.4g", fl_plane[i]));
    if (trim) { bl = false; nonassoc_->setVisible(true); nonassoc_->setText("Reverse All"); nonassoc_->setChecked(fl_flip != 0); prop_->setVisible(false); mitre_->setVisible(true); mitre_->setText("Split solid"); mitre_->setEnabled(true);
                ovLab_->setVisible(false); overflow_->setVisible(false); bEdge_->setVisible(false); bFace_->setVisible(false); }
    else nonassoc_->setText("Non-associative");
    overflow_->setEnabled(true);
    bool pat = FL_IS_PAT(fl_cham), circ = fl_cham == FL_PATC;
    patGroup_->setVisible(pat);
    if (pat) {
        static const char *rn[6] = { "Direction 1 instances:", "Direction 1 distance:", "Direction 1 angle:", "Direction 2 instances:", "Direction 2 distance:", "Direction 2 angle:" };
        static const char *cn[6] = { "Instances:", "Center X:", "Center Y:", "Angle:", "", "" };
        for (int i = 0; i < 6; i++) { bool vis = !circ || i < 4; patLab_[i]->setVisible(vis); pat_[i]->setVisible(vis); patLab_[i]->setText(circ ? cn[i] : rn[i]); if (!pat_[i]->hasFocus()) pat_[i]->setText(QString::asprintf("%.6g", fl_pat[i])); }
        pat_[3]->setEnabled(!circ || fl_pat[4] == 0);
        patFull_->setVisible(circ); patFull_->setChecked(fl_pat[4] != 0);
        { static const char *rf[5] = { "Direction 1: reverse", "Direction 1: both directions", "Direction 2: reverse", "Direction 2: both directions", "Relative to direction 1" };
          static const char *cf[5] = { "Reverse", "Limit to total sweep angle", "", "", "" };
          for (int i = 0; i < 5; i++) { patFlag_[i]->setVisible(!circ || i < 2); patFlag_[i]->setText(circ ? cf[i] : rf[i]); patFlag_[i]->setChecked(((int)fl_pat[6] >> i) & 1); }
          patFlag_[1]->setEnabled(!circ || fl_pat[4] == 0); }
        if (comboMode_ != 3) { comboMode_ = 3; overflow_->clear(); overflow_->addItems({ "Solid body boss", "Solid body cut" }); }
        overflow_->setCurrentIndex(fl_p.overflow); ovLab_->setText("Type:"); ovLab_->setVisible(true); overflow_->setVisible(true);
        overflow_->setEnabled(fl_edit_idx != FL_PE_IDX);   /* a stored Pattern of ops: each op's own boss / cut counts (FUN_1800e5470), not this */
        nonassoc_->setVisible(false); prop_->setVisible(false); mitre_->setVisible(false); bEdge_->setVisible(false); bFace_->setVisible(false);
    }
    bool draft = fl_cham == FL_DRAFT;
    refGroup_->setVisible(draft && !fl_sub); if (draft) refLab_->setText(fl_draft_ref_set() ? "Face 1" : "(None)");
    dplGroup_->setVisible(draft && fl_sub == 1); ddirGroup_->setVisible(draft && fl_sub == 2);
    if (draft && fl_sub == 1) for (int i = 0; i < 6; i++) if (!dpl_[i]->hasFocus()) dpl_[i]->setText(QString::asprintf("%.4g", dr_dpl[3 + i]));
    if (draft && fl_sub == 2) ddirLab_->setText(QString::asprintf("%.4g, %.4g, %.4g", dr_dpl[0], dr_dpl[1], dr_dpl[2]));
    if (draft) { prop_->setVisible(true); prop_->setText("Propagate along tangencies"); mitre_->setVisible(false); nonassoc_->setVisible(true); nonassoc_->setText("Reverse"); nonassoc_->setChecked(fl_flip != 0); ovLab_->setVisible(false); overflow_->setVisible(false); bEdge_->setVisible(fl_sub == 2); bBody_->setEnabled(false); prop_->setVisible(fl_sub == 0); }   /* Propagate: Draft to Face only (the BAMLs) */
    else bBody_->setEnabled(true);
    radGroup_->setVisible(!bl && !trim && !pat);
    if (!trim && !draft && !pat) { ovLab_->setVisible(!fl_cham || shell || bl); overflow_->setVisible(!fl_cham || shell || bl); }
    d2Lab_->setVisible(shell ? fl_p.overflow != 0 : fl_cham >= 2 && !bl); d2_->setVisible(shell ? fl_p.overflow != 0 : fl_cham >= 2 && !bl); switch_->setVisible(fl_cham >= 2 && !shell && !bl);
    radLab_->setVisible(!shell || fl_p.overflow != 1); radius_->setVisible(!shell || fl_p.overflow != 1);
    if (shell) { radGroup_->setTitle("Thickness"); radLab_->setText("Direction 1:"); d2Lab_->setText("Direction 2:"); }
    if (!shell && !bl) {
        radGroup_->setTitle(fl_cham == 0 ? "Radius" : fl_cham == 1 ? "Distance" : fl_cham == 2 ? "Distance" : "Distance");
        radLab_->setText(fl_cham == 0 ? "Radius" : fl_cham == 2 ? "Distance 1:" : fl_cham == 3 ? "Distance:" : "Distance:");
        d2Lab_->setText(fl_cham == 3 ? "Angle:" : "Distance 2:");
    }
    if (draft) { radGroup_->setTitle("Angle"); radLab_->setText("Angle:"); d2Lab_->setVisible(false); d2_->setVisible(false); switch_->setVisible(false); }
    if (!radius_->hasFocus()) radius_->setText(pnum(fl_p.radius));
    if (!d2_->hasFocus()) d2_->setText(pnum(fl_p.d2));
    autoPrev_->setChecked(fl_prev); prevBtn_->setEnabled(!fl_prev);       /* IsEnabled = !Preview (BooleanNegationConverter) */
    bool var = fl_cham == FL_VAR, fxf = fl_cham == FL_FXF;
    flowGroup_->setVisible(var); vertGroup_->setVisible(var); for (int i = 4; i < 7; i++) vrBtn_[i]->setVisible(var);
    fxTypeGroup_->setVisible(fxf); sel2Group_->setVisible(fxf); widthGroup_->setVisible(fxf); holdGroup_->setVisible(fxf);
    selGroup_->setTitle(fxf ? "Selection 1" : "Selection");
    if (var || fxf) { d2Lab_->setVisible(false); d2_->setVisible(false); switch_->setVisible(false); }
    if (var) { flowLin_->setChecked(vr_flow == 0); flowSmooth_->setChecked(vr_flow == 1); mitre_->setVisible(false); ovLab_->setVisible(true); overflow_->setVisible(true); radGroup_->setTitle("Radius"); radLab_->setText("Default:");
               for (int i = 0; i < 7; i++) vrBtn_[i]->setEnabled(vr_mode == 0 && i != 1 && i != 2);   /* Dynamic / Position greyed: the marker slide FUN_180042bb0 is NOT DECODED */ bEdge_->setVisible(true); bFace_->setVisible(false); bBody_->setVisible(false); }   /* edges only (FUN_1801c6230) */
    else bBody_->setVisible(true);
    if (fxf) { for (int i = 0; i < 3; i++) fxType_[i]->setChecked(fx_type == i); for (int i = 0; i < 2; i++) { fxHold_[i]->setChecked(fx_hold == i); fxHold_[i]->setEnabled(fx_type == 2); }
               mitre_->setVisible(false); ovLab_->setVisible(false); overflow_->setVisible(false); radGroup_->setTitle("Radius"); radLab_->setText("Radius"); radGroup_->setEnabled(fx_type == 0);
               widthGroup_->setEnabled(fx_type == 1); list3_->setEnabled(fx_type == 2); add3_->setEnabled(fx_type == 2); resel3_->setEnabled(fx_type == 2); curv_->setChecked(fx_curv != 0);
               if (!width_->hasFocus()) width_->setText(pnum(fx_width)); if (!ratio_->hasFocus()) ratio_->setText(pnum(fx_ratio));
               bEdge_->setVisible(fx_stage == 2); bFace_->setVisible(fx_stage != 2); bBody_->setVisible(false); helpBtn_->setEnabled(vr_mode == 0); }
    else radGroup_->setEnabled(true);
    if (fxf) { fillList(list_, 1, fl_npk[0]); fillList(list2_, 0, 0); fillList(list3_, 2, fl_npk[0] + fl_npk[1]); }
    else {
    list_->clear();
    for (int i = 0; i < fl_list_n(); i++) { char b[32]; int t, k; fl_list_item(i, b, sizeof b, &t, &k);
        auto *it = new QListWidgetItem(QString::fromUtf8(b)); list_->addItem(it); it->setSelected(fl_list_selected(i) != 0); } }
    const char *e[FLV_N]; fl_validate(e);
    setErr(name_, e[FLV_NAME], nameLab_); setErr(list_, e[FLV_LIST]); setErr(radius_, e[FLV_RADIUS], radLab_); setErr(d2_, e[FLV_D2], d2Lab_);
    if (draft && fl_sub == 1) setErr(dpl_[3], e[FLV_D2]);   /* sld 2012 on the plane */
    setErr(list2_, e[FLV_LIST2]); setErr(list3_, e[FLV_LIST3]); setErr(width_, fxf ? e[FLV_D2] : nullptr, widthLab_); setErr(ratio_, e[FLV_RATIO], ratioLab_);
    bool err = false; for (int i = 0; i < FLV_N; i++) if (e[i]) err = true;
    ok_->setEnabled(!err); okNew_->setEnabled(!err);
    okNew_->setText(fl_edit_idx >= 0 ? "OK-Regen" : "OK-New");           /* HasOKNewButton = !ModifyParams, HasOKRegenButton = ModifyParams */
    warn_->setText(QString::fromUtf8(fl_warn)); warn_->setVisible(fl_warn[0] != 0);
    filling_ = false;
}
