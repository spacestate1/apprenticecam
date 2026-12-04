// mdefdlg.h - the Machine Definition Manager (mcmachinedef dialog 1177, CMachineToolMgr) and its component sheet (1178,
// CComponentDlg), read-only; core_ui cui_mdef.c holds the templates, the rules and every citation (formats/machine_def_ui.md).
#pragma once
#include "chaindlg.h"
#include <QMap>
class QTabBar; class QTreeWidget; class QTreeWidgetItem; class QLineEdit; class QFrame;

class MdefPropsDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit MdefPropsDialog(QWidget *parent);
    void refresh();
    void dump() const;
signals:
    void changed();
private:
    QLineEdit *name_ = nullptr;
    QTabBar *tabs_ = nullptr;
    QFrame *page_ = nullptr;
    QList<class QPushButton *> btns_;   /* OK / Cancel / Help (moved below the page) */
    int pageId_ = 0;                    /* the page shown (md_props_page) */
    bool filling_ = false;
};

class MdefDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit MdefDialog(QWidget *parent);
    void refresh();
    bool testSet(const QString &key, const QString &v);   // tests: mdefset:ID=V (917=ROW selects, menu=ROW,CMD, tb=CMD)
    void dump() const;
signals:
    void changed();
private:
    void popupMenu(int row, QPoint global);
    void runMenu(int menu, int cmd, int row);
    QMap<unsigned, QWidget *> w_;
    QMap<unsigned, QRect> home_;                          // the template rectangles (FUN_18010a0d0 moves 2407 / 917)
    QList<QWidget *> tb_;
    QTreeWidget *tree_ = nullptr;
    QList<QTreeWidgetItem *> items_;
    bool filling_ = false;
};
