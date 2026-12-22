// uifuzz - OURS (tests only; no Mastercam behaviour here): a seeded random UI fuzzer that runs inside the app and drives it
// through the platform's input path (qt_handleMouseEvent / qt_handleKeyEvent, as QTest does: modality, popups, focus,
// shortcuts and double clicks as a user's input gets them). tools/tests/ui_fuzz.sh runs it; formats/ui_fuzz.md has the results.
//
//   MCAMUI_FUZZ=SEED             generate a random sequence from SEED (one step per timer tick, also inside modal loops)
//   MCAMUI_FUZZ_REPLAY=LOG       replay the steps of a log written by an earlier run (no randomness); SEED is then ignored
//   MCAMUI_FUZZ_LOG=FILE         the step log (one line per step, written before the step runs; default stderr)
//   MCAMUI_FUZZ_STEPS=N          steps before the run ends with "END" (default 300)
//   MCAMUI_FUZZ_PARTS=DIR        part copies: the "open" step and the Open file dialogs pick from here
//   MCAMUI_FUZZ_OUT=DIR          Save file dialogs are answered with a file in DIR
//   MCAMUI_FUZZ_HANG=SEC         no event loop progress for SEC seconds = a hang: "HANG" logged, SIGABRT to the UI thread (default 90)
//   MCAMUI_FUZZ_BUSY=SEC         a toolpath computation running longer than SEC = a hang too (default 300)
//   MCAMUI_FUZZ_TICK=MS          the timer interval (default 25)
//   MCAMUI_FUZZ_NOVIEWENT=1      no clicks on entities
//   MCAMUI_FUZZ_EXIT=N           from step N on (1: from the start) the program may be ended: the main window's close (a "close" step: QWindow::close, the window
//                                manager's X / Alt+F4 path - refused by Qt while a modal window blocks it) and the Exit commands;
//                                without it the main window's close is refused and those commands are left out (the run would end).
//                                The run then ends "quit" (the program's own shutdown runs: a crash in it is a finding)
//   MCAMUI_FUZZ_FOCUS=opdlg|toolmgr|toolpaths  most steps go to the op dialogs (an op's Parameters row opens it; its pages, controls, OK /
//                                Cancel), to the Tool Manager (opened by its command), whenever no other window is modal, or (toolpaths)
//                                to making toolpaths: new ops from the active machine's galleries, their chaining (entity picks, the
//                                chaining window's buttons, Enter), the op dialog, regenerate / backplot / post / select in the Toolpaths Manager
// A progress window of a computation (the op's OK, a solid's rebuild / translation: g_regen_busy) gets a step now and then
// (its Cancel, Esc, a wait): logged as "busy" + the step, replayed while such a window is up.
//
// Log line: "N<TAB>KIND<TAB>FIELD...<TAB># description"; free text fields percent-encoded. KINDs:
//   click WIN PATH ITEM FX FY BTN MODS COUNT    a click (COUNT 2: double click) at FX,FY (0..1) of the widget / of the item's rect
//   drag  WIN PATH ITEM0 FX0 FY0 ITEM1 FX1 FY1  a left-button drag inside one widget
//   wheel WIN PATH FX FY NOTCHES
//   key   KEYSEQ                                 a key press + release to the focus window (QKeySequence portable text)
//   type  TEXT                                   characters typed
//   act   TEXT#K                                 the K-th QAction of that text triggered (only one whose button / menu is shown)
//   viewent ENT BTN COUNT MODS                   a click on entity ENT's middle point in the graphics view
//   open  FILE  | new                            the document actions (through the unsaved-changes prompt)
//   close                                        the main window's close (MCAMUI_FUZZ_EXIT only)
//   gal   KEY                                    the gallery item of that key (MainWindow::fuzzGallery: Tab@Context|Gallery|Item[#n]) triggered
//   filedlg open|save|dir|reject NAME            the active file dialog answered
//   wait  MS                                     the event loop runs
// WIN = "main" or CLASS|OBJECTNAME|TITLE; PATH = CLASS|OBJECTNAME|K segments joined by '/' (K: index among the parent's
// children of that class and name); ITEM = "-" | "row=I/J/..;col=C;txt=A/B/.." | "tab=I;txt=T" | "act=I;txt=T".
#include "uifuzz.h"
#include "mainwindow.h"
#include "viewwidget.h"
#include "opdlg.h"
#include <QApplication>
#include <QWidget>
#include <QWindow>
#include <QTimer>
#include <QMessageBox>
#include <QPushButton>
#include <QPointer>
#include <QAction>
#include <QMenu>
#include <QTabBar>
#include <QAbstractButton>
#include <QComboBox>
#include <QLineEdit>
#include <QAbstractSpinBox>
#include <QAbstractItemView>
#include <QTreeView>
#include <QAbstractSlider>
#include <QScrollBar>
#include <QGroupBox>
#include <QFileDialog>
#include <QOpenGLWidget>
#include <QKeySequence>
#include <QWheelEvent>
#include <QUrl>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QElapsedTimer>
#include <random>
#include <thread>
#include <atomic>
#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>
#include <pthread.h>
#if !defined(__SANITIZE_ADDRESS__)
#include <execinfo.h>
#endif
extern "C" {
#include "scene.h"
}
#include "core_ui/core_ui.h"

/* QtGui's exports that QTest uses (qtestmouse.h / qtestkeyboard.h): synchronous delivery through QGuiApplication */
QT_BEGIN_NAMESPACE
Q_GUI_EXPORT void qt_handleMouseEvent(QWindow *window, const QPointF &local, const QPointF &global, Qt::MouseButtons state,
                                      Qt::MouseButton button, QEvent::Type type, Qt::KeyboardModifiers mods, int timestamp);
Q_GUI_EXPORT void qt_handleKeyEvent(QWindow *w, QEvent::Type t, int k, Qt::KeyboardModifiers mods, const QString &text,
                                    bool autorep, ushort count);
QT_END_NAMESPACE

namespace {

int g_logfd = 2;
std::atomic<long long> g_beat{0};
std::atomic<int> g_step{0};
pthread_t g_ui;
QWidget *g_viewW;                                      /* the graphics view (GLView / EglView) */

long long nowMs() { return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
void logRaw(const char *s) { size_t n = strlen(s); while (n) { ssize_t k = write(g_logfd, s, n); if (k <= 0) break; s += k; n -= k; } }
void logLine(const QString &s) { QByteArray b = (s + "\n").toUtf8(); logRaw(b.constData()); }

#if !defined(__SANITIZE_ADDRESS__)
void fatal(int sig) {                                  /* plain builds: the backtrace into the log and stderr (ASan prints its own) */
    char b[96]; snprintf(b, sizeof b, "CRASH signal %d at step %d\n", sig, g_step.load());
    logRaw(b); if (g_logfd != 2) { ssize_t r = write(2, b, strlen(b)); (void)r; }
    void *fr[128]; int n = backtrace(fr, 128);
    backtrace_symbols_fd(fr, n, 2); if (g_logfd != 2) backtrace_symbols_fd(fr, n, g_logfd);
    signal(sig, SIG_DFL); raise(sig);
}
#endif

QString encSeg(const QString &s) { return QString::fromLatin1(QUrl::toPercentEncoding(s, " #=,!()[]{}:'\"+-*.<>@$&?~^`")); }   /* '/', '|', ';', TAB encoded */
QString dec(const QString &s) { return QUrl::fromPercentEncoding(s.toLatin1()); }
QString plainText(QString s) { s.remove('&'); s.replace('\n', ' '); s.replace('\t', ' '); return s.trimmed(); }

int g_exitFrom;                                        /* MCAMUI_FUZZ_EXIT: the first step that may end the program (0: none) */
bool exitOn() { return g_exitFrom > 0 && g_step.load() >= g_exitFrom; }
bool dangerous(const QString &t0) {                    /* commands that end the run (not a finding) */
    if (exitOn()) return false;
    QString t = plainText(t0).toLower();
    return t == "exit" || t == "quit" || t.startsWith("exit ") || t == "close window";
}

QString winKey(QWidget *tl, MainWindow *mw) {
    if (tl == mw) return "main";
    return encSeg(tl->metaObject()->className()) + "|" + encSeg(tl->objectName()) + "|" + encSeg(tl->windowTitle());
}

QList<QWidget *> topWindows(MainWindow *mw) {
    QList<QWidget *> r;
    for (QWidget *tl : QApplication::topLevelWidgets()) {
        if (!tl->isVisible() || !tl->isWindow() || !tl->windowHandle()) continue;
        if (tl->windowType() == Qt::ToolTip || tl->objectName() == "qtooltip_label" || tl->inherits("QTipLabel")) continue;
        if (tl->width() < 4 || tl->height() < 4) continue;
        r << tl;
    }
    std::stable_sort(r.begin(), r.end(), [mw](QWidget *a, QWidget *b) { return (a == mw) > (b == mw); });
    return r;
}

QWidget *findWin(const QString &key, MainWindow *mw) {
    if (key == "main") return mw;
    QStringList k = key.split('|');
    QList<QWidget *> ws = topWindows(mw);
    for (int pass = 0; pass < 3; pass++)
        for (QWidget *tl : ws) {
            if (tl == mw) continue;
            QStringList m = winKey(tl, mw).split('|');
            if (m.value(0) != k.value(0)) continue;
            if (pass == 0 && (m.value(1) != k.value(1) || m.value(2) != k.value(2))) continue;
            if (pass == 1 && m.value(2) != k.value(2)) continue;
            return tl;
        }
    return nullptr;
}

QString widgetPath(QWidget *w, QWidget *win) {
    QStringList segs;
    for (QWidget *c = w; c && c != win; c = c->parentWidget()) {
        QWidget *p = c->parentWidget(); if (!p) break;
        int k = 0;
        for (QObject *o : p->children()) {
            if (o == c) break;
            if (o->isWidgetType() && o->metaObject() == c->metaObject() && o->objectName() == c->objectName()) k++;
        }
        segs.prepend(encSeg(c->metaObject()->className()) + "|" + encSeg(c->objectName()) + "|" + QString::number(k));
    }
    return segs.isEmpty() ? QString(".") : segs.join('/');
}

QWidget *findWidget(QWidget *win, const QString &path) {
    if (path == ".") return win;
    QWidget *c = win;
    for (const QString &seg : path.split('/')) {
        QStringList f = seg.split('|');
        QString cls = dec(f.value(0)), nm = dec(f.value(1)); int want = f.value(2).toInt(), k = 0; QWidget *hit = nullptr;
        for (QObject *o : c->children()) {
            if (!o->isWidgetType() || o->metaObject()->className() != cls || o->objectName() != nm) continue;
            if (k++ == want) { hit = static_cast<QWidget *>(o); break; }
        }
        if (!hit) return nullptr;
        c = hit;
    }
    return c;
}

/* a place to click: the widget (an item view's viewport for its rows), the item, the rect in the widget */
/* the kinds of place (a random kind first, then one of its places: the ribbon's hundreds of buttons do not drown the rows) */
enum { C_ROW, C_VIEW, C_BUTTON, C_TAB, C_INPUT, C_MENU, C_EMPTY, C_N };
const int CAT_W[C_N] = { 30, 12, 25, 10, 13, 30, 3 };
struct Target { QPointer<QWidget> w; QString item; QRect r; QString desc; int cat = C_BUTTON; };
bool inRibbon(QWidget *c) { for (QWidget *p = c; p; p = p->parentWidget()) if (p->inherits("SARibbonBar") || p->inherits("SARibbonGallery") || p->inherits("SARibbonGalleryViewport")) return true; return false; }

QString idxText(const QModelIndex &i) { return plainText(i.data(Qt::DisplayRole).toString()); }

void walkView(QAbstractItemView *v, const QModelIndex &par, const QString &ip, const QString &tp, int depth, QList<Target> &out, std::mt19937 &rng) {
    QAbstractItemModel *m = v->model(); if (!m || depth > 8) return;
    int nr = m->rowCount(par), nc = m->columnCount(par); if (nr > 3000) nr = 3000;
    QRect vp = v->viewport()->rect();
    auto *tv = qobject_cast<QTreeView *>(v);
    for (int r = 0; r < nr; r++) {
        QModelIndex i0 = m->index(r, 0, par);
        QString ip1 = ip.isEmpty() ? QString::number(r) : ip + "/" + QString::number(r);
        QString tp1 = (tp.isEmpty() ? QString() : tp + "/") + encSeg(idxText(i0));
        QRect rc = v->visualRect(i0);
        if (rc.isValid() && rc.intersects(vp) && !(tv && tv->isRowHidden(r, par))) {
            int c = nc > 1 ? (int)(rng() % (unsigned)nc) : 0;
            if (c && (tv && tv->isColumnHidden(c))) c = 0;
            QRect cr = v->visualRect(m->index(r, c, par)); if (!cr.isValid() || cr.width() < 2) { c = 0; cr = rc; }
            Target t; t.w = v->viewport(); t.item = QString("row=%1;col=%2;txt=%3").arg(ip1).arg(c).arg(tp1); t.r = cr.intersected(vp);
            t.desc = QString(v->metaObject()->className()) + " row '" + idxText(i0) + "'"; t.cat = inRibbon(v) ? C_BUTTON : C_ROW;
            if (!t.r.isEmpty()) out << t;
        }
        if (tv && tv->isExpanded(i0) && m->rowCount(i0) > 0) walkView(v, i0, ip1, tp1, depth + 1, out, rng);
    }
}

QModelIndex resolveRow(QAbstractItemView *v, const QString &item, int *col) {
    QAbstractItemModel *m = v->model(); if (!m) return QModelIndex();
    QString rows, txt; *col = 0;
    for (const QString &kv : item.split(';')) {
        if (kv.startsWith("row=")) rows = kv.mid(4); else if (kv.startsWith("col=")) *col = kv.mid(4).toInt(); else if (kv.startsWith("txt=")) txt = kv.mid(4);
    }
    QStringList ri = rows.split('/'), ti = txt.split('/');
    /* by the texts first (the k-th row of that text where the index path's row had it), else by the indexes */
    QModelIndex par; bool ok = true;
    for (int d = 0; d < ri.size() && ok; d++) {
        QString want = dec(ti.value(d)); int wantRow = ri[d].toInt(), n = m->rowCount(par), best = -1;
        for (int r = 0; r < n; r++) if (idxText(m->index(r, 0, par)) == want && (best < 0 || abs(r - wantRow) < abs(best - wantRow))) best = r;
        if (best < 0) { ok = false; break; }
        par = m->index(best, 0, par);
    }
    if (!ok) {
        par = QModelIndex();
        for (const QString &s : ri) { int r = s.toInt(); if (r >= m->rowCount(par)) return QModelIndex(); par = m->index(r, 0, par); }
    }
    if (*col >= m->columnCount(par.parent())) *col = 0;
    return par;
}

bool interactive(QWidget *c) {
    return qobject_cast<QAbstractButton *>(c) || qobject_cast<QComboBox *>(c) || qobject_cast<QLineEdit *>(c) || qobject_cast<QAbstractSpinBox *>(c)
        || qobject_cast<QTabBar *>(c) || qobject_cast<QAbstractItemView *>(c) || (qobject_cast<QAbstractSlider *>(c) && !qobject_cast<QScrollBar *>(c))
        || qobject_cast<QOpenGLWidget *>(c) || qobject_cast<QMenu *>(c) || (qobject_cast<QGroupBox *>(c) && static_cast<QGroupBox *>(c)->isCheckable())
        || c->inherits("ads::CDockWidgetTab") || c == g_viewW;   /* the managers' dock tabs; the graphics view */
}

void collect(QWidget *win, QWidget *c, QList<Target> &out, std::mt19937 &rng) {
    if (c != win && (!c->isVisible() || c->isWindow())) return;
    if (!c->isEnabled()) return;
    if (c->width() > 1 && c->height() > 1 && interactive(c)) {
        if (auto *v = qobject_cast<QAbstractItemView *>(c)) { walkView(v, v->rootIndex(), QString(), QString(), 0, out, rng);
            Target t; t.w = v->viewport(); t.item = "-"; t.r = v->viewport()->rect(); t.desc = QString(v->metaObject()->className()) + " (empty space)"; t.cat = C_EMPTY; out << t; }
        else if (auto *tb = qobject_cast<QTabBar *>(c)) {
            for (int i = 0; i < tb->count(); i++) if (tb->isTabVisible(i) && tb->isTabEnabled(i)) {
                Target t; t.w = tb; t.item = QString("tab=%1;txt=%2").arg(i).arg(encSeg(plainText(tb->tabText(i)))); t.r = tb->tabRect(i).intersected(tb->rect());
                t.desc = "tab '" + plainText(tb->tabText(i)) + "'"; t.cat = C_TAB; if (!t.r.isEmpty()) out << t; }
        } else if (auto *mu = qobject_cast<QMenu *>(c)) {
            int i = 0;
            for (QAction *a : mu->actions()) { int k = i++; if (a->isSeparator() || !a->isVisible() || dangerous(a->text())) continue;
                Target t; t.w = mu; t.item = QString("act=%1;txt=%2").arg(k).arg(encSeg(plainText(a->text()))); t.r = mu->actionGeometry(a);
                t.desc = "menu item '" + plainText(a->text()) + "'"; t.cat = C_MENU; if (!t.r.isEmpty()) out << t; }
        } else {
            QString tx;
            if (auto *b = qobject_cast<QAbstractButton *>(c)) tx = b->text().isEmpty() ? b->toolTip() : b->text();
            else if (auto *cb = qobject_cast<QComboBox *>(c)) tx = cb->currentText();
            if (!dangerous(tx)) {
                Target t; t.w = c; t.item = "-"; t.r = c->rect(); t.desc = QString(c->metaObject()->className()) + (tx.isEmpty() ? QString() : " '" + plainText(tx).left(40) + "'");
                t.cat = c == g_viewW ? C_VIEW : qobject_cast<QAbstractButton *>(c) && !qobject_cast<QAbstractButton *>(c)->isCheckable() ? C_BUTTON
                      : c->inherits("ads::CDockWidgetTab") ? C_TAB : C_INPUT;
                out << t;
            }
        }
        if (qobject_cast<QAbstractItemView *>(c) || qobject_cast<QComboBox *>(c) || qobject_cast<QAbstractSpinBox *>(c)) return;   /* their parts are theirs */
    }
    for (QObject *o : c->children()) if (o->isWidgetType()) collect(win, static_cast<QWidget *>(o), out, rng);
}

class Fuzzer : public QObject {
public:
    Fuzzer(MainWindow *w) : w_(w) {}
    bool start();
protected:
    bool eventFilter(QObject *o, QEvent *e) override {   /* the main window is not closed (the run would end, not a finding) */
        if (o == w_ && e->type() == QEvent::Close) {
            if (exitOn()) { logLine(QString("    (main window close at step %1)").arg(n_)); return false; }   /* MainWindow::closeEvent decides */
            logLine(QString("    (main window close refused at step %1)").arg(n_)); e->ignore(); return true; }
        return false;
    }
private:
    void tick();
    void step();
    QString generate();
    bool run(const QString &line);
    QString genClick(QWidget *win, bool inModal);
    QString genKey(QWidget *top);
    QString genFileDlg(QFileDialog *fd);
    QString genAct();
    QString genFocus();
    QString fmtClick(QWidget *win, const Target &t, double fx, double fy, const QString &btn, int mods, int count);
    QWidget *busyWin();
    bool doClick(const QStringList &f);
    bool doDrag(const QStringList &f);
    bool doWheel(const QStringList &f);
    bool doKey(const QString &seq);
    void doType(const QString &text);
    bool doAct(const QString &key);
    bool doViewEnt(const QStringList &f);
    bool doFileDlg(const QStringList &f);
    QString genToolpaths();
    QString pickActs(const char *const *words, int nw);
    QWidget *topTarget();
    bool point(QWidget *win, QWidget *wd, const QString &item, double fx, double fy, QPoint *wp);
    void mouse(QWidget *win, QPoint wp, Qt::MouseButton b, Qt::KeyboardModifiers m, int count);
    unsigned rnd(unsigned n) { return n ? (unsigned)(rng_() % n) : 0; }
    double frnd() { return (rng_() % 10001) / 10000.0; }
    QList<QAction *> acts(QStringList *keys);
    void finish(const char *why);

    MainWindow *w_;
    std::mt19937 rng_;
    QTimer timer_;
    int steps_ = 300, n_ = 0, depth_ = 0, hang_ = 90, busyMax_ = 300;
    bool replay_ = false; QStringList lines_; int li_ = 0;
    QString parts_, out_;
    QStringList partFiles_;
    long long busySince_ = 0;
    int ts_ = 100000;                                  /* the input events' time: 1 s between steps (no double click across steps) */
    bool waiting_ = false, scheduled_ = false;
    QString focus_;                                    /* MCAMUI_FUZZ_FOCUS */
    bool busyStep_ = false;                            /* the step being generated is for a progress window */
    int chainN_ = 0;                                   /* FOCUS=toolpaths: steps generated while a tool window / a chaining is up */
};

bool Fuzzer::start() {
    QByteArray lp = qgetenv("MCAMUI_FUZZ_LOG");
    if (!lp.isEmpty()) { int fd = open(lp.constData(), O_WRONLY | O_CREAT | O_TRUNC | O_CLOEXEC, 0644); if (fd >= 0) g_logfd = fd; }
    if (qEnvironmentVariableIsSet("MCAMUI_FUZZ_STEPS")) steps_ = qEnvironmentVariableIntValue("MCAMUI_FUZZ_STEPS");
    if (qEnvironmentVariableIsSet("MCAMUI_FUZZ_HANG")) hang_ = qEnvironmentVariableIntValue("MCAMUI_FUZZ_HANG");
    if (qEnvironmentVariableIsSet("MCAMUI_FUZZ_BUSY")) busyMax_ = qEnvironmentVariableIntValue("MCAMUI_FUZZ_BUSY");
    g_exitFrom = qEnvironmentVariableIsSet("MCAMUI_FUZZ_EXIT") ? std::max(1, qEnvironmentVariableIntValue("MCAMUI_FUZZ_EXIT")) : 0;
    parts_ = qEnvironmentVariable("MCAMUI_FUZZ_PARTS"); out_ = qEnvironmentVariable("MCAMUI_FUZZ_OUT"); focus_ = qEnvironmentVariable("MCAMUI_FUZZ_FOCUS");
    if (!parts_.isEmpty()) for (const QString &f : QDir(parts_).entryList(QDir::Files, QDir::Name)) if (!f.endsWith(".mcamui")) partFiles_ << f;
    QString rp = qEnvironmentVariable("MCAMUI_FUZZ_REPLAY");
    unsigned seed = (unsigned)qEnvironmentVariable("MCAMUI_FUZZ").toULong();
    if (!rp.isEmpty()) {
        QFile f(rp); if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) { fprintf(stderr, "uifuzz: cannot read %s\n", rp.toUtf8().constData()); return false; }
        for (const QString &l : QString::fromUtf8(f.readAll()).split('\n')) if (!l.isEmpty() && l[0].isDigit()) lines_ << l;
        replay_ = true; steps_ = lines_.size();
    }
    rng_.seed(seed);
    logLine(QString("BEGIN seed=%1 steps=%2 %3 part=%4%5").arg(seed).arg(steps_).arg(replay_ ? "replay=" + rp : QString("generate"))
            .arg(loaded && F.path[0] ? QString::fromUtf8(F.path) : QString("-")).arg(focus_.isEmpty() ? QString() : " focus=" + focus_));
#if !defined(__SANITIZE_ADDRESS__)
    for (int s : { SIGSEGV, SIGBUS, SIGFPE, SIGILL, SIGABRT }) signal(s, fatal);
#endif
    g_ui = pthread_self(); g_beat = nowMs(); g_viewW = w_->view()->widget();
    int rssMax = qEnvironmentVariableIntValue("MCAMUI_FUZZ_RSS");   /* MB: a resident size above it = a finding (the UI thread's backtrace) */
    std::thread([this, rssMax] {                        /* the watchdog: the UI thread's ticks stopped = a hang */
        for (;;) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            if (rssMax > 0) {
                long pages = 0, res = 0; FILE *sf = fopen("/proc/self/statm", "r");
                if (sf) { if (fscanf(sf, "%ld %ld", &pages, &res) != 2) res = 0; fclose(sf); }
                long mb = res * (sysconf(_SC_PAGESIZE) / 1024) / 1024;
                if (mb > rssMax) {
                    char b[96]; snprintf(b, sizeof b, "MEMORY resident %ld MB at step %d\n", mb, g_step.load()); logRaw(b);
                    if (g_logfd != 2) { ssize_t r = write(2, b, strlen(b)); (void)r; }
                    pthread_kill(g_ui, SIGABRT);
                    std::this_thread::sleep_for(std::chrono::seconds(20)); _exit(125);
                }
            }
            if (nowMs() - g_beat.load() > hang_ * 1000LL) {
                char b[96]; snprintf(b, sizeof b, "HANG no event loop progress for %d s at step %d\n", hang_, g_step.load()); logRaw(b);
                if (g_logfd != 2) { ssize_t r = write(2, b, strlen(b)); (void)r; }
                pthread_kill(g_ui, SIGABRT);
                std::this_thread::sleep_for(std::chrono::seconds(20)); _exit(124);
            }
        }
    }).detach();
    w_->activateWindow();
    w_->installEventFilter(this);
    connect(&timer_, &QTimer::timeout, this, [this] { tick(); });
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { logLine(QString("QUIT the program closed at step %1").arg(n_)); });
    timer_.start(qEnvironmentVariableIsSet("MCAMUI_FUZZ_TICK") ? qEnvironmentVariableIntValue("MCAMUI_FUZZ_TICK") : 25);
    return true;
}

void Fuzzer::finish(const char *why) {
    logLine(QString("END %1 after %2 steps").arg(why).arg(n_));
    fflush(stdout); fflush(stderr);
    _exit(0);                                          /* no shutdown: what a step left half done is not a finding */
}

/* the repeating timer beats and schedules; each step runs from its own single-shot timer: a timer does not fire again
   while its own handler runs, so a step that opens a modal loop could not be followed by one inside it */
void Fuzzer::tick() {
    g_beat = nowMs();
    if (scheduled_ || waiting_ || depth_ > 12) return; /* a wait step's own loop / nested modal loops: enough */
    /* FUZZ-F15: a message box / question of the computation (its end's "... was not generated", latheaskdlg's questions) is modal while
       g_regen_busy is still set (the input hold is off then): it takes ordinary steps, as a user answers it */
    QWidget *askW = g_regen_busy ? QApplication::activeModalWidget() : nullptr;
    bool ask = askW && !askW->inherits("QProgressDialog");
    if (g_regen_busy && !ask) {
        if (!busySince_) busySince_ = nowMs();
        if (nowMs() - busySince_ > busyMax_ * 1000LL) { logLine(QString("HANG busy (toolpath computation) for %1 s at step %2").arg(busyMax_).arg(n_)); pthread_kill(g_ui, SIGABRT); }
        /* its progress window takes a step now and then (generated: about one a second once it shows; replayed: the next step when it is one) */
        bool go = busyWin() && (replay_ ? li_ < lines_.size() && lines_[li_].section('\t', 1, 1) == "busy" : nowMs() - busySince_ > 500 && rnd(40) == 0);
        if (!go) return;
        scheduled_ = true;
        QTimer::singleShot(0, this, [this] { scheduled_ = false; if (!waiting_ && g_regen_busy && busyWin()) { busyStep_ = true; step(); busyStep_ = false; } });
        return;
    }
    busySince_ = 0;
    scheduled_ = true;
    QTimer::singleShot(0, this, [this] { scheduled_ = false;
        QWidget *m = QApplication::activeModalWidget();
        if (!waiting_ && (!g_regen_busy || (m && !m->inherits("QProgressDialog")))) step(); });
}
QWidget *Fuzzer::busyWin() {                           /* the shown progress window of a computation (regenprogress.h RegenProgress) */
    for (QWidget *tl : topWindows(w_)) if (tl != w_ && tl->inherits("QProgressDialog")) return tl;
    return nullptr;
}

void Fuzzer::step() {
    if (n_ >= steps_) { finish(replay_ ? "replayed" : "steps"); return; }
    QString line;
    if (replay_) line = lines_[li_++];
    else line = QString("%1\t%2%3").arg(n_).arg(busyStep_ ? "busy\t" : "").arg(generate());
    n_++; g_step = n_;
    logLine(line);
    depth_++;
    ts_ += 1000;
    if (!run(line) && replay_) {                       /* a replayed step that could not run here: say what held it (case writing) */
        QWidget *t = topTarget();
        logLine(QString("    (not run: %1)").arg(t ? QString("%1 '%2'").arg(t->metaObject()->className(), t->windowTitle()) : QString("no target")));
    }
    depth_--;
    g_beat = nowMs();
}

QWidget *Fuzzer::topTarget() {
    if (QWidget *p = QApplication::activePopupWidget()) return p;
    if (QWidget *m = QApplication::activeModalWidget()) return m;
    return nullptr;
}

QList<QAction *> Fuzzer::acts(QStringList *keys) {
    QList<QAction *> all = w_->findChildren<QAction *>(), r; QHash<QString, int> occ;
    for (QAction *a : all) {
        QString t = plainText(a->text()); int k = occ.value(t, 0); occ[t] = k + 1;
        if (a->isSeparator() || t.isEmpty()) continue;
        if (keys) { if (!a->isEnabled() || !a->isVisible() || dangerous(t)) continue;
            bool shown = false;   /* only a command whose button or menu entry the user can reach now */
            for (QObject *o : a->associatedObjects()) {
                auto *wd = qobject_cast<QWidget *>(o); if (!wd) continue;
                if (auto *mu = qobject_cast<QMenu *>(wd)) { for (QObject *o2 : mu->menuAction()->associatedObjects()) if (auto *w2 = qobject_cast<QWidget *>(o2)) if (!qobject_cast<QMenu *>(w2) && w2->isVisible()) shown = true; }
                else if (wd->isVisible()) shown = true;
            }
            if (!shown) continue;
            keys->append(encSeg(t) + "#" + QString::number(k)); }
        r << a;
    }
    return r;
}

QString Fuzzer::genAct() {
    QStringList keys; acts(&keys);
    if (keys.isEmpty()) return QString();
    return "act\t" + keys[rnd(keys.size())];
}

QString Fuzzer::genKey(QWidget *top) {
    static const char *keys[] = { "Esc", "Esc", "Esc", "Return", "Return", "Enter", "Tab", "Shift+Tab", "Space", "Del", "Backspace", "Up", "Down", "Left", "Right",
        "PgUp", "PgDown", "Home", "End", "F1", "F2", "F3", "F4", "F5", "F6", "F7", "F8", "F9", "F10", "F11", "F12", "Ctrl+Z", "Ctrl+Z", "Ctrl+Y", "Ctrl+A",
        "Ctrl+C", "Ctrl+V", "Ctrl+X", "Ctrl+N", "Ctrl+O", "Ctrl+S", "Ctrl+E", "Ctrl+U", "Alt+F12", "Alt+A", "Alt+C", "Alt+O", "Alt+S", "Alt+1", "Alt+2", "Alt+T",
        "Alt+Z", "Alt+F1", "Alt+F8", "Alt+F9", "Shift+F1", "Ctrl+F1", "A", "C", "D", "L", "P", "X", "Y", "Z", "0", "1", "5", "Shift+Del", "Ctrl+Del", "Ctrl+Up" };
    (void)top;
    return QString("key\t") + keys[rnd(sizeof keys / sizeof *keys)];
}

QString Fuzzer::genFileDlg(QFileDialog *fd) {
    if (fd->fileMode() == QFileDialog::Directory) return rnd(2) ? "filedlg\tdir\t-" : "filedlg\treject\t-";
    if (fd->acceptMode() == QFileDialog::AcceptSave) return rnd(4) ? QString("filedlg\tsave\tfz%1").arg(n_) : "filedlg\treject\t-";
    if (partFiles_.isEmpty() || !rnd(3)) return "filedlg\treject\t-";
    return "filedlg\topen\t" + encSeg(partFiles_[rnd(partFiles_.size())]);
}

QString Fuzzer::genClick(QWidget *win, bool inModal) {
    QList<Target> ts; collect(win, win, ts, rng_);
    if (ts.isEmpty()) return QString();
    QList<int> byCat[C_N]; for (int i = 0; i < ts.size(); i++) byCat[ts[i].cat] << i;
    int tot = 0; for (int c = 0; c < C_N; c++) if (!byCat[c].isEmpty()) tot += CAT_W[c];
    for (int tries = 0; tries < 8; tries++) {
        int x = (int)rnd(tot), c = 0; for (; c < C_N; c++) { if (byCat[c].isEmpty()) continue; if (x < CAT_W[c]) break; x -= CAT_W[c]; }
        const Target &t = ts[byCat[c][rnd(byCat[c].size())]];
        double fx = 0.05 + 0.9 * frnd(), fy = 0.15 + 0.7 * frnd();
        if (t.cat == C_ROW && rnd(100) < 15) fx = -0.5;   /* a tree row's expand / collapse arrow */
        QPoint wp; if (!point(win, t.w, t.item, fx, fy, &wp)) continue;
        unsigned r = rnd(100); QString btn = r < 72 ? "L" : r < 94 ? "R" : "M";
        int count = rnd(100) < 18 ? 2 : 1;
        int mods = 0; unsigned mr = rnd(100); if (mr < 6) mods = Qt::ControlModifier; else if (mr < 10) mods = Qt::ShiftModifier; else if (mr < 11) mods = Qt::AltModifier;
        if (!inModal && rnd(100) < 5 && t.item != "-" && t.item.startsWith("row=")) {   /* a drag between two rows of one view (op drag) */
            for (int k = 0; k < 6; k++) { const Target &u = ts[rnd(ts.size())]; if (u.w != t.w || !u.item.startsWith("row=")) continue;
                return QStringList{ "drag", winKey(win, w_), widgetPath(t.w, win), t.item, QString::number(fx, 'f', 3), QString::number(fy, 'f', 3),
                                    u.item, "0.500", "0.500", "# " + t.desc + " -> " + u.desc }.join('\t'); }
        }
        if (t.w == g_viewW && rnd(100) < 15)
            return QStringList{ "wheel", winKey(win, w_), widgetPath(t.w, win), QString::number(fx, 'f', 3), QString::number(fy, 'f', 3),
                                QString::number((int)rnd(5) - 2), "# " + t.desc }.join('\t');
        return fmtClick(win, t, fx, fy, btn, mods, count);
    }
    return QString();
}
QString Fuzzer::fmtClick(QWidget *win, const Target &t, double fx, double fy, const QString &btn, int mods, int count) {
    /* joined, not QString::arg: an encoded title / path / text holds "%2F" etc., which a later arg() would take for its place marker */
    return QStringList{ "click", winKey(win, w_), widgetPath(t.w, win), t.item, QString::number(fx, 'f', 3), QString::number(fy, 'f', 3),
                        btn, QString::number(mods), QString::number(count), "# " + t.desc }.join('\t');
}
/* MCAMUI_FUZZ_FOCUS: the focus window when it is up (most input there: clicks on its pages / controls / buttons, typed values,
   keys), else the way to open it: opdlg - an op's Parameters row in the Toolpaths Manager (an op row's arrow expands it),
   toolmgr - the Tool Manager command */
QString Fuzzer::genFocus() {
    const char *cls = focus_ == "toolmgr" ? "ToolManagerDialog" : "OpDialog";
    if (focus_ == "toolpaths") { bool dlg = false; for (QWidget *tl : topWindows(w_)) if (tl != w_ && tl->inherits(cls)) dlg = true;
                                 if (!dlg) return genToolpaths(); }
    for (QWidget *tl : topWindows(w_)) {
        if (tl == w_ || !tl->inherits(cls)) continue;
        unsigned r = rnd(100);
        if (r < 70) {                                  /* its controls; the closing buttons (OK / Cancel / the title's X) rarely, so the pages get explored */
            bool closeOk = rnd(100) < (focus_ == "toolpaths" ? 30u : 10u); QString c;   /* toolpaths: on to the regen / backplot / post sooner */
            for (int k = 0; k < 6; k++) {
                c = genClick(tl, true);
                if (closeOk || !(c.endsWith("'OK'") || c.endsWith("'Cancel'") || c.contains("'Close'") || c.contains("'Hide dialog'"))) break;
            }
            return c;
        }
        if (r < 85) { static const char *tx[] = { "0", "1", "-1", "2.5", "10", "1000", "abc", "1e9", "-0", "0.001", "99999", "1/0", "x", "" };
                      return QString("type\t") + encSeg(tx[rnd(sizeof tx / sizeof *tx)]) + (rnd(2) ? "%0A" : ""); }
        if (r < 95) { static const char *ks[] = { "Tab", "Shift+Tab", "Up", "Down", "Space", "Return", "Esc", "Del", "Backspace", "Home", "End", "PgDown" };
                      return QString("key\t") + ks[rnd(sizeof ks / sizeof *ks)]; }
        return QString("wait\t%1").arg(100 + rnd(400));
    }
    if (focus_ == "toolmgr") {
        QStringList keys; acts(&keys); QStringList tm;
        for (const QString &k : keys) if (dec(k.left(k.lastIndexOf('#'))).contains("Tool Manager")) tm << k;
        return tm.isEmpty() ? QString() : "act\t" + tm[rnd(tm.size())];
    }
    QList<Target> ts; collect(w_, w_, ts, rng_);
    QList<int> par, ops;
    for (int i = 0; i < ts.size(); i++) {
        if (ts[i].cat != C_ROW) continue;
        bool inTp = false; for (QWidget *p = ts[i].w; p; p = p->parentWidget()) if (p->inherits("ToolpathsManager")) { inTp = true; break; }
        if (!inTp) continue;
        if (ts[i].desc.endsWith("row 'Parameters'")) par << i; else ops << i;
    }
    QPoint wp;
    if (!par.isEmpty() && rnd(100) < 80) { const Target &t = ts[par[rnd(par.size())]]; if (point(w_, t.w, t.item, 0.5, 0.5, &wp)) return fmtClick(w_, t, 0.5, 0.5, "L", 0, 1); }
    if (!ops.isEmpty()) { const Target &t = ts[ops[rnd(ops.size())]]; if (point(w_, t.w, t.item, -0.5, 0.5, &wp)) return fmtClick(w_, t, -0.5, 0.5, "L", 0, 1); }
    return QString();
}

/* FOCUS=toolpaths: a tool window up (the chaining's, the Drill Point Manager, Backplot ...): entity picks, its buttons, Enter / Esc;
   else a new op from a gallery item of the active machine, the Toolpaths Manager's toolbar (regenerate / backplot / post / select),
   an op's Parameters row (the op dialog then takes the steps as opdlg's), a click on a manager row */
QString Fuzzer::pickActs(const char *const *words, int nw) {
    QStringList keys; acts(&keys); QStringList m;
    for (const QString &k : keys) { QString t = dec(k.left(k.lastIndexOf('#'))); for (int i = 0; i < nw; i++) if (t.contains(QLatin1String(words[i]), Qt::CaseInsensitive)) { m << k; break; } }
    return m.isEmpty() ? QString() : "act\t" + m[rnd(m.size())];
}
QString Fuzzer::genToolpaths() {
    QWidget *tw = nullptr;
    for (QWidget *tl : topWindows(w_)) if (tl != w_ && tl->inherits("FloatDlg")) { tw = tl; break; }
    bool chaining = cam_mode || ms_phase != MS_OFF;
    unsigned r = rnd(100);
    chainN_ = tw || chaining ? chainN_ + 1 : 0;
    if ((tw || chaining) && chainN_ > 40 && rnd(100) < 25) {   /* a chaining that does not get on (random picks): ended, the next op started */
        if (tw && rnd(2)) { QList<Target> ts; collect(tw, tw, ts, rng_);
            for (const Target &t : ts) if (t.desc.endsWith("'Cancel'") || t.desc.contains("'Close'")) { QPoint wp; if (point(tw, t.w, t.item, 0.5, 0.5, &wp)) return fmtClick(tw, t, 0.5, 0.5, "L", 0, 1); } }
        return "key\tEsc";
    }
    if (tw || chaining) {
        if (r < 35 && loaded && F.nents > 0) {
            for (int k = 0; k < 8; k++) { int e = (int)rnd(F.nents); if (!F.ents[e].type) continue;
                return QString("viewent\t%1\tL\t1\t%2").arg(e).arg(rnd(100) < 8 ? (int)Qt::ShiftModifier : 0); }
        }
        if (r < 75 && tw) {                            /* its controls, its OK-like buttons more often (the chaining goes on to the op dialog) */
            QList<Target> ts; collect(tw, tw, ts, rng_); QList<int> okb;
            for (int i = 0; i < ts.size(); i++) if (ts[i].desc.endsWith("'OK'")) okb << i;
            if (!okb.isEmpty() && rnd(100) < 50) { const Target &t = ts[okb[rnd(okb.size())]]; QPoint wp; if (point(tw, t.w, t.item, 0.5, 0.5, &wp)) return fmtClick(tw, t, 0.5, 0.5, "L", 0, 1); }
            QString c = genClick(tw, false); if (!c.isEmpty()) return c;
        }
        if (r < 88) return rnd(3) ? "key\tReturn" : "key\tEnter";
        if (r < 92) return "key\tEsc";
        return QString("wait\t%1").arg(100 + rnd(400));
    }
    if (r < 40) {
        QList<QPair<QAction *, QString>> g = w_->fuzzGallery();
        if (!g.isEmpty()) return "gal\t" + encSeg(g[rnd(g.size())].second);
    }
    if (r < 58) { static const char *const w[] = { "Regenerate", "Backplot", "Post selected", "Select all", "Simulat", "Lock", "Toggle", "Verify" };
                  QString a = pickActs(w, rnd(100) < 90 ? 7 : 8); if (!a.isEmpty()) return a; }   /* Verify (ModuleWorks) one time in ten */
    QList<Target> ts; collect(w_, w_, ts, rng_); QList<int> par, rows;
    for (int i = 0; i < ts.size(); i++) {
        if (ts[i].cat != C_ROW) continue;
        bool inTp = false; for (QWidget *p = ts[i].w; p; p = p->parentWidget()) if (p->inherits("ToolpathsManager")) { inTp = true; break; }
        if (!inTp) continue;
        if (ts[i].desc.endsWith("row 'Parameters'")) par << i; else rows << i;
    }
    QPoint wp;
    if (r < 75 && !par.isEmpty()) { const Target &t = ts[par[rnd(par.size())]]; if (point(w_, t.w, t.item, 0.5, 0.5, &wp)) return fmtClick(w_, t, 0.5, 0.5, "L", 0, 1); }
    if (!rows.isEmpty()) { const Target &t = ts[rows[rnd(rows.size())]]; double fx = rnd(100) < 30 ? -0.5 : 0.5;
        if (point(w_, t.w, t.item, fx, 0.5, &wp)) return fmtClick(w_, t, fx, 0.5, rnd(100) < 80 ? "L" : "R", rnd(100) < 10 ? (int)Qt::ControlModifier : 0, 1); }
    return QString();
}

QString Fuzzer::generate() {
    QString s;
    if (busyStep_) {                                     /* a progress window: its buttons, Esc or a wait */
        QWidget *bw = busyWin(); unsigned r = rnd(100);
        if (bw && r < 50) s = genClick(bw, true);
        else if (r < 75) s = "key\tEsc";
        else s = QString("wait\t%1").arg(100 + rnd(900));
        return s.isEmpty() ? QString("wait\t50") : s;
    }
    for (int tries = 0; tries < 20 && s.isEmpty(); tries++) {
        QWidget *top = topTarget();
        unsigned r = rnd(1000);
        const char *fcls = focus_ == "toolmgr" ? "ToolManagerDialog" : "OpDialog";
        bool inFocus = top && top->inherits(fcls);     /* the focus window is modal itself */
        if (!top && !focus_.isEmpty()) for (QWidget *tl : topWindows(w_)) if (tl != w_ && tl->isVisible() && (tl->inherits(fcls) || (focus_ == "toolpaths" && tl->inherits("FloatDlg")))) inFocus = true;   /* or up, modeless */
        if (!focus_.isEmpty() && ((!top && r < (inFocus ? 900u : 650u)) || (inFocus && r < 900))) { s = genFocus(); if (!s.isEmpty()) break; r = rnd(1000); }
        if (auto *fd = qobject_cast<QFileDialog *>(top)) { s = genFileDlg(fd); break; }
        if (top) {                                       /* a popup / modal window: the input goes there only */
            if (top == QApplication::activePopupWidget() && r < 150) s = genClick(w_, false);   /* a click outside a popup (it closes) */
            else if (r < 640) s = genClick(top, true);
            else if (r < 900) s = genKey(top);
            else if (r < 960) { static const char *tx[] = { "0", "1", "-1", "2.5", "10", "1000", "abc", "1e9", "-0", "0.001", "99999", "1/0", "x", "" };
                                s = QString("type\t") + encSeg(tx[rnd(sizeof tx / sizeof *tx)]) + (rnd(2) ? "%0A" : ""); }
            else s = QString("wait\t%1").arg(100 + rnd(600));
            continue;
        }
        if (exitOn() && rnd(1000) < 6) { s = "close"; break; }   /* (only with MCAMUI_FUZZ_EXIT: the other seeds' sequences unchanged) */
        QList<QWidget *> ws = topWindows(w_);
        QWidget *win = (ws.size() > 1 && rnd(100) < 40) ? ws[1 + rnd(ws.size() - 1)] : w_;
        if (r < 230) s = genAct();
        else if (r < 640) s = genClick(win, false);
        else if (r < 760 && loaded && F.nents > 0 && !qEnvironmentVariableIsSet("MCAMUI_FUZZ_NOVIEWENT")) {
            int e = (int)rnd(F.nents);
            if (F.ents[e].type) { unsigned b = rnd(100); s = QString("viewent\t%1\t%2\t%3\t%4").arg(e).arg(b < 85 ? "L" : "R").arg(rnd(100) < 10 ? 2 : 1).arg(rnd(100) < 10 ? (int)Qt::ShiftModifier : 0); }
        }
        else if (r < 900) s = genKey(nullptr);
        else if (r < 930) { static const char *tx[] = { "0", "1", "2.5", "-3", "abc", "10" }; s = QString("type\t") + tx[rnd(6)] + (rnd(2) ? "%0A" : ""); }
        else if (r < 950 && !focus_.isEmpty() && rnd(5)) s = QString("wait\t%1").arg(100 + rnd(400));   /* focus runs keep their part (its ops) longer */
        else if (r < 945 && !partFiles_.isEmpty()) s = "open\t" + encSeg(partFiles_[rnd(partFiles_.size())]);
        else if (r < 950) s = "new";
        else if (r < 975) s = QString("wait\t%1").arg(100 + rnd(900));
        else s = genClick(w_, false);
    }
    return s.isEmpty() ? QString("wait\t50") : s;
}

/* the window point of an item / a fraction of a widget; false when nothing of it can be clicked (covered, scrolled away) */
bool Fuzzer::point(QWidget *win, QWidget *wd, const QString &item, double fx, double fy, QPoint *wp) {
    if (!wd || !win) return false;
    QRect r = wd->rect();
    if (item.startsWith("row=")) {
        auto *v = qobject_cast<QAbstractItemView *>(wd->parentWidget()); if (!v) return false;
        int col; QModelIndex i = resolveRow(v, item, &col); if (!i.isValid()) return false;
        QModelIndex ic = v->model()->index(i.row(), col, i.parent());
        r = v->visualRect(ic.isValid() ? ic : i).intersected(wd->rect());
        if (r.isEmpty()) { v->scrollTo(i); r = v->visualRect(ic.isValid() ? ic : i).intersected(wd->rect()); }   /* (the user scrolls to it) */
        if (fx < 0) { auto *tv = qobject_cast<QTreeView *>(v); if (!tv || r.isEmpty()) return false;   /* the branch arrow left of the row */
            QRect r0 = v->visualRect(i); int ind = tv->indentation(); r = QRect(r0.left() - ind, r0.top(), ind, r0.height()).intersected(wd->rect()); fx = 0.5; }
    } else if (item.startsWith("tab=")) {
        auto *tb = qobject_cast<QTabBar *>(wd); if (!tb) return false;
        int k = item.section(';', 0, 0).mid(4).toInt(); QString tx = dec(item.section(';', 1).mid(4));
        for (int i = 0; i < tb->count(); i++) if (plainText(tb->tabText(i)) == tx) { k = i; break; }
        if (k >= tb->count()) return false;
        r = tb->tabRect(k).intersected(tb->rect());
    } else if (item.startsWith("act=")) {
        auto *mu = qobject_cast<QMenu *>(wd); if (!mu) return false;
        int k = item.section(';', 0, 0).mid(4).toInt(); QString tx = dec(item.section(';', 1).mid(4));
        QList<QAction *> as = mu->actions(); QAction *a = nullptr;
        for (QAction *x : as) if (plainText(x->text()) == tx) { a = x; break; }
        if (!a && k < as.size()) a = as[k];
        if (!a) return false;
        r = mu->actionGeometry(a);
    }
    if (r.isEmpty()) return false;
    QPoint lp(r.x() + (int)(fx * (r.width() - 1)), r.y() + (int)(fy * (r.height() - 1)));
    *wp = wd->mapTo(win, lp);
    if (wd == win) return true;
    QWidget *hit = win->childAt(*wp);
    return hit && (hit == wd || wd->isAncestorOf(hit));
}

void Fuzzer::mouse(QWidget *win, QPoint wp, Qt::MouseButton b, Qt::KeyboardModifiers m, int count) {
    QPointer<QWidget> pw(win);
    if (!win->isActiveWindow() && !QApplication::activePopupWidget()) win->activateWindow();
    auto send = [&](QEvent::Type ty, Qt::MouseButtons st, Qt::MouseButton bt) {
        if (!pw || !pw->windowHandle() || !pw->isVisible()) return false;
        QWindow *wh = pw->windowHandle();
        qt_handleMouseEvent(wh, QPointF(wp), wh->mapToGlobal(QPointF(wp)), st, bt, ty, m, ts_);
        ts_ += 20;
        return true;
    };
    if (!send(QEvent::MouseMove, Qt::NoButton, Qt::NoButton)) return;
    for (int c = 0; c < count; c++) {
        if (!send(QEvent::MouseButtonPress, b, b)) return;
        if (!send(QEvent::MouseButtonRelease, Qt::NoButton, b)) return;
    }
}

bool Fuzzer::doClick(const QStringList &f) {
    QWidget *win = findWin(f.value(1), w_); if (!win) return false;
    QWidget *wd = findWidget(win, f.value(2)); if (!wd) return false;
    QPoint wp; if (!point(win, wd, f.value(3), f.value(4).toDouble(), f.value(5).toDouble(), &wp)) return false;
    Qt::MouseButton b = f.value(6) == "R" ? Qt::RightButton : f.value(6) == "M" ? Qt::MiddleButton : Qt::LeftButton;
    mouse(win, wp, b, Qt::KeyboardModifiers(f.value(7).toInt()), qBound(1, f.value(8).toInt(), 2));
    return true;
}

bool Fuzzer::doDrag(const QStringList &f) {
    QWidget *win = findWin(f.value(1), w_); if (!win) return false;
    QWidget *wd = findWidget(win, f.value(2)); if (!wd) return false;
    QPoint a, b;
    if (!point(win, wd, f.value(3), f.value(4).toDouble(), f.value(5).toDouble(), &a)) return false;
    if (!point(win, wd, f.value(6), f.value(7).toDouble(), f.value(8).toDouble(), &b)) return false;
    QPointer<QWidget> pw(win);
    auto send = [&](QPoint p, QEvent::Type ty, Qt::MouseButtons st, Qt::MouseButton bt) {
        if (!pw || !pw->windowHandle() || !pw->isVisible()) return false;
        qt_handleMouseEvent(pw->windowHandle(), QPointF(p), pw->windowHandle()->mapToGlobal(QPointF(p)), st, bt, ty, Qt::NoModifier, ts_); ts_ += 30; return true; };
    if (!send(a, QEvent::MouseMove, Qt::NoButton, Qt::NoButton) || !send(a, QEvent::MouseButtonPress, Qt::LeftButton, Qt::LeftButton)) return true;
    for (int k = 1; k <= 6; k++) if (!send(a + (b - a) * k / 6, QEvent::MouseMove, Qt::LeftButton, Qt::NoButton)) return true;
    send(b, QEvent::MouseButtonRelease, Qt::NoButton, Qt::LeftButton);
    return true;
}

bool Fuzzer::doWheel(const QStringList &f) {
    QWidget *win = findWin(f.value(1), w_); if (!win) return false;
    QWidget *wd = findWidget(win, f.value(2)); if (!wd) return false;
    QPoint wp; if (!point(win, wd, "-", f.value(3).toDouble(), f.value(4).toDouble(), &wp)) return false;
    QPoint lp = win->childAt(wp) ? win->childAt(wp)->mapFrom(win, wp) : wp; QWidget *t = win->childAt(wp) ? win->childAt(wp) : win;
    QWheelEvent e(QPointF(lp), QPointF(win->mapToGlobal(wp)), QPoint(), QPoint(0, f.value(5).toInt() * 120), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, true);
    QApplication::sendEvent(t, &e);
    return true;
}

QWindow *keyWindow(MainWindow *w) {
    QWidget *t = QApplication::activePopupWidget(); if (!t) t = QApplication::activeModalWidget(); if (!t) t = QApplication::activeWindow(); if (!t) t = w;
    return t->window()->windowHandle();
}

bool Fuzzer::doKey(const QString &seq) {
    QKeySequence ks = QKeySequence::fromString(seq, QKeySequence::PortableText); if (ks.isEmpty()) return false;
    QKeyCombination kc = ks[0];
    QWindow *wh = keyWindow(w_); if (!wh) return false;
    QString tx;
    int k = kc.key();
    if (!(kc.keyboardModifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        if (k >= Qt::Key_Space && k <= Qt::Key_AsciiTilde) tx = QChar(k).toLower();
        else if (k == Qt::Key_Return || k == Qt::Key_Enter) tx = "\r"; else if (k == Qt::Key_Escape) tx = QString(QChar(27));
        else if (k == Qt::Key_Tab) tx = "\t"; else if (k == Qt::Key_Backspace) tx = "\b";
    }
    QPointer<QWindow> pw(wh);
    qt_handleKeyEvent(wh, QEvent::KeyPress, k, kc.keyboardModifiers(), tx, false, 1);
    if (pw) qt_handleKeyEvent(pw, QEvent::KeyRelease, k, kc.keyboardModifiers(), tx, false, 1);
    return true;
}

void Fuzzer::doType(const QString &text) {
    for (QChar ch : text) {
        QWindow *wh = keyWindow(w_); if (!wh) return;
        int key = ch == '\n' ? Qt::Key_Return : ch.toUpper().unicode(); QString tx = ch == '\n' ? QString("\r") : QString(ch);
        QPointer<QWindow> pw(wh);
        qt_handleKeyEvent(wh, QEvent::KeyPress, key, Qt::NoModifier, tx, false, 1);
        if (pw) qt_handleKeyEvent(pw, QEvent::KeyRelease, key, Qt::NoModifier, tx, false, 1);
    }
}

bool Fuzzer::doAct(const QString &key) {
    int h = key.lastIndexOf('#'); QString t = dec(key.left(h)); int k = key.mid(h + 1).toInt(), i = 0;
    for (QAction *a : w_->findChildren<QAction *>()) {
        if (plainText(a->text()) != t) continue;
        if (i++ != k) continue;
        if (!a->isEnabled()) return false;
        a->trigger();
        return true;
    }
    return false;
}

bool Fuzzer::doViewEnt(const QStringList &f) {
    int e = f.value(1).toInt();
    if (!loaded || e < 0 || e >= F.nents || !F.ents[e].type || F.ents[e].first_poly < 0 || F.ents[e].first_poly >= F.npolys) return false;
    const Poly *pp = &F.polys[F.ents[e].first_poly]; if (pp->count <= 0) return false;
    V3 q = F.pts[pp->first + pp->count / 2];
    QWidget *vw = w_->view()->widget(); float sx, sy;
    if (ViewInput *in = viewInput(w_->view())) in->setViewport();
    if (!scene_to_screen(vw->width(), vw->height(), q.x, q.y, q.z, &sx, &sy)) return false;
    if (sx < 0 || sy < 0 || sx >= vw->width() || sy >= vw->height()) return false;
    QPoint wp = vw->mapTo(w_, QPoint((int)sx, (int)sy));
    if (topTarget()) return false;
    Qt::MouseButton b = f.value(2) == "R" ? Qt::RightButton : Qt::LeftButton;
    mouse(w_, wp, b, Qt::KeyboardModifiers(f.value(4).toInt()), qBound(1, f.value(3).toInt(), 2));
    return true;
}

bool Fuzzer::doFileDlg(const QStringList &f) {
    auto *fd = qobject_cast<QFileDialog *>(QApplication::activeModalWidget()); if (!fd) return false;
    QString mode = f.value(1), nm = dec(f.value(2));
    if (mode == "reject") { fd->reject(); return true; }
    if (mode == "dir") { if (out_.isEmpty()) { fd->reject(); return true; } fd->setDirectory(out_); fd->selectFile(out_); static_cast<QDialog *>(fd)->accept(); return true; }
    if (mode == "save") {
        if (out_.isEmpty()) { fd->reject(); return true; }
        QString sfx = fd->defaultSuffix();
        if (sfx.isEmpty()) { QString flt = fd->selectedNameFilter(); int s = flt.indexOf("*."); if (s >= 0) { int e = s + 2; while (e < flt.size() && (flt[e].isLetterOrNumber() || flt[e] == '-' || flt[e] == '_')) e++; sfx = flt.mid(s + 2, e - s - 2); } }
        QString p = out_ + "/" + nm + (sfx.isEmpty() ? QString() : "." + sfx);
        fd->setDirectory(out_); fd->selectFile(p); static_cast<QDialog *>(fd)->accept(); return true;
    }
    if (mode == "open" && !parts_.isEmpty()) { QString p = parts_ + "/" + nm; fd->setDirectory(parts_); fd->selectFile(p); static_cast<QDialog *>(fd)->accept(); return true; }
    fd->reject(); return true;
}

bool Fuzzer::run(const QString &line) {
    QString body = line.section('\t', 1); int hc = body.indexOf("\t#"); if (hc >= 0) body = body.left(hc);
    QStringList f = body.split('\t');
    if (f.value(0) == "busy") f.removeFirst();          /* a progress window's step (generated / replayed while it is up) */
    const QString &k = f.value(0);
    if (k == "click") return doClick(f);
    if (k == "drag") return doDrag(f);
    if (k == "wheel") return doWheel(f);
    if (k == "key") return doKey(f.value(1));
    if (k == "type") { doType(dec(f.value(1))); return true; }
    if (k == "act") return !topTarget() && doAct(f.value(1));
    if (k == "viewent") return doViewEnt(f);
    if (k == "filedlg") return doFileDlg(f);
    if (k == "open") { if (topTarget() || parts_.isEmpty()) return false; w_->request(MainWindow::ACT_OPEN_PATH, parts_ + "/" + dec(f.value(1))); return true; }
    if (k == "new") { if (topTarget()) return false; w_->request(MainWindow::ACT_NEW); return true; }
    if (k == "close") { if (!exitOn() || !w_->windowHandle()) return false; w_->windowHandle()->close(); return true; }   /* QPlatformWindow::close ->
                                                                                   handleCloseEvent: Qt refuses it while a modal window blocks the main one */
    if (k == "gal") { if (topTarget()) return false; QString key = dec(f.value(1));
        for (auto &g : w_->fuzzGallery()) if (g.second == key) { g.first->trigger(); return true; }
        return false; }
    if (k == "wait") { QElapsedTimer t; t.start(); int ms = f.value(1).toInt(); waiting_ = true;
        while (t.elapsed() < ms) { QApplication::processEvents(QEventLoop::AllEvents, 10); g_beat = nowMs(); usleep(2000); }
        waiting_ = false; return true; }
    return false;
}

Fuzzer *g_fz;
}

namespace UiFuzz {
/* before the fuzzer starts (the part's open, MainWindow::startup): a message box then (a part whose solid replay fails: "Problem
   regenerating chain", a newer part's refusal) would wait for ever, so it is answered with its default button (else its Escape
   button), the same way in a run and its replay; not a step */
void beforeOpen() {
    if (!qEnvironmentVariableIsSet("MCAMUI_FUZZ") && !qEnvironmentVariableIsSet("MCAMUI_FUZZ_REPLAY")) return;
    QTimer *t = new QTimer(qApp); t->setInterval(200);
    QObject::connect(t, &QTimer::timeout, t, [t] {
        if (g_fz) { t->stop(); t->deleteLater(); return; }
        QMessageBox *mb = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
        if (!mb || !mb->isVisible()) return;
        QAbstractButton *b = mb->defaultButton(); if (!b) b = mb->escapeButton();
        if (!b && !mb->buttons().isEmpty()) b = mb->buttons().first();
        fprintf(stderr, "uifuzz: the start-up message box '%s' answered '%s'\n", mb->text().left(120).toUtf8().constData(), b ? b->text().toUtf8().constData() : "(none: closed)");
        if (b) b->click(); else mb->reject();
    });
    t->start();
}
bool maybeStart(MainWindow *w) {
    if (!qEnvironmentVariableIsSet("MCAMUI_FUZZ") && !qEnvironmentVariableIsSet("MCAMUI_FUZZ_REPLAY")) return false;
    if (g_fz) return true;
    view_anim_ms = 0;                                  /* views jump (as --shot runs) */
    g_fz = new Fuzzer(w);
    return g_fz->start();
}
}
