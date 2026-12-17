/* posttooldlg - mcproberes dialog 102 "Probing Post Tool" at its template's positions; mcprobe.dll CPostDlg (dump mcprobe_all.c
 * l.19400-20505) and CPostLogResultsCtrl (@18001e970...: the tabs "Log Output" / "Errors List", the list's column "Description"). The work
 * is viewer/mp/probe_posttool.c. Behaviour: OnInitDialog fills the two file names (RunProbePostProcessDlg's RenMF), FUN_18001d680 Process
 * reads them from the edits, shows the log and - no error, no warning - greys Process / Strip NC and names Exit "Done" (string 203), else
 * shows the Errors List. Browse for the .RenMF remembers it; typing does not.
 * Greyed here: "Run Macro File Wizard" (Renishaw's own COM wizard, CoCreateInstance in FUN_18001d680). */
#include "posttooldlg.h"
#include "chaindlg.h"
#include <QApplication>
#include <QDialog>
#include <QFileInfo>
#include <QFileDialog>
#include <QCheckBox>
#include <QLabel>
#include <QLineEdit>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QTabWidget>
#include <QTreeWidget>
#include <cstdio>
#include <cstdlib>
#include <cstring>
extern "C" {
#include "mp/probe_posttool.h"
}
extern bool g_qt_scripting;

namespace {
class PostToolDialog : public QDialog {
public:
    QLineEdit *renmf, *nc; QPushButton *strip, *process, *exit_; QPlainTextEdit *log; QTreeWidget *errs; QTabWidget *tabs;
    PostToolDialog(QWidget *parent, const char *ncf, int metric) : QDialog(parent) {
        setObjectName("posttool"); setWindowTitle("Probing Post Tool");
        auto at = [this](QWidget *w, int x, int y, int cx, int cy) { w->setGeometry(chainDu(this, x, y, cx, cy)); return w; };
        setFixedSize(chainDu(this, 0, 0, 320, 300).size());
        at(new QLabel("Renishaw Machine File (.RenMF)", this), 40, 6, 150, 10);
        renmf = new QLineEdit(this); at(renmf, 40, 17, 252, 13);
        auto *b1 = new QPushButton("...", this); at(b1, 296, 17, 17, 13);
        at(new QLabel("NC File", this), 40, 41, 100, 10);
        nc = new QLineEdit(QString::fromUtf8(ncf), this); at(nc, 40, 52, 252, 13);
        auto *b2 = new QPushButton("...", this); at(b2, 296, 52, 17, 13);
        auto *wz = new QCheckBox("Run Macro File Wizard", this); at(wz, 18, 75, 200, 10); wz->setEnabled(false);
        tabs = new QTabWidget(this); at(tabs, 7, 94, 306, 183);
        log = new QPlainTextEdit; log->setReadOnly(true); log->setLineWrapMode(QPlainTextEdit::NoWrap); log->setTabStopDistance(16);
        tabs->addTab(log, "Log Output");
        errs = new QTreeWidget; errs->setHeaderLabels({ "Description" }); errs->setRootIsDecorated(false); tabs->addTab(errs, "Errors List");
        strip = new QPushButton("Strip NC", this); at(strip, 155, 279, 50, 14); strip->setToolTip("Remove Probe Comments from NC Code");
        process = new QPushButton("Process", this); at(process, 209, 279, 50, 14); process->setToolTip("Post process probe comments into probe NC commands");
        exit_ = new QPushButton("Exit", this); at(exit_, 263, 279, 50, 14);
        for (QPushButton *b : { b1, b2, strip, process, exit_ }) b->setAutoDefault(false);
        char t[1200]; ppt_renmf_initial(metric, t, sizeof t); renmf->setText(QString::fromUtf8(t));
        connect(exit_, &QPushButton::clicked, this, &QDialog::accept);
        connect(strip, &QPushButton::clicked, this, [this] { run(true); });
        connect(process, &QPushButton::clicked, this, [this] { run(false); });
        /* filters: mcproberes 150 / 151 */
        connect(b1, &QPushButton::clicked, this, [this] {
            QString f = QFileDialog::getOpenFileName(this, QString(), renmf->text(), "Renishaw Machine Files (*.RenMF)");
            if (!f.isEmpty()) { renmf->setText(f); ppt_renmf_remember(f.toUtf8().constData()); } });
        connect(b2, &QPushButton::clicked, this, [this] {
            QString f = QFileDialog::getOpenFileName(this, QString(), nc->text(), "All NC Files (*.*);;Heidenhain NC Files (*.h);;Okuma NC Files (*.min)");
            if (!f.isEmpty()) nc->setText(f); });
    }
    void run(bool st) {
        QByteArray n = nc->text().toUtf8(), m = renmf->text().toUtf8(); PptLog l = { nullptr, 0 }; char cat[1200]; ppt_catalogue(cat, sizeof cat);
        if (st) ppt_strip_nc(n.constData(), m.constData(), &l); else ppt_process(n.constData(), m.constData(), cat, &l);
        char *t = ppt_log_text(&l); log->setPlainText(QString::fromUtf8(t)); free(t);
        errs->clear();
        for (int ty = 1; ty <= 2; ty++) for (int i = 0; i < l.n; i++) if (l.it[i].type == ty) (new QTreeWidgetItem(errs, { QString::fromUtf8(l.it[i].text) }))->setToolTip(0, QString::fromUtf8(l.it[i].text));
        bool clean = !ppt_log_count(&l, 1) && !ppt_log_count(&l, 2);
        ppt_log_reset(&l);
        if (clean) { strip->setEnabled(false); process->setEnabled(false); exit_->setText("Done"); }
        tabs->setCurrentIndex(clean ? 0 : 1);
    }
};
}

void posttool_run(const char *nc, int metric) {
    PostToolDialog d(QApplication::activeWindow(), nc, metric);
    if (!g_qt_scripting) { d.exec(); return; }
    /* a script: the buttons through their widgets, then the dialog as text (MCAMUI_POSTTOOL_SHOT = a PNG of it) */
    char a[1200]; snprintf(a, sizeof a, "%s", cui_script_posttool[0] ? cui_script_posttool : "exit");
    char *c = strchr(a, ','); if (c) { *c = 0; d.renmf->setText(QString::fromUtf8(c + 1)); }
    d.show();
    if (!strcmp(a, "strip")) d.strip->click(); else if (!strcmp(a, "process")) d.process->click();
    printf("    posttool %s: nc %s renmf %s\n    buttons: strip %d process %d exit \"%s\" tab %d errors %d\n", a, QFileInfo(d.nc->text()).fileName().toUtf8().constData(),
           QFileInfo(d.renmf->text()).fileName().toUtf8().constData(), d.strip->isEnabled(), d.process->isEnabled(), d.exit_->text().toUtf8().constData(), d.tabs->currentIndex(), (int)d.errs->topLevelItemCount());
    for (const QString &s : d.log->toPlainText().split('\n')) if (!s.isEmpty()) printf("    | %s\n", s.toUtf8().constData());
    if (const char *p = getenv("MCAMUI_POSTTOOL_SHOT")) d.grab().save(p);
    d.exit_->click();
}
