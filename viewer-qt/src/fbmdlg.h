// fbmdlg - the FBM Drill sheet (mcmill CFBM_DrillDlg FUN_1800c7900: the pages FUN_1800c9500 makes, at their mcmillres template positions); every
// control is core_ui cui_fbmdlg.c's (FB_TPL + its bindings, enable rules, OK / Detect). The page tree's layout is NOT FOUND (formats/fbm_probe_stock_plan.md
// 1.13): the pages are listed flat in FUN_1800c9500's order. formats/fbm_probe_stock_plan.md 1.15.
#pragma once
#include "chaindlg.h"
#include <functional>
#include <QVector>
class QListWidget;

class FbmDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit FbmDialog(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    struct Ctl { const LmTpl *c; QWidget *w; };
    void build(int tpl);
    void run(const std::function<void()> &fn);
    QVector<Ctl> ctls_; QWidget *frame_ = nullptr, *page_ = nullptr; QListWidget *pages_ = nullptr, *list_ = nullptr; class QLabel *note_ = nullptr;
    bool filling_ = false; int built_ = 0;
};
