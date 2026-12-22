// chaindlg - the chaining dialogs, laid out from their decoded templates (dialog units -> px with the dialog's font, as
// acsettings.cpp does for dialog 779) and bound to core_ui's chaining model (viewer/core_ui/cui_chain.c):
//   ChainDialog      mccoreres 6464 / 1058 "Chaining" (CChainDlg, UIVertDialog with the expand / contract title icon)
//   DrillDialog      mcmillres 2300 "Drill Point Selection" (CDrillPtSelection, tp_pt_mgr)
//   ChainOptsDialog  mccoreres 405 "Chaining Options" (CChainOptions)
// viewer/mcamui.c + chaindlg_ui.inc draw the same dialogs with nuklear.
#pragma once
#include <QWidget>
#include <QDialog>
#include <QVector>
#include <QPair>
#include <QHash>
#include <functional>
extern "C" {
#include "scene.h"
}
#include "core_ui/core_ui.h"

class QLabel; class QToolButton; class QCheckBox; class QRadioButton; class QComboBox; class QLineEdit; class QAbstractButton;

void place_mc_dialog(QWidget *d);   // mainwindow.cpp MainWindow::placeMc (UI-1b), for the dialogs placed outside MainWindow

// a tool window with a drawn title strip (the nuklear windows' title; the Chaining dialog's UIVertDialog icon sits in it)
class FloatDlg : public QWidget {
    Q_OBJECT
public:
    FloatDlg(const QString &title, QWidget *parent);
    QWidget *body() { return body_; }
    void setTitleIcon(const QString &icon, const QString &tip);   // empty = none
    void setBodySize(QSize s);
    int titleH() const;
    void setClosable(bool on) { closable_ = on; update(); }   // no close box (NK_WINDOW_CLOSABLE off: the op dialog)
    void setTitle(const QString &t) { title_ = t; setWindowTitle(t); update(); }
signals:
    void closeClicked();                                // the title's close box (NK_WINDOW_CLOSABLE)
    void iconClicked();
protected:
    void paintEvent(QPaintEvent *) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *) override;
    bool event(QEvent *e) override;
private:
    QRect iconRect() const; QRect closeRect() const;
    QString title_, icon_, iconTip_;
    QWidget *body_ = nullptr;
    QPoint dragOff_; bool dragging_ = false; bool closable_ = true;
};

// one control of the Chaining template (bitmap / text button, radio, combo, check box, group box)
class ChainDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit ChainDialog(QWidget *parent);
    void rebuild();                                     // from the template now (expanded 1058 / collapsed 6464)
    void refresh();                                     // pressed / enabled states, the combo, radios, Wait
    bool expanded() const { return exp_; }
    bool testClick(int id);                             // tests: a control by id through its widget
    void dump() const;
signals:
    void act(int id);                                   // a control: core_ui chain_act(id)
private:
    struct Ctl { const ChCtl *c; QWidget *w; };
    QVector<Ctl> ctls_;
    bool exp_ = false; bool built_ = false; const ChCtl *tmpl_ = nullptr;
};

// mcgeomsldres 134 "Pick Reference Face" (SRefFaceDlg; core_ui SREF_134): Other face / OK / Help
class RefFaceDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit RefFaceDialog(QWidget *parent);
    bool testClick(int id);
signals:
    void act(int id);                                   // 273 Other face, 1 OK
private:
    QVector<QPair<int, QAbstractButton *>> b_;
};

class DrillDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit DrillDialog(QWidget *parent);
    void refresh();
    void rebuild();                                     // from the template now (collapsed 277 / expanded 2300)
signals:
    void changed();
    void ok();
private:
    QAbstractButton *un_ = nullptr, *unall_ = nullptr, *ok_ = nullptr, *sort_ = nullptr, *mask_ = nullptr, *last_ = nullptr, *ents_ = nullptr, *win_ = nullptr;
    QAbstractButton *auto_ = nullptr, *subs_ = nullptr, *edit_ = nullptr;   // 2955 Automatic, 332 Subprograms..., 25157 Edit... (TMUI-5)
    QLineEdit *dia_ = nullptr, *tol_ = nullptr;          // Mask on Arc's Diameter / Tolerance
    bool exp_ = false;
};

// Drill change at point: mcmillres 2299 (CDrillChangeAtPt, FUN_18007b4e0); core_ui dcp_* (cui_drillchg.c). Modal while dcp.up
class DrillChgDialog : public QDialog {
    Q_OBJECT
public:
    explicit DrillChgDialog(QWidget *parent);
    void refresh();
private:
    QHash<int, QWidget *> w_;            // control id -> widget
    bool filling_ = false;
};

// Select drill operations: mcmillres 320 (CSelOpDlg, oplist_dialog @1801a96b0); core_ui dsub_* (cui_drillchg.c). Modal while dsub.up
class SelOpDialog : public QDialog {
    Q_OBJECT
public:
    explicit SelOpDialog(QWidget *parent);
    void refresh();
private:
    class QListWidget *list_ = nullptr; QRadioButton *abs_ = nullptr, *inc_ = nullptr;
    bool filling_ = false;
};

// Point Toolpath: opmanres 25612 (mastercam.dll DisplayPointToolpathDialog @180418f00); core_ui point_* (cui_chain.c, formats/ops_2d_misc.md 2)
class PointDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit PointDialog(QWidget *parent);
    void refresh();
signals:
    void changed();
    void ok();
private:
    QAbstractButton *rap_, *feed_, *back_, *ok_;
};

// Sorting: mcmill point_sort_dialog (CPtSortTab sheet, caption mcmillres 2275): the pages 2D sort 258, Rotary sort 348, Cross sort 393.
// core_ui drill_sort_open / drill_sort_page / drill_sort_btn / drill_sort_ok (cui_chain.c, formats/drill_sort.md)
class DrillSortDialog : public QDialog {
    Q_OBJECT
public:
    explicit DrillSortDialog(QWidget *parent);
    void refresh();
    void dump() const;
private:
    void take();
    bool filling_ = false;
    QVector<QAbstractButton *> btn_, tab_;
    QVector<QWidget *> page_;
    QAbstractButton *path_[3], *dup_[3], *ang_[3], *axis_[3];
    QComboBox *depth_;
    QLineEdit *deg_;
};

// Chain Feature Options: mccoreres dialog 9436 (ChainFeatureDlg, mccore FUN_1801f6590 ..; core_ui cui_chainfeat.c)
class ChainFeatDialog : public QDialog {
    Q_OBJECT
public:
    explicit ChainFeatDialog(QWidget *parent);
    void dump() const;
    bool testSet(const QString &key, const QString &v);   // tests: a control by its id through its widget
    void picked(int ok, const ChainFeatOpts *p);           // the entity pick's result (cf_pick_start)
    static ChainFeatDialog *current;
signals:
    void pickRequested();                                   // the dialog suspended for the graphics pick
private:
    void fromCtl();                                         // DDX load + FUN_1801f6f40's combo rule
    void toCtl();                                           // DDX store + FUN_1801f79c0
    void apply();                                           // Apply / OK: FUN_1801f6e00
    void startPick(int what);
    ChainFeatOpts o_;
    QRadioButton *ident_ = nullptr, *shape_ = nullptr;
    QCheckBox *perim_ = nullptr, *scaled_ = nullptr, *mirror_ = nullptr, *attr_ = nullptr, *col_ = nullptr, *lev_ = nullptr, *sty_ = nullptr, *wid_ = nullptr, *view_ = nullptr;
    QComboBox *perimCmb_ = nullptr, *styCmb_ = nullptr, *widCmb_ = nullptr;
    QPushButton *colSel_ = nullptr, *colSw_ = nullptr, *colEnt_ = nullptr, *levSel_ = nullptr, *levEnt_ = nullptr, *styEnt_ = nullptr, *widEnt_ = nullptr;
    QLineEdit *levEd_ = nullptr;
    bool filling_ = false;
};

class ChainMaskDialog;
class ChainOptsDialog : public QDialog {
    Q_OBJECT
public:
    explicit ChainOptsDialog(QWidget *parent);
    void dump() const;
    bool testSet(const QString &key, const QString &v);     // tests: codlgset:ID=V
    ChainMaskDialog *maskDialog() const { return mask_; }
    void maskDone(bool ok);                                 // the mask dialog closed (OK: its result is in o_)
protected:
    void accept() override;
    void reject() override;
private:
    void openMask(int kind);                                // 596 / 25114 / 25261 (FUN_1801f9390 / FUN_1801f9290 / FUN_1801f9540)
    void enables();                                         // FUN_1801f9940
    ChainOpts o_;
    ChainMaskDialog *mask_ = nullptr;
    QPushButton *entB_ = nullptr, *colB_ = nullptr, *levB_ = nullptr;
    QCheckBox *entC_ = nullptr, *colC_ = nullptr, *levC_ = nullptr;
    QVector<QPair<QCheckBox *, int *>> checks_;
    QRadioButton *cw_ = nullptr, *ccw_ = nullptr, *oneway_ = nullptr, *zig_ = nullptr;
    QComboBox *sort_ = nullptr, *sync_ = nullptr;
    QLineEdit *ang_ = nullptr, *tol_ = nullptr, *ptol_ = nullptr;
};

// mccoreres 6466 "Entity Mask" (CEntMaskDlg) / 1066 "Color Mask" (CSelMaskColorDlg) / 6459 "Level Mask" (CSelMaskLevelDlg); model core_ui cui_chainmask.c
class QListWidget; class QListWidgetItem;
class ChainMaskDialog : public QDialog {
    Q_OBJECT
public:
    ChainMaskDialog(ChainOptsDialog *parent, int kind, ChainOpts *opts);
    ~ChainMaskDialog() override;
    void dump() const;
    bool testSet(const QString &key, const QString &v);     // tests: cmdlgset:ID=V (item=I[,ctrl|,shift], the buttons by id)
    void picked(int e);                                     // Same as ...: the entity picked (-1 none)
    static ChainMaskDialog *picking;                        // a Same as ... pick is under way
    int kind() const { return d_.kind; }
protected:
    void accept() override;
    void reject() override;
private:
    void refresh();
    void itemClick(int row, bool ctrl, bool shift);
    void startPick();
    ChainOptsDialog *opts_;
    ChainOpts *o_;
    ChainMaskDlg d_;
    QListWidget *list_ = nullptr;
    QPushButton *inv_ = nullptr;
};

// mccadres 1111 "Fillet - Surface Options" (CFilSurfOptDlg; core_ui cui_srftrim.c FILOPT_1111 / filopt_*): the modal options dialog of
// Fillet to Surfaces / Plane, a view of core_ui's control states (shown while filopt_open)
class FilOptDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit FilOptDialog(QWidget *parent);
    void refresh();
    void dump() const;
    bool testSet(const QString &key, const QString &v);   // tests: ID (a click through the widget), edit=TEXT (typed + focus out)
signals:
    void act(int id);                                     // a click: core_ui filopt_click(id)
    void edited(const QString &t);                        // 1024 typed and left (filopt_edit + filopt_edit_done)
private:
    QHash<unsigned, QAbstractButton *> btn_; QLineEdit *edit_ = nullptr; int upd_ = -1; bool filling_ = false;
    QHash<QObject *, QAbstractButton *> lbl_;             // BS_MULTILINE check boxes: their text label -> the box
protected:
    bool eventFilter(QObject *o, QEvent *e) override;     // a click on such a label clicks the box
};

// dialog units -> px with this widget's font (Windows MapDialogRect: average char width / 4, height / 8)
QRect chainDu(const QWidget *w, int x, int y, int wd, int h);
