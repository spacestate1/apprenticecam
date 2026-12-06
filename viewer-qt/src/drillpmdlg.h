// drillpmdlg - the Drill Point Manager: mcmillres dialog 2074 (177 x 183 dialog units), mcmill CDrillPtMgr (tp_pt_mgr's param_3 = 0
// branch, FUN_18008b0d0), bound to core_ui's model (viewer/core_ui/cui_drillpm.c; formats/drill_point_manager.md).
#pragma once
#include "chaindlg.h"

class QTreeWidget; class QLabel; class QAbstractButton;

class DrillPtMgrDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit DrillPtMgrDialog(QWidget *parent);
    void refresh();
    void dump();                                       // ours (tests): the controls
signals:
    void changed();                                    // the model changed: redraw / sync
    void sortOptions();                                // Sort options... (the Sorting dialog)
private:
    void menu(const QPoint &global);
    QTreeWidget *tree_ = nullptr;
    QLabel *state_ = nullptr, *name_ = nullptr;
    QVector<QAbstractButton *> btns_;
    bool filling_ = false;
};
