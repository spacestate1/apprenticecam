// manualdlg - Manual Entry (mcmill CManEntry, mcmillres template 716) at its template positions; the state is core_ui cui_manual.c's.
#pragma once
#include "chaindlg.h"
#include <functional>
class QPlainTextEdit; class QRadioButton; class QPushButton; class QLabel;
class ManualDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit ManualDialog(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void run(const std::function<void()> &fn);
    QPlainTextEdit *text_; QRadioButton *src0_, *src1_, *save_, *only_, *com_, *code_; QPushButton *sel_, *edit_, *copy_; QLabel *stat_;
    bool filling_ = false;
};
