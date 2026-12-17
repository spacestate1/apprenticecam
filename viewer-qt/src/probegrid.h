// probegrid - the statement viewer of the Probing dialog (Renishaw pvwStatementViewer / prpCollectionViewerCtrl): the property grid with its
// editors, the list of other statements (pvwPropertySelector), the help pane (prpInfoViewer), and the two dialogs made of them: the
// Condition Builder (PP_resResources_EN 3019) and Show Statement Dialog (3020). core_ui cui_probe.c / cui_probesel.c, formats/probe_dialog.md 5
#pragma once
#include "chaindlg.h"
#include <QGroupBox>
#include <QTreeWidget>
#include <functional>
class QCheckBox; class QComboBox; class QLabel; class QLineEdit;

QPixmap probeCell(const QString &strip, int k, int w, int h);          // cell K of one of the user's image strips; null without them
QString probeStr(int id);                                              // a PP_resResources_EN string, "(id)" without the table

class ProbeSelector : public QTreeWidget {                             // the statements and their properties
    Q_OBJECT
public:
    explicit ProbeSelector(QWidget *parent);
    void fill(uint stmt, uint pid);
    std::function<void(int row, bool nominal)> chosen; std::function<void()> left;
protected:
    void focusOutEvent(QFocusEvent *) override; void keyPressEvent(QKeyEvent *) override;
private:
    void menu(const QPoint &p); void take(QTreeWidgetItem *it, bool nominal); bool inMenu_ = false;
};

class ProbeHelp : public QGroupBox {
    Q_OBJECT
public:
    explicit ProbeHelp(QWidget *parent);
    void setText(const QString &t); QString text() const;
protected:
    void resizeEvent(QResizeEvent *) override;
private:
    QLabel *l_;
};

class ProbeGrid : public QTreeWidget {
    Q_OBJECT
public:
    explicit ProbeGrid(QWidget *parent);
    void fill();
    void openList(uint id);                                            // the list under the current row
    std::function<void(const std::function<void()> &)> run;            // a change: carried out, then everything shown again
    ProbeHelp *help = nullptr;
private:
    void openEditor(int k);                                            // the in-place editor of row K (only the current row has one)
    void csSelect(uint id); void tolMenu(uint id, int k, const QPoint &p);
    QList<QTreeWidgetItem *> rows_; ProbeSelector *list_ = nullptr; uint curProp_ = 0; bool filling_ = false;
};

class ProbeCondDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit ProbeCondDialog(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void ok();
    QLineEdit *e_[2] = {}; ProbeSelector *l_[2] = {}; QComboBox *op_ = nullptr;
};

class ProbeStmtDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit ProbeStmtDialog(QWidget *parent);
    void refresh();
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void run(const std::function<void()> &fn);
    ProbeGrid *grid_ = nullptr; QCheckBox *def_ = nullptr; QLabel *msg_ = nullptr;
};
