// xformopdlg - Toolpaths > Transform (mcmill run_xform_sheet @18024d760: mcmillres 606 "Type and Methods" + the type's page 608 / 612); every control is
// core_ui cui_xformop.c's (XF_TPL + its bindings). formats/transform_toolpath.md 10.
#pragma once
#include "chaindlg.h"
#include <functional>
#include <QVector>
class QListWidget;
class QTabBar;

struct OpSheet {          /* a sheet of two pages: its core_ui functions */
    const char *title, *name, *tab0; const LmTpl *tpl; int *show, *page; int (*cur)(void); int tpl0; const char *(*tab1)(void);
    int (*enabled)(const LmTpl *); int (*checked)(const LmTpl *); void (*text)(const LmTpl *, char *, size_t); const char *(*label)(const LmTpl *);
    int (*set)(unsigned, const char *); int (*ok)(void); void (*cancel)(void); const char *note;
    int (*shown)(const LmTpl *) = nullptr; const char *(*bitmap)(const LmTpl *) = nullptr;   /* ShowWindow rules / a bitmap button's icon pack name (null: none) */
};
extern const OpSheet XFOP_SHEET, SMOP_SHEET;
class XformOpDialog : public FloatDlg {
    Q_OBJECT
public:
    XformOpDialog(const OpSheet &s, QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    const OpSheet &s_;
    void push(unsigned id);
    struct Ctl { const LmTpl *c; QWidget *w; };
    void build(int tpl);
    void run(const std::function<void()> &fn);
    QVector<Ctl> ctls_; QWidget *page_ = nullptr; QTabBar *tabs_ = nullptr; QListWidget *list_ = nullptr; bool filling_ = false; int built_ = 0;
};
