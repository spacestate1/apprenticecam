#include "acbar.h"
#include <QHBoxLayout>
#include <QLineEdit>
#include <QToolButton>
#include <QMenu>
#include <QStyle>
#include <QKeyEvent>
#include <QApplication>
#include <cstdio>
#include "core_ui/core_ui.h"

/* the texts: the lock buttons' labels opmanres 3550 "&X" / 3551 "&Y" / 3552 "&Z" (FUN_1800f2fe0; the '&' is a BCGP button mnemonic, not
   a window accelerator: dropped here), their tooltips 1581 "X\nX coordinate" / 1582 / 1583, Fast Point 1584 "Fast Point\nFast Point",
   Settings 1585 "Config\nConfig", Help 57666 "Opens Help\nHelp Topics" (MFC: the status text before '\n', the tooltip after it). The
   buttons' images (mastercam.dll PNG 0x6414..0x6419 locks, 0x1920 / 0x1921 Fast Point, 0x191e / 0x191f Settings, 0x1915 / 0x1916 Help, the
   drop-down's 0x16e2.. per item) are not in the icon pack: the buttons show their tooltip's text instead (ours). The fields are
   CACRealCombo (BCGP combo buttons with a CACReal = MCReal edit): the drop list's contents are NOT DECODED - a plain edit here. The
   fields' colours LockedFieldBackgroundColor (sticky) / CalculatorFieldBackgroundColor (FUN_1800f3530, Wd_colors values NOT DECODED):
   not shown. */
static const char *const LK_TIP[3] = { "X coordinate", "Y coordinate", "Z coordinate" };
static const char *const LK_TXT[3] = { "X", "Y", "Z" };

AcBar::AcBar(QWidget *parent, std::function<void(std::function<void()>)> run) : QWidget(parent), run_(std::move(run)) {
    setObjectName("AutoCursor");                       /* the bar's title, opmanres 3340 */
    auto *h = new QHBoxLayout(this); h->setContentsMargins(0, 0, 0, 0); h->setSpacing(1);
    for (int i = 0; i < 3; i++) {
        auto *b = new QToolButton(this); b->setText(LK_TXT[i]); b->setToolTip(LK_TIP[i]); b->setStatusTip(LK_TXT[i]); b->setCheckable(true); b->setAutoRaise(true);
        b->setFocusPolicy(Qt::NoFocus);
        connect(b, &QToolButton::clicked, this, [this, i] { command(0xa038 + 2 * i); });
        auto *e = new QLineEdit(this); e->setObjectName(QString("acbar_%1").arg(LK_TXT[i])); e->setFixedWidth(76); e->setToolTip(LK_TIP[i]);
        e->installEventFilter(this);
        h->addWidget(b); h->addWidget(e); lk_[i] = b; ed_[i] = e;
    }
    fp_ = new QToolButton(this); fp_->setText("Fast Point"); fp_->setToolTip("Fast Point"); fp_->setAutoRaise(true); fp_->setFocusPolicy(Qt::NoFocus);
    connect(fp_, &QToolButton::clicked, this, [this] { command(0xa03e); });
    cfg_ = new QToolButton(this); cfg_->setText("Config"); cfg_->setToolTip("Config"); cfg_->setAutoRaise(true); cfg_->setFocusPolicy(Qt::NoFocus);
    connect(cfg_, &QToolButton::clicked, this, [this] { command(0xa03f); });
    /* 0xa040 CACMenuButton (FUN_1800eeee0): 13 items, the button shows the current item (FUN_1800f2ea0: its image); a click on the
       button's own part is command 0xa040 = nothing (ExecuteAutoCursorCommand) - the menu opens */
    ov_ = new QToolButton(this); ov_->setAutoRaise(true); ov_->setFocusPolicy(Qt::NoFocus); ov_->setPopupMode(QToolButton::InstantPopup);
    ovMenu_ = new QMenu(ov_);
    for (int k = 0; k < 13; k++) { QAction *a = ovMenu_->addAction(QString::fromUtf8(acb_ov_label(k))); connect(a, &QAction::triggered, this, [this, k] { command(acb_ov_cmd(k)); }); }
    ov_->setMenu(ovMenu_);
    help_ = new QToolButton(this); help_->setIcon(style()->standardIcon(QStyle::SP_TitleBarContextHelpButton));   /* Qt's own help glyph (no Mastercam image) */
    help_->setText("Help Topics"); help_->setToolButtonStyle(Qt::ToolButtonIconOnly); help_->setToolTip("Help Topics"); help_->setAutoRaise(true); help_->setFocusPolicy(Qt::NoFocus);
    help_->setEnabled(false);                          /* get_dialog_help(0, 0x632): the help system NOT PORTED */
    h->addWidget(fp_); h->addWidget(cfg_); h->addWidget(ov_); h->addWidget(help_);
    h->setContentsMargins(3, 2, 3, 2);
    setAutoFillBackground(true);                       /* a floating bar's own background over the graphics */
    if (parent) parent->installEventFilter(this);      /* kept at the top-right corner on resize */
    sync();
}

void AcBar::command(int cmd) {
    int r = 0;
    run_([cmd, &r] { r = acb_command(cmd); });
    if (r == 2) emit fastPoint();
    else if (r == 3) emit settings();
    sync();
}

/* check_AC_active's show / hide (0x1800f4b30) is that of a floating bar (IsFloating: +0x1410 = active, ShowControlBar); a docked bar is
   always shown, its commands enabled by FUN_1800f4370. Where the bar sits by default is the saved BCGP layout (NOT DECODED): ours, floating
   at the graphics window's top-right corner, shown while a point is asked for (the floating rule) */
void AcBar::sync() {
    acb_poll();
    bool on = acb_active() != 0;
    if (on) { adjustSize(); place(); }
    if (isVisible() != on && parentWidget()) { setVisible(on); if (on) raise(); }
    for (int i = 0; i < 3; i++) {
        lk_[i]->setChecked(acb_lock[i] != 0); lk_[i]->setEnabled(acb_enabled(0xa038 + 2 * i));
        ed_[i]->setEnabled(acb_enabled(0xa039 + 2 * i));
        if (!ed_[i]->hasFocus()) { char b[64]; acb_text(i, b, sizeof b); if (ed_[i]->text() != b) ed_[i]->setText(b); ed_[i]->setModified(false); }
    }
    fp_->setEnabled(acb_enabled(0xa03e)); cfg_->setEnabled(acb_enabled(0xa03f)); ov_->setEnabled(acb_enabled(0xa040));
    QString t = QString::fromUtf8(acb_ov_label(acb_ov_index)); t.remove('&'); ov_->setText(t); ov_->setToolTip(t);
    for (QToolButton *b : { fp_, cfg_, ov_, help_ }) b->setMinimumWidth(b->sizeHint().width());   /* the texts are not elided */
    upd_ = acb_upd;
}

void AcBar::focusField(int i) {
    if (i < 0 || i > 2 || !ed_[i]->isEnabled() || !isVisible()) return;
    ed_[i]->setFocus(Qt::ShortcutFocusReason); ed_[i]->selectAll();
}

/* the field's text committed (FUN_1800f1520 -> FUN_1800f61b0) */
void AcBar::commitField(int i) {
    QByteArray t = ed_[i]->text().toUtf8(); char box[300] = "";
    int ok = 0; run_([&] { ok = acb_commit(i, t.constData(), box, sizeof box); });
    if (!ok && box[0]) cui_message("Mastercam", "%s", box);   /* ClueWnd::DisplayClue at the field (ours: the message) */
    ed_[i]->setModified(false);
    char b[64]; acb_text(i, b, sizeof b); ed_[i]->setText(b);
}

/* Tab / Enter / Esc in a field: CACReal::PreTranslateMessage (FUN_1800f1130: Tab / Enter lock the field, FUN_1800f2c50 -> FUN_1800f2c10(.., 1))
   then the bar's PreTranslateMessage (FUN_1800f1180). The text is committed when the edit loses the focus (FUN_1800f1520); here at once,
   before the bar moves the focus or takes the point */
void AcBar::fieldKey(int i, int key) {
    if (key == Qt::Key_Escape) { if (ed_[i]->isModified()) commitField(i); emit focusView(); sync(); return; }   /* Esc: the focus to the view */
    run_([i] { acb_lock_set(i, 1); });
    commitField(i);
    int next = -1; bool view = false;
    if (key == Qt::Key_Tab) {
        if (acb_all_locked()) view = true;             /* FUN_1800f7280 */
        else next = (i + 1) % 3;                       /* X -> Y (FUN_1800f3110), Y -> Z (FUN_1800f31e0), Z -> X (FUN_1800f3040) */
    } else {                                           /* Enter */
        if (i == 0) { if (!acb_lock[1]) next = 1; else if (!acb_lock[2]) next = 2; else view = true; }
        else if (i == 1) { if (!acb_lock[2]) next = 2; else { if (!acb_lock[0]) run_([] { acb_lock_set(0, 1); }); view = true; } }
        else { run_([] { if (!acb_lock[0]) acb_lock_set(0, 1); if (!acb_lock[1]) acb_lock_set(1, 1); }); view = true; }
    }
    if (next >= 0) { focusField(next); sync(); return; }
    if (view) emit focusView();
    if (acb_all_locked()) run_([] { acb_take(); });    /* FUN_1800f7280: the click at the locked point */
    sync();
}

void AcBar::place() {                                  /* ours: the graphics window's top-right corner, 4 px in */
    if (QWidget *p = parentWidget()) move(qMax(0, p->width() - width() - 4), 4);
}
bool AcBar::eventFilter(QObject *o, QEvent *e) {
    if (o == parentWidget() && e->type() == QEvent::Resize) place();
    for (int i = 0; i < 3; i++) {
        if (o != ed_[i]) continue;
        if (e->type() == QEvent::KeyPress) {
            auto *k = static_cast<QKeyEvent *>(e); int q = k->key();
            if (q == Qt::Key_Tab || q == Qt::Key_Return || q == Qt::Key_Enter || q == Qt::Key_Escape) { fieldKey(i, q == Qt::Key_Enter ? Qt::Key_Return : q); return true; }
        }
        if (e->type() == QEvent::FocusOut && ed_[i]->isModified()) commitField(i);   /* the kill-focus commit (only a changed text, ours) */
    }
    return QWidget::eventFilter(o, e);
}

bool AcBar::testClick(const QString &w) {
    QToolButton *b = w == "x" ? lk_[0] : w == "y" ? lk_[1] : w == "z" ? lk_[2] : w == "fp" ? fp_ : w == "cfg" ? cfg_ : w == "help" ? help_ : nullptr;
    if (w.startsWith("ov:")) {
        int k = w.mid(3).toInt(); if (k < 0 || k >= 13 || !ov_->isVisibleTo(this) || !ov_->isEnabled() || !isVisible()) return false;
        ovMenu_->actions()[k]->trigger(); return true;
    }
    if (w.startsWith("field:")) { int i = w.mid(6).toInt(); if (i < 0 || i > 2 || !isVisible()) return false; focusField(i); return true; }
    if (!b || !isVisible() || !b->isEnabled()) return false;
    b->click(); return true;
}

void AcBar::dump() const {
    printf("    acbar %s", isVisible() ? "shown" : "hidden");
    for (int i = 0; i < 3; i++)
        printf(" %s \"%s\" lock %d sticky %d en %d", LK_TXT[i], ed_[i]->text().toUtf8().constData(), acb_lock[i], acb_sticky[i], ed_[i]->isEnabled() ? 1 : 0);
    QWidget *fw = QApplication::focusWidget(); int f = -1; for (int i = 0; i < 3; i++) if (fw == ed_[i]) f = i;
    printf(" | ov 0x%x item \"%s\" en %d | last %.4f,%.4f,%.4f | focus %s\n", acb_ov, ov_->text().toUtf8().constData(), ov_->isEnabled() ? 1 : 0,
           acb_last[0], acb_last[1], acb_last[2], f >= 0 ? LK_TXT[f] : "-");
}
