#include "manualdlg.h"
#include <QButtonGroup>
#include <QFileDialog>
#include <QGroupBox>
#include <QLabel>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QRadioButton>
#include <QSignalBlocker>

ManualDialog::ManualDialog(QWidget *parent) : FloatDlg("Manual Entry", parent) {
    setObjectName("manualentry");
    QWidget *p = body();
    auto R = [this](int x, int y, int w, int h) { return chainDu(this, x, y, w, h); };
    auto grp = [&](const char *t, QRect r) { auto *g = new QGroupBox(t, p); g->setGeometry(r); g->lower(); };
    auto rad = [&](const char *t, QRect r, QButtonGroup *g) { auto *x = new QRadioButton(t, p); x->setGeometry(r); g->addButton(x); return x; };
    auto btn = [&](const char *t, QRect r) { auto *x = new QPushButton(t, p); x->setGeometry(r); return x; };
    auto *g0 = new QButtonGroup(this), *g1 = new QButtonGroup(this), *g2 = new QButtonGroup(this);
    grp("Text source", R(10, 8, 220, 210)); grp("NCI output method", R(10, 226, 220, 50));
    src0_ = rad("Enter text (750 characters maximum)", R(22, 24, 176, 10), g0); src1_ = rad("Use text file", R(22, 120, 188, 10), g0);   /* 2055 / 2056 */
    text_ = new QPlainTextEdit(p); text_->setGeometry(R(20, 40, 200, 71));                                                              /* 25300 */
    sel_ = btn("Select...", R(22, 136, 50, 14)); edit_ = btn("Edit now...", R(78, 136, 50, 14)); copy_ = btn("Edit a copy...", R(134, 136, 50, 14));
    stat_ = new QLabel(p); stat_->setGeometry(R(22, 156, 198, 20)); stat_->setWordWrap(true);                                           /* 2059 */
    save_ = rad("Save in Mastercam file", R(36, 184, 190, 10), g1); only_ = rad("Read only when posting", R(36, 200, 184, 10), g1);    /* 2057 / 2058 */
    com_ = rad("As Comment", R(15, 240, 210, 10), g2); code_ = rad("As Code", R(15, 256, 210, 10), g2);                                 /* 2071 / 2072 */
    /* the Data stream combo (595): hidden unless the machine has several streams (FUN_180199f10 l.284240-284290) - ours: a single stream */
    auto *ok = btn("OK", R(118, 310, 36, 18)), *cancel = btn("Cancel", R(157, 310, 36, 18)), *help = btn("Help", R(196, 310, 36, 18));
    help->setEnabled(false); ok->setObjectName("ok"); cancel->setObjectName("cancel");
    const char *np = "edit_filename (Mastercam's text editor): not ported";
    edit_->setEnabled(false); copy_->setEnabled(false); edit_->setToolTip(np); copy_->setToolTip(np);
    setBodySize(R(0, 0, 240, 335).size());
    setClosable(true);
    connect(this, &FloatDlg::closeClicked, this, [this] { run([] { manual_cancel(); }); });
    connect(cancel, &QPushButton::clicked, this, [this] { run([] { manual_cancel(); }); });
    connect(ok, &QPushButton::clicked, this, [this] { run([] { manual_ok(); }); });
    auto set = [this](QRadioButton *b, int *v, int to) { connect(b, &QRadioButton::toggled, this, [this, v, to](bool on) { if (filling_ || !on) return; *v = to; refresh(); }); };
    set(src0_, &manual_d.src, 0); set(src1_, &manual_d.src, 1); set(save_, &manual_d.only, 0); set(only_, &manual_d.only, 1);
    set(com_, &manual_d.code, 0); set(code_, &manual_d.code, 1);
    connect(text_, &QPlainTextEdit::textChanged, this, [this] {
        if (filling_) return;
        if (!manual_set_text(text_->toPlainText().toUtf8().constData())) {   /* EM_LIMITTEXT: no more characters */
            QSignalBlocker b(text_); text_->setPlainText(QString::fromUtf8(manual_d.text)); text_->moveCursor(QTextCursor::End); }
    });
    connect(sel_, &QPushButton::clicked, this, [this] {
        QString f = QFileDialog::getOpenFileName(this, "Select", QString::fromUtf8(manual_d.file), "Text files (*.txt);;All Files (*)");
        if (!f.isEmpty()) run([f] { manual_set_file(f.toUtf8().constData()); });
    });
}
void ManualDialog::run(const std::function<void()> &fn) { if (withGL) withGL(fn); else fn(); emit changed(); }
void ManualDialog::refresh() {
    if (!show_manual) return;
    filling_ = true;
    (manual_d.src ? src1_ : src0_)->setChecked(true); (manual_d.only ? only_ : save_)->setChecked(true); (manual_d.code ? code_ : com_)->setChecked(true);
    QString t = QString::fromUtf8(manual_d.text); if (text_->toPlainText() != t) text_->setPlainText(t);
    char s[500]; manual_status(s, sizeof s); stat_->setText(QString::fromUtf8(s));
    text_->setEnabled(!manual_d.src);                   /* FUN_180199920 */
    sel_->setEnabled(manual_d.src); stat_->setEnabled(manual_d.src); save_->setEnabled(manual_d.src); only_->setEnabled(manual_d.src);
    filling_ = false;
}
