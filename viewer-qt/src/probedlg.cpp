#include "probedlg.h"
#include "bpdlg.h"
#include <QTreeWidget>
#include <QHeaderView>
#include <QPushButton>
#include <QComboBox>
#include <QLabel>
#include <cstdio>
#include <cstring>
#include <QTimer>
#include <QMap>

/* mcproberes dialog 101 "Probing Dialog" (445 x 277 du; ~/mastercam-re/work/probe/res/mcproberes_dialogs.tsv): 1001 "Probe Tree Ctrl
   Placeholder" 7,32 240x238 = Renishaw's pvwProgramViewer (CMCProbeDlg::CreatePPActiveXControls, mcprobe l.5357-5390), 1002 "Probe
   Property Ctrl Placeholder" 265,32 173x107 = pvwStatementViewer, 1003 "Probe Property Help Ctrl Placeholder" 266,147 172x97 (what
   it shows NOT DECODED: left empty), OK 281,252 / Cancel 321,252 / Apply 361,252 / Help 402,252 (36 x 18). The band above y 32 holds
   CMCProbeDlg's toolbars (mcproberes toolbars; NOT PORTED: the statement insert commands, phase C).
   Apply (12321): enabled in the resource, and no handler for it in dialog 101's message map chain (CMCProbeDlg 0x180035d10 ->
   MCDialog -> UIDialog): clicking it does nothing (formats/probe.md 16.2) - so here. Help (9): MCDialog OnHelp -> LaunchHelp ->
   get_dialog_help(26, 101) = "MCProbe.chm" context 101 (McProbe\Probing_Dialog_box.htm); the app has no help viewer (as the backplot
   Help, cui_backplot.c): NOT PORTED, disabled.
   Inside the two ActiveX panes (ours, marked; Renishaw's own drawing NOT DECODED): a tree of the statements by name, a two-column grid
   (name, value) grouped under the registered parent property's name; enum values in a combo of the class's items, numbers / positions /
   strings edited as text (cui_probe.c pd_set_prop; strings: CprpPropString's edit box rules, probe_data.c prb_string_set); an editable
   TOLERANCE gets one child row per upper / lower / value field (pd_tol_field; the viewers' own layout NOT DECODED). */
ProbeDialog::ProbeDialog(QWidget *parent) : FloatDlg("Probing Dialog", parent) {
    setObjectName("probedlg");
    QRect all = chainDu(this, 0, 0, 445, 277);
    setBodySize(all.size());
    QWidget *b = body();
    tree_ = new QTreeWidget(b); tree_->setGeometry(chainDu(this, 7, 32, 240, 238)); tree_->setHeaderHidden(true); tree_->setObjectName("probetree");
    grid_ = new QTreeWidget(b); grid_->setGeometry(chainDu(this, 265, 32, 173, 107)); grid_->setColumnCount(2); grid_->setHeaderHidden(true);
    grid_->setObjectName("probegrid");
    auto *help = new QLabel(b); help->setGeometry(chainDu(this, 266, 147, 172, 97)); help->setFrameShape(QFrame::StyledPanel);
    const char *bt[4] = { "OK", "Cancel", "Apply", "Help" }; int bx[4] = { 281, 321, 361, 402 };
    QPushButton *pb[4];
    for (int k = 0; k < 4; k++) { pb[k] = new QPushButton(bt[k], b); pb[k]->setGeometry(chainDu(this, bx[k], 252, 36, 18)); }
    pb[3]->setEnabled(false);   /* Apply stays enabled with no action (no handler in Mastercam's message map) */
    connect(pb[0], &QPushButton::clicked, this, [this] { run([] { probedlg_ok(); }); });
    connect(pb[1], &QPushButton::clicked, this, [this] { run([] { probedlg_cancel(); }); });
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { probedlg_cancel(); }); });
    connect(tree_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it, QTreeWidgetItem *) {
        if (filling_ || !it) return; int r = it->data(0, Qt::UserRole).toInt(); run([r] { pd_select(r); }); });
    connect(grid_, &QTreeWidget::itemChanged, this, [this](QTreeWidgetItem *it, int col) {
        if (filling_ || col != 1) return;
        uint32_t id = it->data(1, Qt::UserRole).toUInt(); QByteArray v = it->text(1).toUtf8();
        QByteArray spec = it->data(0, Qt::UserRole + 1).toByteArray();   /* a tolerance field row: "E:field" */
        if (!spec.isEmpty()) v = spec + "=" + v;
        run([id, v] { pd_set_prop(id, v.constData()); });
    });
    bp_widget_font(this);
}
/* the change, then the panes rebuilt after the signal that caused it returned (a pane's own widget may be the sender) */
void ProbeDialog::run(const std::function<void()> &fn) {
    if (withGL) withGL(fn); else fn();
    QTimer::singleShot(0, this, [this] { refresh(); emit changed(); });
}
void ProbeDialog::refresh() {
    if (!show_probedlg) return;
    filling_ = true;
    tree_->clear();
    QTreeWidgetItem *parents[64] = {}; QTreeWidgetItem *cur = nullptr;
    for (int r = 0; r < pd_row_count(); r++) {
        char t[300]; pd_row_text(r, t, sizeof t); int d = pd_row_depth(r); if (d > 63) d = 63;
        QTreeWidgetItem *it = d > 0 && parents[d - 1] ? new QTreeWidgetItem(parents[d - 1]) : new QTreeWidgetItem(tree_);
        it->setText(0, QString::fromUtf8(t)); it->setData(0, Qt::UserRole, r); parents[d] = it;
        if (r == pd_sel) cur = it;
    }
    tree_->expandAll(); if (cur) tree_->setCurrentItem(cur);
    grid_->clear();
    QMap<QString, QTreeWidgetItem *> groups;   /* one group per parent property, in first-seen order (ours) */
    for (int k = 0; k < pd_prop_count(); k++) {
        char g[300], nm[300], v[400]; pd_prop_group(k, g, sizeof g); pd_prop_name(k, nm, sizeof nm); pd_prop_value(k, v, sizeof v);
        QString gs = QString::fromUtf8(g); QTreeWidgetItem *grp = nullptr;
        if (!gs.isEmpty()) { grp = groups.value(gs); if (!grp) { grp = new QTreeWidgetItem(grid_, QStringList(gs)); groups.insert(gs, grp); } }
        auto *it = grp ? new QTreeWidgetItem(grp) : new QTreeWidgetItem(grid_);
        it->setText(0, QString::fromUtf8(nm)); it->setData(1, Qt::UserRole, (uint)pd_prop_id(k));
        bool ed = pd_prop_editable(k);
        if (pd_prop_is_enum(k) && ed) {
            auto *cb = new QComboBox(grid_); int cur_i = -1;
            for (int e = 0; e < pd_enum_count(k); e++) { int val = 0; char t[300]; pd_enum_item(k, e, &val, t, sizeof t); cb->addItem(QString::fromUtf8(t), val); if (!strcmp(t, v)) cur_i = e; }
            cb->setCurrentIndex(cur_i);
            uint32_t id = pd_prop_id(k);
            connect(cb, QOverload<int>::of(&QComboBox::activated), this, [this, cb, id](int i) {
                if (filling_) return; char t[32]; snprintf(t, sizeof t, "%d", cb->itemData(i).toInt()); std::string s(t);
                run([id, s] { pd_set_prop(id, s.c_str()); }); });
            grid_->setItemWidget(it, 1, cb);
        } else {
            it->setText(1, QString::fromUtf8(v));
            int nf = pd_tol_fields(k);
            if (ed && !nf) it->setFlags(it->flags() | Qt::ItemIsEditable); else if (!ed) it->setDisabled(true);
            for (int j = 0; j < nf; j++) {
                char sp[64], lb[64], fv[64]; int fe = 0; pd_tol_field(k, j, sp, sizeof sp, lb, sizeof lb, fv, sizeof fv, &fe);
                auto *c = new QTreeWidgetItem(it); c->setText(0, QString::fromUtf8(lb)); c->setText(1, QString::fromUtf8(fv));
                c->setData(1, Qt::UserRole, (uint)pd_prop_id(k)); c->setData(0, Qt::UserRole + 1, QByteArray(sp));
                if (fe) c->setFlags(c->flags() | Qt::ItemIsEditable); else c->setDisabled(true);
            }
        }
    }
    grid_->expandAll(); grid_->resizeColumnToContents(0);
    filling_ = false;
}
