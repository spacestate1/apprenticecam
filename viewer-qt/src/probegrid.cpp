#include "probegrid.h"
#include "bpdlg.h"
#include "icons.h"
#include <QComboBox>
#include <QDialog>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QPainter>
#include <QPushButton>
#include <QRegularExpression>
#include <QCheckBox>
#include <QScrollBar>
#include <QStyledItemDelegate>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>
#include <cstring>

QPixmap probeCell(const QString &strip, int k, int w, int h) {
    static QHash<QString, QPixmap> c;
    if (!c.contains(strip)) c.insert(strip, Icons::hasImage("#file:" + strip) ? Icons::image("#file:" + strip) : QPixmap());
    const QPixmap &p = c[strip];
    return p.isNull() || (k + 1) * w > p.width() ? QPixmap() : p.copy(k * w, 0, w, h);
}
QString probeStr(int id) { const char *s = pd_string(id); return s && *s ? QString::fromUtf8(s) : QString("(%1)").arg(id); }

namespace {
/* name at +5; a position's three fields side by side; line ends in a value = rows of a tolerance */
class GridDelegate : public QStyledItemDelegate {
public:
    using QStyledItemDelegate::QStyledItemDelegate;
    QSize sizeHint(const QStyleOptionViewItem &o, const QModelIndex &ix) const override {
        int n = 1 + int(ix.sibling(ix.row(), 1).data().toString().count('\n')); return QSize(40, n * (o.fontMetrics.height() + 2) + 3);
    }
    void paint(QPainter *p, const QStyleOptionViewItem &o0, const QModelIndex &ix) const override {
        QStyleOptionViewItem o = o0; initStyleOption(&o, ix);
        QString t = o.text; o.text.clear(); o.widget->style()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);
        p->save(); p->setFont(o.font);
        bool sel = (o.state & QStyle::State_Selected) && ix.column() == 0;
        p->setPen(o.palette.color(ix.flags() & Qt::ItemIsEnabled ? QPalette::Active : QPalette::Disabled, sel ? QPalette::HighlightedText : QPalette::Text));
        QRect r = o.rect.adjusted(5, 0, -2, 0);
        int dt = ix.data(Qt::UserRole + 2).toInt();
        if (ix.column() == 1 && (dt == 8 || dt == 9) && t.count(", ") == 2) {
            QStringList v = t.split(", "); int w = o.rect.width() / 3;
            for (int q = 0; q < 3; q++) { QRect c(o.rect.left() + q * w, o.rect.top(), w, o.rect.height());
                p->drawText(c.adjusted(5, 0, -2, 0), Qt::AlignVCenter | Qt::AlignLeft, o.fontMetrics.elidedText(v[q], Qt::ElideRight, w - 7));
                if (q) { p->setPen(o.palette.color(QPalette::Mid)); p->drawLine(c.left(), c.top(), c.left(), c.bottom()); p->setPen(o.palette.color(ix.flags() & Qt::ItemIsEnabled ? QPalette::Active : QPalette::Disabled, QPalette::Text)); } }
        } else if (t.contains('\n')) p->drawText(r, Qt::AlignVCenter | Qt::AlignLeft, t);
        else p->drawText(r, Qt::AlignVCenter | Qt::AlignLeft, o.fontMetrics.elidedText(t, Qt::ElideRight, r.width()));
        p->setPen(o.palette.color(QPalette::Mid)); p->drawLine(o.rect.left(), o.rect.bottom(), o.rect.right(), o.rect.bottom());
        if (ix.column() == 1) p->drawLine(o.rect.left(), o.rect.top(), o.rect.left(), o.rect.bottom());
        p->restore();
    }
};

/* prpInPlaceEdit FUN_18002da30: "-" at the start (or "~") toggles the sign, I = mm -> inch, M = inch -> mm (not for angles) */
class NumEdit : public QLineEdit {
public:
    NumEdit(const QString &t, int dt, QWidget *p) : QLineEdit(t, p), dt_(dt) { setFrame(false); }
protected:
    void keyPressEvent(QKeyEvent *e) override {
        QString c = e->text(); QChar k = c.size() == 1 ? c[0].toLower() : QChar();
        if (k == '~' || (k == '-' && (selectionStart() == 0 || cursorPosition() == 0))) {
            QString t = text(); int at = cursorPosition(); if (t.contains('-')) { t.remove('-'); at--; } else { t.prepend('-'); at++; }
            setText(t); setModified(true); setCursorPosition(qMax(0, at)); return; }
        if ((k == 'i' || k == 'm') && dt_ != 1) {
            bool ok; double v = text().toDouble(&ok); double a = qAbs(v);
            if (ok && (k == 'm' ? a > 1e-14 && a < 39370078740158.0 : a > 2.54e-13 && a < 1e15)) { setText(QString::number(v * (k == 'm' ? 25.4 : 1 / 25.4), 'g', 16)); setModified(true); }
            return; }
        if (c.isEmpty() || c[0].isDigit() || c[0] == '.' || c[0] < ' ' || c[0] == QChar(0x7f)) QLineEdit::keyPressEvent(e);
    }
private:
    int dt_;
};
}

/* ---- the list: CpvwPropertySelector (PP_pvwProgViewer FUN_18006f4a0): the statements with their icons, below them their properties; nothing to
   choose: one line, string 3079, and the list greyed. A double click on a line takes it (FUN_18006a6a0); the menu FUN_18006af20: Select (3121,
   bold) and Select nominal value (3122, with a nominal only); the tooltip of a line with a nominal: string 3124 / 3123 */
ProbeSelector::ProbeSelector(QWidget *parent) : QTreeWidget(parent) {
    setHeaderHidden(true); setObjectName("probeselector"); setIconSize(QSize(16, 16)); setIndentation(16); setUniformRowHeights(true); setContextMenuPolicy(Qt::CustomContextMenu);
    connect(this, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it, int) { take(it, false); });
    connect(this, &QTreeWidget::customContextMenuRequested, this, &ProbeSelector::menu);
}
void ProbeSelector::fill(uint stmt, uint pid) {
    clear(); int n = pd_sel_fill(stmt, pid); bool deep = false; QTreeWidgetItem *par = nullptr;
    for (int i = 0; i < n; i++) {
        const PdSelRow *r = pd_sel_row(i); auto *it = r->depth && par ? new QTreeWidgetItem(par) : new QTreeWidgetItem(this); if (!r->depth) par = it; else deep = true;
        it->setText(0, QString::fromUtf8(r->name)); it->setData(0, Qt::UserRole, r->leaf ? i : -1); it->setData(0, Qt::UserRole + 1, r->has_nominal);
        if (!r->depth) { QPixmap ic = probeCell("ppres_BMP_104.png", pd_icon(r->type), 16, 16); if (!ic.isNull()) it->setIcon(0, ic); }
        if (r->leaf && r->has_nominal) {
            char t[600]; QString f = probeStr(strpbrk(r->nominal, ".e") ? 3124 : 3123).replace("\\n", "\n"); pd_sel_rowtext(i, t, sizeof t);
            int a = f.indexOf("%s"); if (a >= 0) f.replace(a, 2, QString::fromUtf8(t)); a = f.indexOf(QRegularExpression("%[gd]")); if (a >= 0) f.replace(a, 2, r->nominal);
            it->setToolTip(0, f); }
    }
    setRootIsDecorated(deep); setEnabled(n > 0); if (!n) new QTreeWidgetItem(this, { probeStr(3079) });
}
void ProbeSelector::take(QTreeWidgetItem *it, bool nominal) { int i = it ? it->data(0, Qt::UserRole).toInt() : -1; if (i >= 0 && isEnabled() && chosen) chosen(i, nominal); }
void ProbeSelector::menu(const QPoint &p) {
    QTreeWidgetItem *it = itemAt(p); if (!it || it->data(0, Qt::UserRole).toInt() < 0) return;
    QMenu m(this); QAction *a = m.addAction(probeStr(3121)), *b = nullptr; m.setDefaultAction(a);
    if (it->data(0, Qt::UserRole + 1).toBool()) { m.addSeparator(); b = m.addAction(probeStr(3122)); }
    inMenu_ = true; QAction *x = m.exec(viewport()->mapToGlobal(p)); inMenu_ = false;
    if (x) take(it, x == b);
}
void ProbeSelector::focusOutEvent(QFocusEvent *e) { QTreeWidget::focusOutEvent(e); if (!inMenu_ && left) left(); }
void ProbeSelector::keyPressEvent(QKeyEvent *e) {
    if (left && e->key() == Qt::Key_Escape) { left(); return; }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) { take(currentItem(), false); return; }
    QTreeWidget::keyPressEvent(e);
}

/* ---- CprpInfoViewer (FUN_18002af50, FUN_18002b6f0): a group box "Help information" (string 32005) around the text. The pictures above it are
   enhanced metafiles in Renishaw's DLLs: NOT PORTED */
ProbeHelp::ProbeHelp(QWidget *parent) : QGroupBox(parent) { setObjectName("probehelp"); l_ = new QLabel(this); l_->setWordWrap(true); l_->setAlignment(Qt::AlignTop | Qt::AlignLeft); }
void ProbeHelp::setText(const QString &t) { setTitle(probeStr(32005)); l_->setText(QString(t).replace("\\n", "\n")); }   /* (the strings are read when the dialog opens) */
QString ProbeHelp::text() const { return l_->text(); }
void ProbeHelp::resizeEvent(QResizeEvent *e) { QGroupBox::resizeEvent(e); l_->setGeometry(contentsRect().adjusted(6, 4, -6, -4)); }

/* ------------------------------------------------------------------------------------------------ the grid */
ProbeGrid::ProbeGrid(QWidget *parent) : QTreeWidget(parent) {
    setColumnCount(2); setHeaderHidden(true); setObjectName("probegrid"); setItemDelegate(new GridDelegate(this));
    setEditTriggers(QAbstractItemView::NoEditTriggers); setIndentation(12); header()->setStretchLastSection(true); setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    connect(this, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it, QTreeWidgetItem *) { if (!filling_ && it) openEditor(it->data(0, Qt::UserRole).toInt()); });
    auto cat = [this](QTreeWidgetItem *it) { if (filling_) return; uint id = it->data(1, Qt::UserRole).toUInt(); pd_cat_toggle(id); };
    connect(this, &QTreeWidget::itemCollapsed, this, cat); connect(this, &QTreeWidget::itemExpanded, this, cat);
}
/* the tolerance menu (PP_pvwProgViewer FUN_1800766f0): None, Default, Custom, the current one ticked; a rectangular / true position row has
   its Default and Custom twice, one for each shape (the other shape's are greyed for a statement made in this session: pd_tol_can_shape) */
void ProbeGrid::tolMenu(uint id, int k, const QPoint &p) {
    QMenu m(this); int st = pd_tol_state(k), sh = pd_tol_shape(k);
    bool sw = pd_tol_can_shape();
    auto add = [&](int s, int to, int shape) { bool here = !shape || shape == sh; QAction *a = m.addAction(probeStr(s)); a->setCheckable(true); a->setChecked(here && st == to); a->setEnabled(here || sw); connect(a, &QAction::triggered, this, [this, id, to, shape] { run([id, to, shape] { pd_tol_mark(id, to, shape); }); }); };
    add(3105, 2, 0);
    if (!sh) { add(3102, 1, 0); add(3099, 0, 0); }
    else { add(3103, 1, 1); add(3104, 1, 2); add(3100, 0, 1); add(3101, 0, 2); }
    m.exec(p);
}
/* "Select a Co-ordinate System" (dialog 2134, 415 x 202 du): the list, OK, Cancel. Its further columns (prgCSListCtrl) and "Create New
   CS..." are NOT PORTED */
void ProbeGrid::csSelect(uint id) {
    QDialog d(this); d.setWindowTitle("Select a Co-ordinate System"); d.resize(chainDu(this, 0, 0, 415, 202).size());
    auto *v = new QVBoxLayout(&d); auto *l = new QListWidget(&d); v->addWidget(l, 1); QByteArray now = pd_cs_now(id);
    for (int i = 0; i < pd_cs_count(); i++) { l->addItem(QString::fromUtf8(pd_cs_name(i))); if (now == pd_cs_name(i)) l->setCurrentRow(i); }
    auto *h = new QHBoxLayout; v->addLayout(h); h->addStretch(1); auto *nw = new QPushButton("Create New CS...", &d), *ok = new QPushButton("OK", &d), *no = new QPushButton("Cancel", &d); nw->setEnabled(false); h->addWidget(nw); h->addWidget(ok); h->addWidget(no);
    connect(ok, &QPushButton::clicked, &d, &QDialog::accept); connect(no, &QPushButton::clicked, &d, &QDialog::reject); connect(l, &QListWidget::itemDoubleClicked, &d, &QDialog::accept);
    if (d.exec() != QDialog::Accepted || !l->currentItem()) return;
    QByteArray n = l->currentItem()->text().toUtf8(); run([id, n] { pd_cs_set(id, n.constData()); });
}
/* a value in error is red (FUN_180056a60), its tooltip the message; a warning has the tooltip only. A closed category with an error / a warning below
   it: red / its tooltip string 32004, 32016 (FUN_18003c0b0) */
void ProbeGrid::fill() {
    filling_ = true; if (list_) { list_->deleteLater(); list_ = nullptr; }
    int sy = verticalScrollBar()->value();
    clear(); rows_.clear(); int n = pd_gcode_sel() ? 0 : pd_prop_count();
    QTreeWidgetItem *parents[16] = {}, *cur = nullptr; int cmark[16] = {};
    const QColor red(255, 0, 0);
    for (int k = 0; k < n; k++) {
        char nm[300], v[800], tip[800]; pd_prop_name(k, nm, sizeof nm); pd_prop_value(k, v, sizeof v); int d = qMin(pd_prop_depth(k), 15);
        auto *it = d > 0 && parents[d - 1] ? new QTreeWidgetItem(parents[d - 1]) : new QTreeWidgetItem(this);
        parents[d] = it; rows_ << it;
        it->setText(0, QString::fromUtf8(nm)); it->setData(0, Qt::UserRole, k); it->setData(1, Qt::UserRole, (uint)pd_prop_id(k));
        if (pd_prop_is_cat(k)) {
            it->setFirstColumnSpanned(true); it->setExpanded(!pd_prop_closed(k)); it->setChildIndicatorPolicy(QTreeWidgetItem::ShowIndicator);
            int m = pd_prop_closed(k) ? pd_cat_mark(k) : 0; if (m) { it->setToolTip(0, probeStr(m == 1 ? 32004 : 32016)); if (m == 1) it->setForeground(0, red); }
            continue; }
        it->setText(1, QString::fromUtf8(v)); it->setData(1, Qt::UserRole + 2, pd_prop_type(k)); it->setToolTip(0, it->text(0)); it->setToolTip(1, it->text(1));
        if (pd_prop_readonly(k)) it->setFlags(it->flags() & ~Qt::ItemIsEnabled);
        int m = pd_prop_mark(pd_prop_id(k), tip, sizeof tip);
        if (m) { it->setToolTip(1, QString::fromUtf8(tip)); if (m == 1 && !pd_prop_readonly(k)) it->setForeground(1, red); }
        if (d > 0 && parents[d - 1] && !pd_prop_is_cat(parents[d - 1]->data(0, Qt::UserRole).toInt())) parents[d - 1]->setExpanded(true);
        if (pd_prop_id(k) == curProp_) cur = it;
    }
    verticalScrollBar()->setValue(sy);
    if (cur) setCurrentItem(cur);
    filling_ = false;
    if (cur) openEditor(cur->data(0, Qt::UserRole).toInt()); else if (help) help->setText(QString::fromUtf8(pd_help(0)));
}
/* under the row, 4 to 8 lines high and as wide as the value; above the row when there is more room (FUN_180074d70) */
void ProbeGrid::openList(uint id) {
    int k = 0; while (k < rows_.size() && pd_prop_id(k) != id) k++;
    if (k == rows_.size()) return;
    if (list_) list_->deleteLater();
    list_ = new ProbeSelector(this); list_->fill(pd_row_id(pd_sel), id); list_->expandAll();
    int lines = 0; for (QTreeWidgetItemIterator i(list_); *i; ++i) lines++;
    QRect r = visualItemRect(rows_[k]); int x = header()->sectionViewportPosition(1), h = list_->sizeHintForRow(0) * qBound(4, lines, 8) + 2 * list_->frameWidth(), H = viewport()->height();
    bool up = r.top() > H - r.bottom() - 1; int room = up ? r.top() : H - r.bottom() - 1; h = qMin(h, room);
    list_->setGeometry(QRect(viewport()->mapTo(this, QPoint(x, up ? r.top() - h : r.bottom() + 1)), QSize(viewport()->width() - x, h)));
    list_->left = [this] { if (list_) { list_->hide(); list_->deleteLater(); list_ = nullptr; } };
    list_->chosen = [this, id](int row, bool) { run([id, row] { pd_sel_choose(id, row); }); };       /* the nominal: not used here (FUN_180075950) */
    list_->show(); list_->raise(); list_->setFocus();
}
void ProbeGrid::openEditor(int k) {
    const char *ht = k >= 0 && k < rows_.size() ? pd_help(pd_prop_id(k)) : ""; if (help) help->setText(QString::fromUtf8(*ht ? ht : pd_help(0)));   /* CprpInfoViewer's text */
    for (QTreeWidgetItem *it : rows_) if (itemWidget(it, 1)) removeItemWidget(it, 1);
    if (list_) { list_->deleteLater(); list_ = nullptr; }
    if (k < 0 || k >= rows_.size() || pd_prop_is_cat(k)) { curProp_ = 0; return; }
    uint32_t id = pd_prop_id(k); curProp_ = id; QTreeWidgetItem *it = rows_[k];
    bool ed = pd_prop_editable(k), ext = pd_prop_extended(k); if (!ed && !ext) return;
    auto *w = new QWidget; w->setAutoFillBackground(true); auto *h = new QHBoxLayout(w); h->setContentsMargins(1, 0, 0, 1); h->setSpacing(1);
    int dt = pd_prop_type(k); QWidget *focus = nullptr;
    auto set = [this, id](const QByteArray &v) { run([id, v] { pd_set_prop(id, v.constData()); }); };
    int nf = ed ? pd_tol_fields(k) : 0;
    if (ed && pd_prop_is_enum(k)) {
        auto *cb = new QComboBox(w); char v[800]; pd_prop_value(k, v, sizeof v); int ci = -1;
        for (int e = 0; e < pd_enum_count(k); e++) { int val = 0; char t[300]; pd_enum_item(k, e, &val, t, sizeof t); cb->addItem(QString::fromUtf8(t), val); if (!strcmp(t, v)) ci = e; }
        cb->setCurrentIndex(ci); cb->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding); cb->setFrame(false); cb->setStyleSheet("QComboBox { padding: 0 2px; }");
        connect(cb, QOverload<int>::of(&QComboBox::activated), this, [cb, set](int i) { set(QByteArray::number(cb->itemData(i).toInt())); });
        h->addWidget(cb); focus = cb;
    } else if (nf) {
        auto *vb = new QVBoxLayout; vb->setContentsMargins(0, 0, 0, 0); vb->setSpacing(0); h->addLayout(vb);
        for (int j = 0; j < nf; j++) {
            char sp[64], lb[64], fv[64]; int fe = 0; pd_tol_field(k, j, sp, sizeof sp, lb, sizeof lb, fv, sizeof fv, &fe);
            auto *e = new NumEdit(QString::fromUtf8(fv), dt, w); e->setToolTip(QString::fromUtf8(lb)); e->setEnabled(fe); e->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding); vb->addWidget(e);
            QByteArray s(sp); connect(e, &QLineEdit::editingFinished, this, [e, s, set] { if (e->isModified()) { e->setModified(false); set(s + "=" + e->text().toUtf8()); } });
            if (!focus) focus = e;
        }
    } else if (ed && (dt == 8 || dt == 9)) {
        QStringList v = it->text(1).split(", "); QList<QLineEdit *> es;
        for (int q = 0; q < 3; q++) { auto *e = new NumEdit(q < v.size() ? v[q] : QString(), dt, w); e->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding); h->addWidget(e, 1); es << e; }
        for (QLineEdit *e : es) connect(e, &QLineEdit::editingFinished, this, [e, es, set] { if (e->isModified()) { e->setModified(false); set((es[0]->text() + ";" + es[1]->text() + ";" + es[2]->text()).toUtf8()); } });
        focus = es[0];
    } else if (ed) {
        bool num = dt >= 1 && dt <= 4; QLineEdit *e = num ? new NumEdit(it->text(1), dt, w) : new QLineEdit(it->text(1), w);
        e->setFrame(false); e->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding); h->addWidget(e);
        connect(e, &QLineEdit::editingFinished, this, [e, set] { if (e->isModified()) { e->setModified(false); set(e->text().toUtf8()); } });
        focus = e;
    } else { auto *l = new QLabel(it->text(1), w); l->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Expanding); l->setIndent(4); h->addWidget(l); }
    if (ext) { auto *x = new QToolButton(w); x->setText("..."); x->setObjectName("probeext"); x->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Expanding); x->setEnabled(pd_ext_enabled(id) || pd_sel_kind(id) || pd_tol_state(k) >= 0);
        connect(x, &QToolButton::clicked, this, [this, id, k, x] { if (pd_tol_state(k) >= 0) tolMenu(id, k, x->mapToGlobal(QPoint(x->width(), x->height() / 2))); else if (pd_cs_prop(id)) csSelect(id); else if (pd_sel_kind(id) == 1) openList(id); else if (pd_sel_kind(id) == 2) run([] { pd_stmt_open(); }); else run([id] { pd_ext(id); }); }); h->addWidget(x); }
    if (focus) w->setFocusProxy(focus);
    setItemWidget(it, 1, w);
}

/* ------------------------------------------------------------------------------------------------ Condition Builder: dialog 3019 (475 x 172 du) */
ProbeCondDialog::ProbeCondDialog(QWidget *parent) : FloatDlg("Condition Builder", parent) {
    setObjectName("probeconddlg"); setBodySize(chainDu(this, 0, 0, 475, 172).size()); QWidget *b = body();
    static const struct { int x, w; const char *t; } box[3] = { { 5, 165, "Condition 1" }, { 175, 126, "Controlling Condition" }, { 306, 165, "Condition 2" } };
    for (auto &q : box) { auto *g = new QGroupBox(q.t, b); g->setGeometry(chainDu(this, q.x, 4, q.w, 144)); }
    for (int k = 0; k < 2; k++) {
        int x = k ? 312 : 11; e_[k] = new QLineEdit(b); e_[k]->setGeometry(chainDu(this, x, 16, 151, 15)); e_[k]->setObjectName(k ? "probecond2" : "probecond1");
        connect(e_[k], &QLineEdit::textEdited, this, [this, k](const QString &t) {       /* the characters the boxes do not take */
            QString o, no = QString::fromUtf8(pd_cond_refused()); for (QChar c : t) if (!no.contains(c)) o += c;
            if (o != t) { int at = e_[k]->cursorPosition() - int(t.size() - o.size()); e_[k]->setText(o); e_[k]->setCursorPosition(qMax(0, at)); } });
        l_[k] = new ProbeSelector(b); l_[k]->setGeometry(chainDu(this, x, 36, 151, 106));
        l_[k]->chosen = [this, k](int row, bool nominal) {                                /* the whole text = the line's text or its nominal value (FUN_18002d240 / 18002d300) */
            char t[600]; const PdSelRow *r = pd_sel_row(row); if (!r) return;
            e_[k]->setText(QString::fromUtf8(nominal ? r->nominal : pd_sel_rowtext(row, t, sizeof t))); e_[k]->setFocus(); e_[k]->setCursorPosition(int(e_[k]->text().size())); };
    }
    op_ = new QComboBox(b); op_->setGeometry(chainDu(this, 186, 16, 107, 13)); op_->setObjectName("probecondop");
    auto *y = new QPushButton("OK", b), *n = new QPushButton("Cancel", b); y->setGeometry(chainDu(this, 370, 153, 50, 14)); n->setGeometry(chainDu(this, 421, 153, 50, 14)); y->setDefault(true); n->setAutoDefault(false);
    connect(y, &QPushButton::clicked, this, [this] { ok(); });
    auto no = [this] { pd_cond_cancel(); emit changed(); }; connect(n, &QPushButton::clicked, this, no); connect(this, &FloatDlg::closeClicked, this, no);
    bp_widget_font(this);
}
void ProbeCondDialog::refresh() {
    for (int k = 0; k < 2; k++) { e_[k]->setText(QString::fromUtf8(pd_cond_part(k))); l_[k]->fill(pd_cond_stmt(), 1); }
    for (int k = 0; k < 2; k++) for (QTreeWidgetItemIterator i(l_[k]); *i; ++i) { char t[600]; int r = (*i)->data(0, Qt::UserRole).toInt(); if (r >= 0 && e_[k]->text() == QString::fromUtf8(pd_sel_rowtext(r, t, sizeof t)) && !e_[k]->text().isEmpty()) l_[k]->setCurrentItem(*i); }
    op_->clear(); for (int i = 0, s = 0; i < 6; i++) { int o = pd_cond_op_item(i, &s); op_->addItem(probeStr(s), o); }
    op_->setCurrentIndex(op_->findData(pd_cond_opcode()));
}
void ProbeCondDialog::ok() {
    QByteArray a = e_[0]->text().toUtf8(), c = e_[1]->text().toUtf8(); int o = op_->currentData().toInt(), ti = 0, tx = 0, f = 0;
    auto fn = [&] { f = pd_cond_ok(a.constData(), o, c.constData(), &ti, &tx); }; if (withGL) withGL(fn); else fn();
    if (!f) { emit changed(); return; }
    QWidget *w = f == 1 ? (QWidget *)e_[0] : f == 2 ? (QWidget *)op_ : (QWidget *)e_[1]; w->setFocus();
    QMessageBox::warning(this, probeStr(ti), probeStr(tx)); w->setFocus();
}

/* ------------------------------------------------------------------------------------------------ Show Statement Dialog: dialog 3020 (542 x 297 du):
   the grid, the help pane, "Save as defaults" (string 3081; SetStatementDefaults writes Renishaw's own configuration: NOT PORTED, greyed), OK, Cancel */
ProbeStmtDialog::ProbeStmtDialog(QWidget *parent) : FloatDlg("", parent) {
    setObjectName("probestmtdlg"); setBodySize(chainDu(this, 0, 0, 542, 297).size()); QWidget *b = body();
    grid_ = new ProbeGrid(b); grid_->setObjectName("probestmtgrid"); grid_->setGeometry(chainDu(this, 7, 7, 283, 265)); grid_->header()->resizeSection(0, grid_->width() / 2);
    grid_->help = new ProbeHelp(b); grid_->help->setObjectName("probestmthelp"); grid_->help->setGeometry(chainDu(this, 295, 7, 240, 265)); grid_->run = [this](const std::function<void()> &fn) { run(fn); };
    def_ = new QCheckBox(b); def_->setGeometry(chainDu(this, 7, 274, 140, 16)); def_->setEnabled(false);
    msg_ = new QLabel(b); msg_->setGeometry(chainDu(this, 150, 276, 275, 14));
    auto *y = new QPushButton("OK", b), *n = new QPushButton("Cancel", b); y->setGeometry(chainDu(this, 431, 276, 50, 14)); n->setGeometry(chainDu(this, 485, 276, 50, 14)); y->setAutoDefault(false); n->setAutoDefault(false);
    connect(y, &QPushButton::clicked, this, [this] { if (QWidget *f = grid_->focusWidget()) f->clearFocus(); run([] { pd_stmt_close(1); }); });
    auto no = [this] { run([] { pd_stmt_close(0); }); }; connect(n, &QPushButton::clicked, this, no); connect(this, &FloatDlg::closeClicked, this, no);
    bp_widget_font(this);
}
void ProbeStmtDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); QTimer::singleShot(0, this, [this] { refresh(); emit changed(); }); }
void ProbeStmtDialog::refresh() {
    if (!show_pdstmt) return;
    char t[700]; pd_stmt_title(t, sizeof t); setTitle(QString::fromUtf8(t)); def_->setText(probeStr(3081)); msg_->setText(QString::fromUtf8(cam_msg)); grid_->fill();
}
