/* mgrtree.cpp - see mgrtree.h: the managers' tree lines / buttons (Mastercam's TVS_HASBUTTONS | HASLINES | LINESATROOT) and our
   manager colours (MGR-COL-1). */
#include "mgrtree.h"
#include "core_ui/core_ui.h"
#include <QPainter>
#include <QPointer>
#include <QList>
#include <QFile>
#include <QTextStream>
#include <QDialog>
#include <QGridLayout>
#include <QLabel>
#include <QPushButton>
#include <QToolButton>
#include <QDialogButtonBox>
#include <QColorDialog>
#include <QScrollBar>
#include <QApplication>
#include <QStyledItemDelegate>
#include <algorithm>
#include <cstdio>
#include <QDir>

namespace MgrColours {
static QColor g_col[NMGR][NROLE];
static bool g_noFile = false;                          // a test run without MCAMUI_KEEP_SETTINGS: managers.conf neither read nor written
static QList<QPointer<MgrTree>> g_trees;
static QPointer<QDialog> g_dlg;
static const char *MGR_KEY[NMGR] = { "toolpaths", "solids" };
static const char *MGR_LABEL[NMGR] = { "Toolpaths", "Solids" };
static const char *ROLE_KEY[NROLE] = { "background", "text", "selected", "selectedtext", "lines" };
static const char *ROLE_LABEL[NROLE] = { "Background", "Text", "Selected background", "Selected text", "Lines and buttons" };
const char *mgrKey(int m) { return m >= 0 && m < NMGR ? MGR_KEY[m] : ""; }
const char *roleKey(int r) { return r >= 0 && r < NROLE ? ROLE_KEY[r] : ""; }
const char *mgrLabel(int m) { return m >= 0 && m < NMGR ? MGR_LABEL[m] : ""; }
const char *roleLabel(int r) { return r >= 0 && r < NROLE ? ROLE_LABEL[r] : ""; }
static QString confPath() { char p[1100]; config_dir_make(p, sizeof p); return QDir(QString::fromLocal8Bit(p)).filePath("managers.conf"); }
static bool parseKey(const QString &k, int *m, int *r) {
    for (int i = 0; i < NMGR; i++) for (int j = 0; j < NROLE; j++)
        if (k == QString("%1.%2").arg(MGR_KEY[i], ROLE_KEY[j])) { *m = i; *r = j; return true; }
    return false;
}
void init(bool testRun) {
    g_noFile = testRun && !qEnvironmentVariableIsSet("MCAMUI_KEEP_SETTINGS");
    for (auto &a : g_col) for (auto &c : a) c = QColor();
    if (g_noFile) return;
    QFile f(confPath()); if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    QTextStream in(&f);
    while (!in.atEnd()) {
        QString l = in.readLine().trimmed(); if (l.isEmpty() || l.startsWith('#')) continue;
        int eq = l.indexOf('='); if (eq < 0) continue;
        int m, r; if (!parseKey(l.left(eq).trimmed(), &m, &r)) continue;
        QColor c = QColor::fromString(l.mid(eq + 1).trimmed()); if (c.isValid()) g_col[m][r] = c;
    }
}
QColor get(int m, int r) { return m >= 0 && m < NMGR && r >= 0 && r < NROLE ? g_col[m][r] : QColor(); }
void set(int m, int r, const QColor &c) {
    if (m < 0 || m >= NMGR || r < 0 || r >= NROLE) return;
    g_col[m][r] = c;
    for (auto &t : g_trees) if (t && t->which() == m) t->applyColours();
}
bool save() {
    if (g_noFile) return true;
    QFile f(confPath()); if (!f.open(QIODevice::WriteOnly | QIODevice::Text | QIODevice::Truncate)) return false;
    QTextStream out(&f);
    out << "# apprenticeCAM: the Toolpaths / Solids manager colours (ours, user decision MGR-COL-1; File > Configuration > Manager Colors).\n"
           "# A key that is not here = the desktop theme's colour.\n";
    for (int m = 0; m < NMGR; m++) for (int r = 0; r < NROLE; r++)
        if (g_col[m][r].isValid()) out << MGR_KEY[m] << '.' << ROLE_KEY[r] << '=' << g_col[m][r].name(QColor::HexRgb) << '\n';
    return true;
}
void dump() {
    for (auto &t : g_trees) {
        if (!t) continue;
        const QPalette &p = t->palette();
        printf("    mgrcol %s bg %s text %s sel %s seltext %s lines %s\n", MGR_KEY[t->which()],
               p.color(QPalette::Active, QPalette::Base).name().toUtf8().constData(), p.color(QPalette::Active, QPalette::Text).name().toUtf8().constData(),
               p.color(QPalette::Active, QPalette::Highlight).name().toUtf8().constData(), p.color(QPalette::Active, QPalette::HighlightedText).name().toUtf8().constData(),
               t->lineColour().name().toUtf8().constData());
    }
    for (int m = 0; m < NMGR; m++) {
        QString s;
        for (int r = 0; r < NROLE; r++) s += QString(" %1=%2").arg(ROLE_KEY[r], g_col[m][r].isValid() ? g_col[m][r].name() : QString("default"));
        printf("    mgrcol stored %s%s\n", MGR_KEY[m], s.toUtf8().constData());
    }
    fflush(stdout);
}
QWidget *dialog() { return g_dlg; }

/* the dialog (ours; Mastercam keeps its colour settings on System Configuration's Colors page, so it opens from our File >
   Configuration): a swatch button per manager and colour (a click: QColorDialog), "Default" beside it (the theme's colour
   again); OK stores them, Cancel leaves them as they were */
bool openDialog(QWidget *parent, bool modal) {
    if (g_dlg) { g_dlg->raise(); return false; }
    auto *d = new QDialog(parent); d->setAttribute(Qt::WA_DeleteOnClose); g_dlg = d;
    d->setObjectName("mgrColours"); d->setWindowTitle("Manager Colors (ours)");
    auto *g = new QGridLayout(d);
    auto *note = new QLabel("The colours of the Toolpaths and Solids manager trees. Not a Mastercam setting (Mastercam's\n"
                            "trees take the Windows colours); \"Default\" = the desktop theme's colour.", d);
    g->addWidget(note, 0, 0, 1, 1 + 2 * NMGR);
    for (int m = 0; m < NMGR; m++) g->addWidget(new QLabel(QString("<b>%1</b>").arg(MGR_LABEL[m]), d), 1, 1 + 2 * m, 1, 2);
    struct Cell { QColor c; QPushButton *b; };
    auto *cells = new QList<Cell>(NMGR * NROLE);         /* index manager * NROLE + role */
    QObject::connect(d, &QObject::destroyed, [cells] { delete cells; });
    auto paintBtn = [](QPushButton *b, const QColor &c, const QColor &shown) {
        QPixmap pm(28, 14); pm.fill(shown); { QPainter p(&pm); p.setPen(Qt::black); p.drawRect(0, 0, 27, 13); }
        b->setIcon(QIcon(pm)); b->setIconSize(pm.size()); b->setText(c.isValid() ? c.name() : QString("default"));
    };
    for (int r = 0; r < NROLE; r++) {
        g->addWidget(new QLabel(ROLE_LABEL[r], d), 2 + r, 0);
        for (int m = 0; m < NMGR; m++) {
            int idx = m * NROLE + r;
            auto *b = new QPushButton(d); b->setObjectName(QString("%1.%2").arg(MGR_KEY[m], ROLE_KEY[r]));
            (*cells)[idx] = { g_col[m][r], b };
            auto shownOf = [m, r](const QColor &c) -> QColor {   /* an unset colour shows what the tree draws now */
                if (c.isValid()) return c;
                for (auto &t : g_trees) if (t && t->which() == m) {
                    static const QPalette::ColorRole pr[4] = { QPalette::Base, QPalette::Text, QPalette::Highlight, QPalette::HighlightedText };
                    QPalette ap = QApplication::palette(t);
                    if (r == Lines) { QColor a = ap.color(QPalette::Text), bb = ap.color(QPalette::Base); return QColor((a.red() + bb.red()) / 2, (a.green() + bb.green()) / 2, (a.blue() + bb.blue()) / 2); }
                    return ap.color(QPalette::Active, pr[r]);
                }
                return QColor(Qt::white);
            };
            paintBtn(b, (*cells)[idx].c, shownOf((*cells)[idx].c));
            QObject::connect(b, &QPushButton::clicked, d, [=] {
                QColor c = QColorDialog::getColor(shownOf((*cells)[idx].c), d, QString("%1 - %2").arg(MGR_LABEL[m], ROLE_LABEL[r]));
                if (!c.isValid()) return;
                (*cells)[idx].c = c; paintBtn(b, c, c);
            });
            auto *def = new QToolButton(d); def->setText("Default"); def->setObjectName(QString("%1.%2.default").arg(MGR_KEY[m], ROLE_KEY[r]));
            QObject::connect(def, &QToolButton::clicked, d, [=] { (*cells)[idx].c = QColor(); paintBtn(b, QColor(), shownOf(QColor())); });
            g->addWidget(b, 2 + r, 1 + 2 * m); g->addWidget(def, 2 + r, 2 + 2 * m);
        }
    }
    auto *bb = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel | QDialogButtonBox::RestoreDefaults, d);
    g->addWidget(bb, 2 + NROLE, 0, 1, 1 + 2 * NMGR);
    QObject::connect(bb->button(QDialogButtonBox::RestoreDefaults), &QPushButton::clicked, d, [=] {
        for (QToolButton *t : d->findChildren<QToolButton *>()) if (t->objectName().endsWith(".default")) t->click();
    });
    QObject::connect(bb, &QDialogButtonBox::accepted, d, [=] {
        for (int m = 0; m < NMGR; m++) for (int r = 0; r < NROLE; r++) set(m, r, (*cells)[m * NROLE + r].c);
        save(); d->accept();
    });
    QObject::connect(bb, &QDialogButtonBox::rejected, d, &QDialog::reject);
    if (modal) return d->exec() == QDialog::Accepted;
    d->show(); return false;
}
}   // namespace MgrColours

/* ------------------------------------------------------------------------------------------------ the tree */
/* the selected item's highlight over its label only, as the Windows tree draws it (TVS_FULLROWSELECT not in the templates'
   styles): the label's rectangle (text width + the style's text margins) filled with the tree's Highlight, the text in
   HighlightedText; the row itself is drawn with a clear highlight (MgrTree::drawRow), so no style paints the full row */
class LabelSelDelegate : public QStyledItemDelegate {
public:
    explicit LabelSelDelegate(MgrTree *t) : QStyledItemDelegate(t), t_(t) {}
    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override {
        QStyleOptionViewItem o(option); initStyleOption(&o, index);
        o.state &= ~QStyle::State_HasFocus;            /* no full-width focus frame */
        if (o.state & QStyle::State_Selected) {
            QStyle *st = o.widget ? o.widget->style() : QApplication::style();
            QRect tr = st->subElementRect(QStyle::SE_ItemViewItemText, &o, o.widget);
            const int m = st->pixelMetric(QStyle::PM_FocusFrameHMargin, &o, o.widget) + 1;
            int w = std::min(tr.width(), o.fontMetrics.horizontalAdvance(o.text) + 2 * m);
            QPalette::ColorGroup cg = (o.state & QStyle::State_Active) ? QPalette::Active : QPalette::Inactive;
            if (!o.text.isEmpty()) p->fillRect(QRect(tr.left(), o.rect.top(), w, o.rect.height()), t_->palette().brush(cg, QPalette::Highlight));
            o.palette.setBrush(QPalette::HighlightedText, t_->palette().brush(cg, QPalette::HighlightedText));
        }
        st()->drawControl(QStyle::CE_ItemViewItem, &o, p, o.widget);
    }
private:
    QStyle *st() const { return t_->style(); }
    MgrTree *t_;
};

MgrTree::MgrTree(unsigned tvStyle, int which, QWidget *parent) : QTreeWidget(parent), tvs_(tvStyle), which_(which) {
    /* TVS_LINESATROOT: the root items have their lines and buttons too (the root column) */
    setRootIsDecorated((tvs_ & TVS_LINESATROOT) != 0);
    setItemDelegate(new LabelSelDelegate(this));
    if (which_ < 0) return;                            /* no colour settings */
    MgrColours::g_trees.append(this);
    applyColours();
}
void MgrTree::drawRow(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const {
    QStyleOptionViewItem o(option);
    for (auto grp : { QPalette::Active, QPalette::Inactive, QPalette::Disabled }) o.palette.setBrush(grp, QPalette::Highlight, Qt::transparent);
    QTreeWidget::drawRow(p, o, index);
}
MgrTree::~MgrTree() { MgrColours::g_trees.removeAll(QPointer<MgrTree>(this)); MgrColours::g_trees.removeAll(QPointer<MgrTree>()); }

void MgrTree::applyColours() {
    QPalette p = QApplication::palette(this);          /* the unset roles: the application's (today's look) */
    static const QPalette::ColorRole pr[4] = { QPalette::Base, QPalette::Text, QPalette::Highlight, QPalette::HighlightedText };
    for (int r = 0; r < 4; r++) {
        QColor c = MgrColours::get(which_, r); if (!c.isValid()) continue;
        for (auto grp : { QPalette::Active, QPalette::Inactive }) p.setColor(grp, pr[r], c);
        if (r == MgrColours::Background) p.setColor(QPalette::Disabled, QPalette::Base, c);
    }
    setPalette(p);
    viewport()->update();
}
QColor MgrTree::lineColour() const {
    QColor c = MgrColours::get(which_, MgrColours::Lines); if (c.isValid()) return c;
    /* COLOR_GRAYTEXT's place (the Windows tree's default line colour): the mid-grey of the tree's own text and background */
    QColor a = palette().color(QPalette::Text), b = palette().color(QPalette::Base);
    return QColor((a.red() + b.red()) / 2, (a.green() + b.green()) / 2, (a.blue() + b.blue()) / 2);
}

/* the branch area of one row (RECT: from the view's left edge to the item's own start, viewport pixels): one column of
   indentation() per level (the root column when rootIsDecorated = LINESATROOT). In the item's own column: the vertical line
   from the top (a child, or a root item after the first) to the middle and on down when a sibling follows, the stub to the
   right, and the button box over them; in each ancestor's column: the vertical line when that ancestor has a sibling after it.
   Dotted as the Windows tree draws them: every other pixel, by the content position (so the dots line up from row to row) */
void MgrTree::drawBranches(QPainter *p, const QRect &rect, const QModelIndex &index) const {
    if (!(tvs_ & (TVS_HASLINES | TVS_HASBUTTONS))) return;
    const int ind = indentation(); if (ind <= 0) return;
    int depth = 0; for (QModelIndex a = index.parent(); a.isValid(); a = a.parent()) depth++;
    const bool rootCol = rootIsDecorated();
    const int ncol = depth + (rootCol ? 1 : 0); if (ncol <= 0) return;
    const int right = rect.right() + 1;
    const int cy = rect.top() + rect.height() / 2;
    const int yoff = verticalScrollBar() ? verticalScrollBar()->value() : 0;   /* the dots' phase follows the content */
    const QColor lc = lineColour();
    p->save();
    p->setRenderHint(QPainter::Antialiasing, false);
    /* the lines' area is never highlighted in the Windows tree (no TVS_FULLROWSELECT): a selected row's branch area gets the
       tree's background back (some Qt styles fill it with the selection colour first, which hid the lines) */
    if (selectionModel() && selectionModel()->isSelected(index)) p->fillRect(rect, palette().brush(QPalette::Base));
    auto vdots = [&](int x, int y0, int y1) { for (int y = y0; y <= y1; y++) if (((x + y + yoff) & 1) == 0) p->fillRect(x, y, 1, 1, lc); };
    auto hdots = [&](int x0, int x1, int y) { for (int x = x0; x <= x1; x++) if (((x + y + yoff) & 1) == 0) p->fillRect(x, y, 1, 1, lc); };
    auto hasNext = [](const QModelIndex &i) { return i.sibling(i.row() + 1, 0).isValid(); };
    if (tvs_ & TVS_HASLINES) {
        /* the item's own column */
        int x0 = right - ind, cx = x0 + ind / 2;
        bool above = index.parent().isValid() || index.row() > 0;
        if (above) vdots(cx, rect.top(), cy);
        if (hasNext(index)) vdots(cx, cy, rect.bottom());
        hdots(cx, right - 2, cy);
        /* the ancestors' columns */
        QModelIndex a = index.parent(); int col = ncol - 2;
        for (; a.isValid() && col >= 0; a = a.parent(), col--) {
            if (!rootCol && !a.parent().isValid()) break;       /* no root column: the top level draws nothing */
            if (hasNext(a)) vdots(right - (ncol - col) * ind + ind / 2, rect.top(), rect.bottom());
        }
    }
    if ((tvs_ & TVS_HASBUTTONS) && model() && model()->hasChildren(index)) {
        /* the button: a 9 x 9 box, a - (open) or + (closed) in the text colour; the box's frame in the line colour */
        const int s = 9, cx = right - ind + ind / 2;
        QRect box(cx - s / 2, cy - s / 2, s - 1, s - 1);
        p->fillRect(box, palette().color(QPalette::Base));
        p->setPen(QPen(lc, 1)); p->drawRect(box);
        p->setPen(QPen(palette().color(QPalette::Text), 1));
        p->drawLine(cx - 2, cy, cx + 2, cy);
        if (!isExpanded(index)) p->drawLine(cx, cy - 2, cx, cy + 2);
    }
    p->restore();
}
