// ltooldlg - Tool Selection (mclathe CLatheToolSelectDlg, template 2542): "Select library tool..." on the new lathe ops' tool page.
// The model is core_ui cui_ltoollib.inc (lts_*); formats/lathe_tool_library.md 2.5.
#pragma once
#include "chaindlg.h"
#include <functional>
class QTableWidget; class QLabel; class QCheckBox;

class QIcon;
QIcon latheToolIcon(int row, bool library);   /* the tool's picture: a row of the tool page or of Tool Selection */

class LatheToolDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit LatheToolDialog(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void run(const std::function<void()> &fn);
    QTableWidget *list_; QLabel *lib_; QCheckBox *filt_; bool filling_ = false;
};
