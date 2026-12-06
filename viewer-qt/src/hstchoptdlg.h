// hstchoptdlg.h - the 2D High Speed "Chain Options" dialog (mcmillres dialog 25671, CHST2DChnOptionsDlg) of a new Dynamic Mill /
// Area Mill / Dynamic Contour op: core_ui cui_hstchopt.c (the state, OK / Cancel) and cui_opdlg.c pf_ctls / pf_set (its controls:
// the Chain geometry panel 657 + OK / Cancel / Help / 3355). Modeless while core_ui's hco_idle(); hidden while one of its Select
// buttons chains (FUN_1802ce5a0: the parent hidden, ShowWindow(.., 6)).
#pragma once
#include "chaindlg.h"
#include <functional>

class HstChainOptDlg : public FloatDlg {
    Q_OBJECT
public:
    explicit HstChainOptDlg(QWidget *parent);
    void refresh();                                       // the controls again from pf_ctls
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();                                       // a control acted: the main window syncs (Chaining dialog, op dialog)
private:
    void act(int id, double v);
    QWidget *box_ = nullptr;
};

// the main window's per-frame sync: shown while hco_idle(), hidden otherwise (nothing while a script runs)
void syncHstChainOpt(QWidget *parent, const std::function<void(const std::function<void()> &)> &withGL, const std::function<void()> &after);
