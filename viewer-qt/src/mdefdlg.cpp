/* Machine > Machine Definition: the Machine Definition Manager (dialog 1177) and the component sheet (1178), read-only. core_ui
   cui_mdef.c has the templates (generated from mcmachinedefres.dll by tools/gen_mdef_templates.py), the rules and the citations
   (formats/machine_def_ui.md). Controls at their template positions (dialog units, chainDu); the toolbar (FUN_18010bb50) above
   them at the client's top left (RepositionBars). Ours (MDU-1 PENDING): no bitmaps - the toolbar and the two bitmap buttons show
   the first letter of their tooltip / text, the lists and the tree have no images; the tree's check boxes (the state images:
   shown in the machine window) are QTreeWidget check marks. Read-only (MDU-2 PENDING): what cui_mdef.c greys is greyed. */
#include "mdefdlg.h"
#include "bpdlg.h"
#include "icons.h"
extern "C" {
#include "core_ui/core_ui.h"
}
#include <QCheckBox>
#include <QComboBox>
#include <QGroupBox>
#include <QRadioButton>
#include <algorithm>
#include <QHeaderView>
#include <QLabel>
#include <QLineEdit>
#include <QFontMetrics>
#include <QListWidget>
#include <QMenu>
#include <QPushButton>
#include <QTabBar>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QFrame>
#include <QPainter>
#include <cmath>
#include <cstdio>

namespace {
QString noAmp(const char *t) { QString s = QString::fromUtf8(t ? t : ""); if (s.startsWith('|')) s = s.mid(1); s.remove('&'); return s; }
const MdCtl *ctl(int tpl, unsigned id) { const MdTmpl *t = md_tmpl(tpl); for (int i = 0; i < t->n; i++) if (t->ctl[i].id == id) return &t->ctl[i]; return nullptr; }
/* CAxisPickerCtrl (mcmachinedef vtable 0x1801f4078, DrawItem FUN_1800216f0 -> FUN_180021780 / FUN_1800211c0 / FUN_1800218c0 /
   FUN_180021320; machine_def_ui.md 4.3): a white rectangle with a black 1-pixel frame; from the centre a line per shown slot to
   centre + round(cos a, -sin a) * size * 0.28 (size = min(w, h)), the selected code's red (0x0000ff) 2 pixels wide, the others
   blue (0xc00000) 1 pixel; the caption (Tahoma, height 12, white background; red when selected, black otherwise) at the line's
   end + the slot's offset. Read-only (MDU-2): clicks do nothing */
class AxisPicker : public QWidget {
public:
    AxisPicker(int code, int shown, QWidget *p) : QWidget(p), code_(code), shown_(shown) {}
    int code_, shown_;
    QString dumpText() const {
        QStringList l;
        for (int k = 0; k < 6; k++) { if (!(shown_ & (1 << k))) continue; int c, dx, dy; double a; const char *cap; md_axis_slot(k, &c, &a, &dx, &dy, &cap);
            l << QString::fromUtf8(cap) + (c == code_ ? "*" : ""); }
        return "axis[" + l.join(' ') + "]";
    }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter g(this); QRect r = rect().adjusted(0, 0, -1, -1);
        g.setPen(QPen(Qt::black, 1)); g.setBrush(Qt::white); g.drawRect(r);
        const int size = std::min(width(), height()); const QPoint c(width() / 2, height() / 2);
        QFont f("Tahoma"); f.setPixelSize(12); g.setFont(f); g.setBackgroundMode(Qt::OpaqueMode); g.setBackground(Qt::white);
        for (int k = 0; k < 6; k++) {
            if (!(shown_ & (1 << k))) continue;
            int code, dx, dy; double a; const char *cap; md_axis_slot(k, &code, &a, &dx, &dy, &cap);
            QPoint e = c + QPoint((int)std::lround(std::cos(a) * size * 0.28), -(int)std::lround(std::sin(a) * size * 0.28));
            const bool sel = code == code_;
            g.setPen(QPen(sel ? QColor(255, 0, 0) : QColor(0, 0, 0xc0), sel ? 2 : 1)); g.drawLine(c, e);
            g.setPen(sel ? QColor(255, 0, 0) : QColor(0, 0, 0));
            QFontMetrics fm(f); g.drawText(e + QPoint(dx, dy + fm.ascent()), QString::fromUtf8(cap));
        }
    }
};
}

/* ------------------------------------------------------------------------------------------------ 1178 (CComponentDlg) */
MdefPropsDialog::MdefPropsDialog(QWidget *parent) : FloatDlg("", parent) {
    setObjectName("mdefProps");
    const MdTmpl *t = md_tmpl(1178);
    setBodySize(chainDu(this, 0, 0, t->w, t->h).size());
    setTitle(QString::fromUtf8(t->title));
    QWidget *b = body();
    for (int i = 0; i < t->n; i++) {
        const MdCtl *c = &t->ctl[i]; QRect r = chainDu(this, c->x, c->y, c->w, c->h);
        if (c->kind == MDK_STATIC) { auto *l = new QLabel(noAmp(c->text), b); l->setGeometry(r.adjusted(0, -2, 10, 2)); }
        else if (c->id == 833) { name_ = new QLineEdit(b); name_->setGeometry(r); name_->setReadOnly(true); name_->setEnabled(false); }   /* read-only: MDU-2 */
        else if (c->kind == MDK_TAB) {                    /* CTabDialog: the tab control over the page area; the pages NOT DECODED */
            tabs_ = new QTabBar(b); tabs_->setGeometry(r.x(), r.y(), r.width(), 24); tabs_->setDrawBase(true);
            page_ = new QFrame(b); page_->setGeometry(r.x(), r.y() + 24, r.width(), r.height() - 24); page_->setFrameShape(QFrame::Box);
            connect(tabs_, &QTabBar::currentChanged, this, [this](int k) { if (filling_ || k < 0) return; md_props_tab = k; emit changed(); });
        } else {
            auto *p = new QPushButton(noAmp(c->text), b); p->setGeometry(r); btns_ << p; p->setProperty("x0", r.x());
            unsigned id = c->id;
            if (id == 9) p->setEnabled(false);            /* Help: not ours */
            else connect(p, &QPushButton::clicked, this, [this] { md_props_close(); emit changed(); });   /* OK / Cancel: nothing changed */
        }
    }
    connect(this, &FloatDlg::closeClicked, this, [this] { md_props_close(); emit changed(); });
    bp_widget_font(this);
}

/* SS_PATHELLIPSIS (1177 statics 655 / 618 / 378): DrawText's DT_PATH_ELLIPSIS keeps the text after the last separator and
   replaces the end of what comes before it with "..." until the whole fits (the separator: Windows' '\\', and '/' for the
   host paths we display, LP-PATH-1) */
static QString pathEllipsis(const QFontMetrics &fm, const QString &t, int w) {
    if (fm.horizontalAdvance(t) <= w) return t;
    int s = std::max(t.lastIndexOf('/'), t.lastIndexOf('\\'));
    if (s < 0) return t;
    QString head = t.left(s), tail = t.mid(s);
    for (int k = head.size(); k >= 0; k--) { QString c = head.left(k) + "..." + tail; if (fm.horizontalAdvance(c) <= w || k == 0) return c; }
    return t;
}

void MdefPropsDialog::refresh() {
    filling_ = true;
    name_->setText(QString::fromUtf8(md_props_name()));
    const char *tt[8]; int n = md_props_tabs(tt, 8);
    while (tabs_->count()) tabs_->removeTab(0);
    for (int i = 0; i < n; i++) tabs_->addTab(QString::fromUtf8(tt[i]));
    tabs_->setCurrentIndex(md_props_tab);
    /* the current tab's page (machine_def_ui.md 4.1) from its template, read-only: the controls only - which component field each
       control shows (the pages' DoDataExchange / MapToDlg) is NOT DECODED, so the values are left empty (MDU-6). Ours: the page
       area grows to the page (CTabDialog::SetWindowSizes @18016af10 sizes the sheet to the largest page: its exact offsets NOT
       DECODED), OK / Cancel / Help below it */
    for (QWidget *w : page_->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) delete w;
    pageId_ = md_props_page();
    const MdTmpl *t0 = md_tmpl(1178); const MdCtl *tc = nullptr;
    for (int i = 0; i < t0->n; i++) if (t0->ctl[i].kind == MDK_TAB) tc = &t0->ctl[i];
    int pw = tc ? tc->w : 275, ph = tc ? tc->h : 134;
    for (int k = 0; k < n; k++) { const MdTmpl *pt = md_tmpl(md_props_tab_page(k)); if (pt) { pw = std::max(pw, pt->w); ph = std::max(ph, pt->h + 14); } }
    QRect tr = chainDu(this, tc ? tc->x : 7, tc ? tc->y : 61, pw, ph);
    tabs_->setGeometry(tr.x(), tr.y(), tr.width(), 24);
    page_->setGeometry(tr.x(), tr.y() + 24, tr.width(), tr.height() - 24);
    int by = tr.bottom() + chainDu(this, 0, 0, 1, 9).height();
    int grow = tr.width() - chainDu(this, 0, 0, tc ? tc->w : 275, 1).width();
    for (QPushButton *p : btns_) p->move(p->property("x0").toInt() + std::max(0, grow), by);
    setBodySize(QSize(std::max(chainDu(this, 0, 0, t0->w, t0->h).width(), tr.right() + chainDu(this, 0, 0, 7, 1).width()), by + btns_.value(0) ->height() + chainDu(this, 0, 0, 1, 7).height()));
    if (const MdTmpl *pt = pageId_ > 0 ? md_tmpl(pageId_) : nullptr) {
        for (int i = 0; i < pt->n; i++) {
            const MdCtl *c = &pt->ctl[i];
            if (c->flags & 1) continue;                   /* not WS_VISIBLE */
            QRect r = chainDu(this, c->x, c->y, c->w, c->h); QWidget *x = nullptr;
            int axc = 0, axs = 0, axp = 0;
            if ((axp = md_page_axis(c->id, &axc, &axs))) { x = new AxisPicker(axc, axs, page_); x->setGeometry(r); }   /* CAxisPickerCtrl (an owner-drawn button) */
            else switch (c->kind) {
            case MDK_STATIC: { auto *l = new QLabel(noAmp(c->text), page_); l->setGeometry(r.adjusted(0, -2, 10, 2)); x = l;
                if (c->flags & 8) l->setProperty("pathw", r.width()); } break;   /* SS_PATHELLIPSIS (1267 119) */
            case MDK_TREE: {                              /* 1228 192: the aggregate's tree (md_page_tree), all expanded */
                auto *t = new QTreeWidget(page_); t->setGeometry(r); t->setHeaderHidden(true); t->setRootIsDecorated(true);
                static char lab[64][160]; int dep[64], nt = md_page_tree(c->id, lab, dep, 64); QList<QTreeWidgetItem *> st;
                for (int k = 0; k < nt; k++) {
                    while (st.size() > dep[k]) st.removeLast();
                    auto *it = st.isEmpty() ? new QTreeWidgetItem(t) : new QTreeWidgetItem(st.last());
                    it->setText(0, QString::fromUtf8(lab[k])); st << it;
                }
                t->expandAll(); if (nt) t->setCurrentItem(t->topLevelItem(0));   /* the root selected at open */
                x = t; } break;
            case MDK_ETCH: { auto *f = new QFrame(page_); f->setFrameShape(c->w > c->h ? QFrame::HLine : QFrame::VLine); f->setGeometry(r); x = f; } break;
            case MDK_GROUP: { auto *g = new QGroupBox(noAmp(c->text), page_); g->setGeometry(r); g->lower(); x = g; } break;
            case MDK_EDIT: { auto *e = new QLineEdit(page_); e->setGeometry(r); e->setReadOnly(true); x = e; } break;
            case MDK_CHECK: { auto *k = new QCheckBox(noAmp(c->text), page_); k->setGeometry(r); x = k; } break;
            case MDK_RADIO: { auto *k = new QRadioButton(noAmp(c->text), page_); k->setGeometry(r); x = k; } break;
            case MDK_COMBO: { auto *m = new QComboBox(page_); m->setGeometry(r.x(), r.y(), r.width(), std::min(r.height(), 24)); x = m; } break;
            case MDK_BUTTON: case MDK_BMPBTN: { auto *p = new QPushButton(noAmp(c->text), page_); p->setGeometry(r); x = p; } break;
            default: { auto *f = new QFrame(page_); f->setFrameShape(QFrame::StyledPanel); f->setGeometry(r); x = f; } break;
            }
            x->setEnabled(c->kind == MDK_STATIC || c->kind == MDK_GROUP || c->kind == MDK_ETCH || axp);   /* read-only: MDU-2 */
            x->setFont(name_->font());                    /* the templates' dialog font (UI-4), as bp_widget_font gave the others */
            if ((c->flags & 4) && c->kind == MDK_BUTTON) {   /* BS_MULTILINE (1224 / 1277 button 500): the text wraps at word breaks */
                auto *p = static_cast<QPushButton *>(x); QFontMetrics fm(p->font()); const int avail = r.width() - 8;
                QStringList lines; QString cur;
                for (const QString &w : p->text().split(' ')) {
                    QString t = cur.isEmpty() ? w : cur + ' ' + w;
                    if (!cur.isEmpty() && fm.horizontalAdvance(t) > avail) { lines << cur; cur = w; } else cur = t;
                }
                lines << cur; p->setText(lines.join('\n'));
            }
            /* the value the page's fill puts there (cui_mdef_pages.c, MDU-6); radios not auto-exclusive: a page holds several groups */
            char tv[256]; int st = 0, kind = c->id != 4294901759u ? md_page_value(c->id, tv, sizeof tv, &st) : MDPV_NONE;
            if (auto *ab = qobject_cast<QAbstractButton *>(x); ab && c->kind == MDK_RADIO) ab->setAutoExclusive(false);
            if (kind == MDPV_TEXT) {
                if (auto *e = qobject_cast<QLineEdit *>(x)) { e->setText(QString::fromUtf8(tv)); e->setCursorPosition(0); }
                else if (auto *l = qobject_cast<QLabel *>(x)) {
                    QString t = QString::fromUtf8(tv);
                    if (l->property("pathw").isValid()) { l->setProperty("fulltext", t); t = pathEllipsis(l->fontMetrics(), t, l->property("pathw").toInt()); }
                    l->setText(t);
                }
                else if (auto *g = qobject_cast<QGroupBox *>(x)) g->setTitle(QString::fromUtf8(tv));   /* 1267 886 / 890 / 896 */
            } else if (kind == MDPV_CHECK) {
                if (auto *ab = qobject_cast<QAbstractButton *>(x)) ab->setChecked(st != 0);
            } else if (kind == MDPV_COMBO) {
                if (auto *m = qobject_cast<QComboBox *>(x)) {
                    const char *it[32]; int ni = md_page_items(c->id, it, 32);
                    for (int k = 0; k < ni && k < 32; k++) m->addItem(QString::fromUtf8(it[k]));
                    m->setCurrentIndex(st >= 0 && st < m->count() ? st : -1);
                }
            }
            if (c->kind == MDK_STATIC || c->kind == MDK_GROUP) { int en = md_page_enabled(c->id); if (en == 0) x->setEnabled(false); }
            if (md_page_visible(c->id) == 0) { delete x; continue; }
            x->setProperty("mdid", c->id); x->show();
        }
    }
    filling_ = false;
}

void MdefPropsDialog::dump() const {
    printf("    mdefprops '%s' 833=%s(g) tabs", windowTitle().toUtf8().constData(), name_->text().toUtf8().constData());
    for (int i = 0; i < tabs_->count(); i++) printf(" %s%s", i == tabs_->currentIndex() ? "*" : "", tabs_->tabText(i).toUtf8().constData());
    const MdTmpl *pt = pageId_ > 0 ? md_tmpl(pageId_) : nullptr;
    printf("\n    mdefprops page %d%s%s%s:", pageId_, pt ? " '" : (pageId_ < 0 ? " (NOT DECODED)" : " (none)"), pt ? pt->title : "", pt ? "'" : "");
    for (QWidget *w : page_->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) {
        unsigned id = w->property("mdid").toUInt(); QString s;
        if (auto *l = qobject_cast<QLabel *>(w)) { QString t = l->property("fulltext").isValid() ? l->property("fulltext").toString() : l->text();
            if (t.isEmpty()) continue; s = "'" + t + "'"; }
        else if (auto *a = dynamic_cast<AxisPicker *>(w)) s = a->dumpText();
        else if (auto *t = qobject_cast<QTreeWidget *>(w)) {
            QStringList it; for (QTreeWidgetItemIterator q(t); *q; ++q) { int d = 0; for (QTreeWidgetItem *p = (*q)->parent(); p; p = p->parent()) d++;
                it << QString(d, '>') + (*q == t->currentItem() ? "*" : "") + (*q)->text(0); }
            s = "tree[" + it.join('|') + "]";
        }
        else if (auto *g = qobject_cast<QGroupBox *>(w)) s = "[" + g->title() + "]";
        else if (auto *k = qobject_cast<QAbstractButton *>(w)) s = (qobject_cast<QPushButton *>(w) ? "<" : "(") + QString(k->text()).replace('\n', ' ') + (qobject_cast<QPushButton *>(w) ? ">" : (k->isChecked() ? ")*" : ")"));
        else if (auto *e = qobject_cast<QLineEdit *>(w)) s = "=" + e->text();
        else if (auto *m = qobject_cast<QComboBox *>(w)) {
            QStringList it; for (int k = 0; k < m->count(); k++) it << (k == m->currentIndex() ? "*" : "") + m->itemText(k);
            s = "{" + it.join('|') + "}";
        }
        else continue;
        if (!w->isEnabled() && (qobject_cast<QLabel *>(w) || qobject_cast<QGroupBox *>(w))) s += "(g)";
        if (id != 4294901759u && !qobject_cast<QLabel *>(w)) printf(" %u%s", id, s.toUtf8().constData()); else printf(" %s", s.toUtf8().constData());
    }
    printf("\n");
}

/* ------------------------------------------------------------------------------------------------ 1177 (CMachineToolMgr) */
MdefDialog::MdefDialog(QWidget *parent) : FloatDlg("", parent) {
    setObjectName("mdefDlg");
    const MdTmpl *t = md_tmpl(1177);
    setBodySize(chainDu(this, 0, 0, t->w, t->h).size());
    QWidget *b = body();
    for (int i = 0; i < t->n; i++) {
        const MdCtl *c = &t->ctl[i];
        QRect r = chainDu(this, c->x, c->y, c->w, c->h); unsigned id = c->id; QWidget *x = nullptr;
        home_[id] = QRect(c->x, c->y, c->w, c->h);
        switch (c->kind) {
        case MDK_GROUP: { auto *g = new QGroupBox(noAmp(c->text), b); g->setGeometry(r); g->lower(); x = g; } break;
        case MDK_STATIC: { auto *l = new QLabel(noAmp(c->text), b); l->setGeometry(r.adjusted(0, -2, 10, 2)); x = l;
            if (c->flags & 8) l->setProperty("pathw", r.width()); } break;   /* SS_PATHELLIPSIS: elided at the template width */
        case MDK_EDIT: { auto *e = new QLineEdit(b); e->setGeometry(r); e->setReadOnly(true); x = e; } break;
        case MDK_CHECK: { auto *k = new QCheckBox(noAmp(c->text), b); k->setGeometry(r.adjusted(0, -2, 14, 2)); x = k; } break;
        case MDK_COMBO: { auto *m = new QComboBox(b); m->setGeometry(r.x(), r.y(), r.width(), chainDu(this, 0, 0, 0, 12).height() + 2); x = m; } break;
        case MDK_LISTVIEW: {                              /* LVS_ICON (both templates; 124's Name / Type columns 1889 / 1890 are its Details view) */
            auto *l = new QListWidget(b); l->setGeometry(r); l->setViewMode(QListView::IconMode); l->setWrapping(true);
            l->setResizeMode(QListView::Adjust); l->setMovement(QListView::Static); l->setWordWrap(true); x = l; } break;
        case MDK_TREE: {
            tree_ = new QTreeWidget(b); tree_->setGeometry(r); tree_->setHeaderHidden(true); tree_->setRootIsDecorated(true);
            tree_->setContextMenuPolicy(Qt::CustomContextMenu);
            connect(tree_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem *it, QTreeWidgetItem *) {
                if (filling_ || !it) return; md_tree_select(items_.indexOf(it)); emit changed(); });
            connect(tree_, &QWidget::customContextMenuRequested, this, [this](const QPoint &p) {
                QTreeWidgetItem *it = tree_->itemAt(p); int row = it ? items_.indexOf(it) : -1;
                if (it) { tree_->setCurrentItem(it); }    /* NM_RCLICK selects the item first */
                popupMenu(row, tree_->viewport()->mapToGlobal(p)); });
            connect(tree_, &QTreeWidget::itemDoubleClicked, this, [this](QTreeWidgetItem *it, int) {   /* CMDMMachineTreeCtrl::OnLButtonDblClk */
                if (md_props(items_.indexOf(it))) emit changed(); });
            x = tree_; } break;
        case MDK_BMPBTN: {
            auto *p = new QPushButton(b); p->setGeometry(r); QString s = noAmp(c->text);
            if (c->w < 30) {                              /* UIBitmapButton: bitmap 0x5c3, 0xc0c0c0 clear (OnInitDialog FUN_18010e090) */
                QPixmap px = Icons::image(QString("#file:mcmachinedefres_BMPK_%1.png").arg(0x5c3));
                if (!px.isNull()) { p->setIcon(QIcon(px)); p->setIconSize(px.size()); } else p->setText(s.left(1));   /* no icon pack: the letter */
                p->setToolTip(s);
            } else p->setText(s);
            if (id == 1 || id == 2) connect(p, &QPushButton::clicked, this, [this, id] { md_end(id == 1); emit changed(); });
            x = p; } break;
        default: break;
        }
        if (!x) continue;
        w_[id] = x;
    }
    /* the toolbar: 24 x 24 buttons from the client's top left */
    int tx = 4;
    for (int i = 0; md_tb(i); i++) {
        const MdTb *e = md_tb(i);
        if (!e->cmd) { auto *s = new QFrame(b); s->setFrameShape(QFrame::VLine); s->setGeometry(tx + 2, 4, 4, 24); tx += 8; tb_ << s; continue; }
        auto *q = new QToolButton(b); q->setGeometry(tx, 4, 24, 24); q->setToolTip(QString::fromUtf8(e->tip));
        /* the toolbar image list (FUN_18010bb50: ImageList_AddMasked, mask 0xc0c0c0); 456: 0x61f / 0x620 by mdIsLocked */
        QPixmap px = Icons::image(QString("#file:mcmachinedefres_BMPK_%1.png").arg(e->bmp));
        if (!px.isNull()) { q->setIcon(QIcon(px)); q->setIconSize(QSize(24, 24)); } else q->setText(QString::fromUtf8(e->tip).left(1));   /* no icon pack: the letter */
        q->setProperty("cmd", e->cmd); q->setAutoRaise(true); tx += 24; tb_ << q;
    }
    connect(this, &FloatDlg::closeClicked, this, [this] { md_end(0); emit changed(); });   /* the close box = Cancel */
    bp_widget_font(this);
}

void MdefDialog::refresh() {
    filling_ = true;
    setTitle(QString::fromUtf8(md_title()));
    for (QWidget *q : tb_) if (q->property("cmd").isValid()) q->setEnabled(md_tb_enabled(q->property("cmd").toInt()));
    /* FUN_18010a0d0: 2407 / 917 moved up to 647's top in the compact layout, back otherwise */
    int dy = md_compact() ? home_[647].y() - home_[2407].y() : 0;
    for (unsigned id : { 2407u, 917u }) {
        QRect h = home_[id]; QRect r = id == 917 ? QRect(h.x(), h.y() + dy, h.width(), h.height() - dy) : QRect(h.x(), h.y() + dy, h.width(), h.height());
        QRect px = chainDu(this, r.x(), r.y(), r.width(), r.height());
        w_[id]->setGeometry(id == 2407 ? px.adjusted(0, -2, 10, 2) : px);
    }
    for (auto it = w_.begin(); it != w_.end(); ++it) {
        unsigned id = it.key(); QWidget *w = it.value();
        w->setVisible(md_shown(id)); w->setEnabled(md_enabled(id));
        if (auto *k = qobject_cast<QCheckBox *>(w)) k->setChecked(md_checked(id));
        else if (auto *e = qobject_cast<QLineEdit *>(w)) e->setText(QString::fromUtf8(md_text(id)));
        else if (auto *m = qobject_cast<QComboBox *>(w)) {
            const char **itx = nullptr; int n = md_items(id, &itx); m->clear();
            for (int i = 0; i < n; i++) m->addItem(QString::fromUtf8(itx[i]));
            m->setCurrentIndex(md_cursel(id));
        } else if (auto *l = qobject_cast<QListWidget *>(w)) {
            const char **itx = nullptr; int n = md_items(id, &itx); l->clear();
            for (int i = 0; i < n; i++) l->addItem(QString::fromUtf8(itx[i]));
        } else if (auto *v = qobject_cast<QLabel *>(w)) {
            QString t = noAmp(md_text(id));
            if (v->property("pathw").isValid()) { v->setProperty("fulltext", t); t = pathEllipsis(v->fontMetrics(), t, v->property("pathw").toInt()); }
            v->setText(t);
        }
    }
    /* the tree (Build): rows in order, each under its parent row. Ours: all expanded (ExpandTreeCtrl restores the stored state:
       NOT DECODED); mapped groups in their colour Wd_colors[DAT_1803683bd]: NOT DECODED, left out */
    tree_->clear(); items_.clear();
    for (int i = 0; i < md_tree_n(); i++) {
        const MdRow *r = md_tree_row(i);
        auto *it = r->parent < 0 ? new QTreeWidgetItem(tree_) : new QTreeWidgetItem(items_[r->parent]);
        it->setText(0, QString::fromUtf8(r->text));
        int bmp = md_tree_bitmap(r->image);               /* the tree image list (BuildTVImageLists: white clear) */
        QPixmap px = bmp ? Icons::image(QString("#file:mcmachinedefres_BMPW_%1.png").arg(bmp)) : QPixmap();
        if (!px.isNull()) it->setIcon(0, QIcon(px));
        it->setCheckState(0, r->state == 2 ? Qt::Checked : Qt::Unchecked);
        it->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);   /* the check is not toggled (Space = SetTreeItemState: MDU-2) */
        items_ << it;
    }
    tree_->setIconSize(md_tree_small() ? QSize(16, 16) : QSize(32, 32));
    tree_->expandAll();
    if (md_tree_sel() >= 0 && md_tree_sel() < items_.size()) tree_->setCurrentItem(items_[md_tree_sel()]);
    filling_ = false;
}

void MdefDialog::popupMenu(int row, QPoint global) {
    int menu = md_row_menu(row);
    const MdMenuItem *mi = md_menu(menu);
    if (!mi) return;
    QMenu m(this); QMenu *sub = nullptr;
    for (; mi->depth >= 0; mi++) {
        QMenu *into = mi->depth >= 2 && sub ? sub : &m;
        if (mi->depth == 1) sub = nullptr;
        if (!mi->cmd && !mi->text[0]) { into->addSeparator(); continue; }
        if (!mi->cmd) { sub = m.addMenu(noAmp(mi->text)); continue; }   /* a popup: its items follow at depth 2 */
        QAction *a = into->addAction(noAmp(mi->text));
        int cmd = mi->cmd; a->setEnabled(md_menu_enabled(menu, cmd, row));
        connect(a, &QAction::triggered, this, [this, menu, cmd, row] { runMenu(menu, cmd, row); });
    }
    m.exec(global);
}

void MdefDialog::runMenu(int menu, int cmd, int row) {
    if (!md_menu_enabled(menu, cmd, row)) return;
    if (cmd == 32794 || cmd == 32802) { if (md_props(row)) emit changed(); }   /* Properties: EditComponent / EditMachineBase */
    else if (cmd == 32861) tree_->expandAll();            /* ExpandAll */
    else if (cmd == 32862) tree_->collapseAll();          /* CollapseAll */
    else if (cmd == 32847 || cmd == 32848) { md_tree_size(cmd == 32848); emit changed(); }   /* Large / Small icons: DAT_1803683c4 + Build */
}

bool MdefDialog::testSet(const QString &key, const QString &v) {
    if (key == "menu") {                                  /* menu=ROW,CMD: the tree's right-click menu command */
        int row = v.section(',', 0, 0).toInt(), cmd = v.section(',', 1, 1).toInt(), menu = md_row_menu(row);
        if (!md_menu_enabled(menu, cmd, row)) return false;
        if (row >= 0 && row < items_.size()) tree_->setCurrentItem(items_[row]);
        runMenu(menu, cmd, row); return true;
    }
    if (key == "tb") {                                    /* tb=CMD: a toolbar button */
        for (QWidget *q : tb_) if (q->property("cmd").toInt() == v.toInt()) { if (!q->isEnabled()) return false; static_cast<QToolButton *>(q)->click(); return true; }
        return false;
    }
    unsigned id = key.toUInt();
    if (id == 917) { int r = v.toInt(); if (r < 0 || r >= items_.size()) return false; tree_->setCurrentItem(items_[r]); return true; }
    QWidget *w = w_.value(id);
    if (!w || !w->isVisible() || !w->isEnabled()) return false;
    if (auto *x = qobject_cast<QAbstractButton *>(w)) { x->click(); return true; }
    return false;
}

void MdefDialog::dump() const {
    printf("    mdefdlg '%s':", windowTitle().toUtf8().constData());
    for (auto it = w_.begin(); it != w_.end(); ++it) {
        unsigned id = it.key(); QWidget *w = it.value(); if (!w->isVisible() || id == 917) continue;
        const char *g = w->isEnabled() ? "" : "(g)";
        if (auto *x = qobject_cast<QCheckBox *>(w)) printf(" %u%s%s", id, x->isChecked() ? "[x]" : "[ ]", g);
        else if (auto *e = qobject_cast<QLineEdit *>(w)) printf(" %u=%s%s", id, e->text().toUtf8().constData(), g);
        else if (auto *m = qobject_cast<QComboBox *>(w)) { printf(" %u={", id); for (int i = 0; i < m->count(); i++) printf("%s%s%s", i ? "|" : "", i == m->currentIndex() ? "*" : "", m->itemText(i).toUtf8().constData()); printf("}%s", g); }
        else if (auto *l = qobject_cast<QListWidget *>(w)) { printf(" %u={", id); for (int i = 0; i < l->count(); i++) printf("%s%s", i ? "|" : "", l->item(i)->text().toUtf8().constData()); printf("}%s", g); }
        else if (auto *p = qobject_cast<QPushButton *>(w)) printf(" %u'%s'%s", id, p->text().toUtf8().constData(), g);
        else if (auto *v = qobject_cast<QLabel *>(w)) { if (id == 655 || id == 618 || id == 378) printf(" %u'%s'", id, (v->property("fulltext").isValid() ? v->property("fulltext").toString() : v->text()).toUtf8().constData()); }
    }
    printf("\n    mdefdlg toolbar:");
    for (QWidget *q : tb_) if (q->property("cmd").isValid()) printf(" %d%s", q->property("cmd").toInt(), q->isEnabled() ? "" : "(g)"); else printf(" |");
    QRect tr = tree_->geometry();
    printf("\n    mdefdlg tree %s at %d,%d %dx%d:\n", tree_->isEnabled() ? "on" : "off", tr.x(), tr.y(), tr.width(), tr.height());
    for (int i = 0; i < items_.size(); i++) {
        int d = 0; for (QTreeWidgetItem *p = items_[i]->parent(); p; p = p->parent()) d++;
        const MdRow *r = md_tree_row(i); int bmp = r ? md_tree_bitmap(r->image) : 0;
        char im[16] = "-"; if (bmp) snprintf(im, sizeof im, "%d", bmp);
        printf("    mdefdlg   %*s[%c] <%s> %s%s\n", 2 * d, "", items_[i]->checkState(0) == Qt::Checked ? 'x' : ' ', im, items_[i]->text(0).toUtf8().constData(), tree_->currentItem() == items_[i] ? " *" : "");
    }
}
