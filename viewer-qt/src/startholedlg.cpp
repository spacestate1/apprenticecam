#include <QFileDialog>
#include "startholedlg.h"
#include <QButtonGroup>
#include <QCheckBox>
#include <QGroupBox>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QTreeWidget>
#include <cmath>
/* mcmillres 732 (tools/pe_dialogs.py): the controls at their template positions. Init FUN_180092680 / enables FUN_180092390 / library text
   FUN_180092ab0 / title FUN_180092b60 / OK FUN_180092790 (decomp/mcmill_all.c l.97824-98275; formats/ops_2d_misc.md 3.3) */
StartHoleDialog::StartHoleDialog(QWidget *parent) : FloatDlg("Drill Start Holes", parent) {
    setObjectName("starthole");
    auto R = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    QWidget *p = body();
    auto lab = [&](const char *t, QRect r) { auto *l = new QLabel(t, p); l->setGeometry(r); return l; };
    auto num = [&](QRect r, double *v) { auto *x = new QLineEdit(p); x->setGeometry(r);
        connect(x, &QLineEdit::editingFinished, this, [this, x, v] { if (filling_) return; bool ok; double d = x->text().toDouble(&ok); if (ok) *v = d; refresh(); });
        fill_.push_back([x, v] { if (!x->hasFocus()) x->setText(QString::number(*v, 'g', 10)); }); return x; };
    lab("Operations to drill start holes", R(12, 10, 166, 8));
    tree_ = new QTreeWidget(p); tree_->setObjectName("shops"); tree_->setGeometry(R(12, 21, 166, 247)); tree_->setHeaderHidden(true);
    tree_->setSelectionMode(QAbstractItemView::ExtendedSelection);   /* COpMgrTree: the groups and ops but the drill / no-NCI ops (FUN_180092500) */
    connect(tree_, &QTreeWidget::itemSelectionChanged, this, [this] {
        if (filling_) return;
        memset(sh_d.sel, 0, sizeof sh_d.sel);
        for (auto *it : tree_->selectedItems()) { int i = it->data(0, Qt::UserRole).toInt(); if (i >= 0 && i < (int)sizeof sh_d.sel) sh_d.sel[i] = 1; } });
    lab("Additional diameter amount", R(193, 21, 106, 10)); num(R(301, 19, 40, 12), &sh_d.dia)->setObjectName("dia");
    lab("Additional depth amount", R(193, 41, 106, 10)); num(R(301, 39, 40, 12), &sh_d.depth)->setObjectName("depth");
    auto *g = new QGroupBox("Basic or Advanced", p); g->setGeometry(R(194, 62, 150, 70)); g->lower();
    auto *bg = new QButtonGroup(this);
    /* the template's radios are multiline (BS_MULTILINE, 140 x 20): the button and a word-wrapped label that clicks it */
    auto *b0 = new QRadioButton(p); b0->setGeometry(R(200, 78, 10, 20));
    auto *b1 = new QRadioButton(p); b1->setGeometry(R(200, 104, 10, 21));
    struct ClickLab : QLabel { QRadioButton *b; ClickLab(const char *t, QWidget *w, QRadioButton *r) : QLabel(t, w), b(r) { setWordWrap(true); }
                               void mousePressEvent(QMouseEvent *) override { b->click(); } };
    (new ClickLab("Basic - create drill operations only - no spot or step drilling", p, b0))->setGeometry(R(211, 78, 129, 20));
    (new ClickLab("Advanced - display advanced options dialog after selecting OK button", p, b1))->setGeometry(R(211, 104, 129, 21));
    bg->addButton(b0, 0); bg->addButton(b1, 1);
    connect(bg, &QButtonGroup::idToggled, this, [this](int id, bool on) { if (filling_ || !on) return; sh_d.adv = id; refresh(); });
    fill_.push_back([b0, b1] { (sh_d.adv ? b1 : b0)->setChecked(true); });
    auto *lg = new QGroupBox("Tool library", p); lg->setGeometry(R(194, 142, 150, 54)); lg->lower();
    auto *sel = new QPushButton(p); sel->setGeometry(R(202, 156, 134, 14)); sel->setAutoDefault(false); sel->setObjectName("shlib");
    /* Select... (FUN_1800929b0): get_filename(ToolPrefix(), the shown library, tool_suffix) - the Tool Manager's open dialog and filter here
       (toolmgr.cpp fileAct 1) - and the library text again (FUN_180092ab0); the run uses it (cui_autodrill.c ad_run's SetToolLibrary) */
    connect(sel, &QPushButton::clicked, this, [this] {
        char dir[1100]; tm_lib_dir(dir, sizeof dir);
        QString p = QFileDialog::getOpenFileName(this, QString(), sh_d.lib[0] ? QString::fromUtf8(sh_d.lib) : QString::fromUtf8(dir), "TOOLDB Files (*.tooldb);;All Files (*)");
        if (p.isEmpty()) return;
        snprintf(sh_d.lib, sizeof sh_d.lib, "%s", p.toUtf8().constData()); refresh(); });
    auto *tl = lab("Diameter match tolerance", R(202, 178, 90, 8)); auto *tol = num(R(294, 176, 40, 12), &sh_d.tol); tol->setObjectName("tol");
    auto *cl = lab("Comment", R(194, 204, 144, 8));
    auto *cm = new QPlainTextEdit(p); cm->setGeometry(R(194, 216, 150, 51)); cm->setObjectName("comment");
    connect(cm, &QPlainTextEdit::textChanged, this, [this, cm] { if (filling_ || sh_d.adv) return; snprintf(sh_d.comment, sizeof sh_d.comment, "%s", cm->toPlainText().left(0x77).toUtf8().constData()); });
    auto *bat = new QCheckBox("To batch", p); bat->setGeometry(R(14, 282, 82, 10)); bat->setEnabled(false);
    bat->setToolTip("apprenticeCAM: To batch (op +0x291, the batch list) is NOT PORTED.");
    /* FUN_180092390: Advanced greys the comment (its text kept aside), the library, its label and the tolerance; FUN_180092ab0: the Select...
       button shows the library's file name (after the last '\\'), nothing when Advanced */
    fill_.push_back([sel, tl, tol, cl, cm, lg] {
        bool basic = !sh_d.adv; for (QWidget *w : { (QWidget *)tl, (QWidget *)tol, (QWidget *)cl, (QWidget *)cm, (QWidget *)lg }) w->setEnabled(basic);
        sel->setEnabled(basic);
        QString f = QString::fromUtf8(sh_d.lib); int k = f.lastIndexOf('/'); if (k < 0) k = f.lastIndexOf('\\');
        sel->setText(basic ? f.mid(k + 1) : QString());
        QString want = basic ? QString::fromUtf8(sh_d.comment) : QString(); if (cm->toPlainText() != want) cm->setPlainText(want); });
    auto btn = [&](const char *t, QRect r) { auto *x = new QPushButton(t, p); x->setGeometry(r); x->setAutoDefault(false); return x; };
    auto *ok = btn("OK", R(233, 280, 36, 18)), *cancel = btn("Cancel", R(272, 280, 36, 18)), *help = btn("Help", R(311, 280, 36, 18));
    help->setEnabled(false); ok->setObjectName("ok"); cancel->setObjectName("cancel");
    setBodySize(R(0, 0, 354, 305).size()); setClosable(true);
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { starthole_cancel(); }); });
    connect(cancel, &QPushButton::clicked, this, [this] { run([] { starthole_cancel(); }); });
    connect(ok, &QPushButton::clicked, this, [this] { ok_(); });
}
void StartHoleDialog::ok_() { if (QWidget *f = focusWidget()) f->clearFocus(); run([] { starthole_ok(); }); }
void StartHoleDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); emit changed(); }
void StartHoleDialog::refresh() {
    if (!show_starthole) return;
    filling_ = true;
    /* the tree: the toolpath group, its listed ops (title FUN_180092b60: "Drill Start Holes - <post> - <NC name>": post / NC name NOT shown here) */
    tree_->clear();
    auto *top = new QTreeWidgetItem(tree_, QStringList(QString::fromUtf8(tp_grp_name))); top->setData(0, Qt::UserRole, -1); top->setFlags(Qt::ItemIsEnabled);
    for (int i = 0; i < F.nops; i++) if (sh_listed(i)) {
        char t[300]; snprintf(t, sizeof t, "%d - %s%s%s", i + 1, F.ops[i].type, F.ops[i].comment[0] ? " - " : "", F.ops[i].comment);
        auto *it = new QTreeWidgetItem(top, QStringList(QString::fromUtf8(t))); it->setData(0, Qt::UserRole, i);
        if (i < (int)sizeof sh_d.sel && sh_d.sel[i]) it->setSelected(true);
    }
    tree_->expandAll();
    for (auto &f : fill_) f();
    filling_ = false;
}
