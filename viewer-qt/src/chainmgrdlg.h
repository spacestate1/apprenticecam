// chainmgrdlg.h - the Chain Manager (mccoreres dialog 2665, mccore CChainMgr; formats/chain_manager.md): core_ui cui_chainmgr.c holds the
// state and the actions, this draws the template (Sync Mode static / combo, the tree 25475, the five bitmap buttons, OK, Help) and the
// context menu (FUN_1802042f0 / FUN_180206020). Modeless while core_ui's cm_idle(); hidden while Add chain / Rechain all chain or Select
// from graphics runs (FUN_18020f190: ShowWindow(SW_HIDE)).
#pragma once
#include "chaindlg.h"
#include <functional>
#include <QByteArray>

class QTreeWidget;
class ChainMgrDlg : public FloatDlg {
    Q_OBJECT
public:
    explicit ChainMgrDlg(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void run(const std::function<void()> &fn);
    void menuAt(const QPoint &global);
    QTreeWidget *tree_ = nullptr;
    bool filling_ = false;
    QByteArray sig_;
};

void syncChainMgr(QWidget *parent, const std::function<void(const std::function<void()> &)> &withGL, const std::function<void()> &after);

/* the Chain Manager's Start point mover (move_chain_start's CChainStPt, mccoreres template 1072 "Chaining", 143 x 145 du; core_ui
   cui_chainmgr.c "the start point mover"): the Start / End groups with Move backward / forward, Move dynamic, OK, Help. Shown while
   core_ui's cm_sp_on(); disabled while Move dynamic runs (FUN_180214240: AfxSuspendWindow). */
class ChainStPtDlg : public FloatDlg {
    Q_OBJECT
public:
    explicit ChainStPtDlg(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void run(const std::function<void()> &fn);
    class QPushButton *end_[2] = {};
};
void syncChainStPt(QWidget *parent, const std::function<void(const std::function<void()> &)> &withGL, const std::function<void()> &after);

/* the 2D HST "Preview Chains Colors" dialog (mcmillres 25672, CHST2DChnColorsDlg; core_ui cui_hstprvw.c): 145 x 117 du, four statics,
   four colour buttons (a swatch; a click drops the UIColorPickerBar down: 16 colours + "More..." = the Colors dialog), OK / Cancel / Help.
   Shown while core_ui's hcd_open. */
class QPushButton;
class HstColorsDlg : public FloatDlg {
    Q_OBJECT
public:
    explicit HstColorsDlg(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void run(const std::function<void()> &fn);
    QPushButton *pick_[4] = {};
    class HcdPopup *pop_ = nullptr;
};
void syncHstColors(QWidget *parent, const std::function<void(const std::function<void()> &)> &withGL, const std::function<void()> &after);
