// lcompdlg.h - the Machine Component Manager of the lathe Stock Setup page (mcmachinedef CComponentDlg, template 1178, with the component's
// pages at their template positions); every control is core_ui cui_lstock.c's lcd_* model. formats/lathe_stock_setup.md.
#pragma once
#include "chaindlg.h"
#include <functional>
#include <QVector>
class QTabBar; class QLineEdit; class QPushButton;

class LcompDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit LcompDialog(QWidget *parent);
    void refresh();
    bool fits() const;                                    // built for the component kind that is open now
    bool testSet(const QString &key, const QString &v);   // tests: lcdlg:ID=V through the widgets
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    struct Ctl { unsigned id; int kind; QWidget *w; };
    void build(int page);
    void act(const std::function<void()> &fn);
    QVector<Ctl> ctls_; QWidget *page_ = nullptr; QTabBar *tabs_ = nullptr; QLineEdit *name_ = nullptr; QVector<QPushButton *> btns_;
    int built_ = 0, opened_ = 0; bool filling_ = false;
};
