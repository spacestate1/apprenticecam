// probedlg - the Probing dialog of a Probe op (mcproberes dialog 101; core_ui cui_probe.c / cui_probeedit.c, formats/probe_dialog.md): the
// toolbars, the program tree (Renishaw pvwProgramViewer, control 1001), the property grid (pvwStatementViewer, control 1002) or the
// G-code editor in its place, and the help pane (1003), laid out by CMCProbeDlg's resize function FUN_180011140.
#pragma once
#include "chaindlg.h"
#include "probegrid.h"
#include <QHash>
#include <QSet>
#include <QTreeWidget>
#include <functional>
class QPushButton; class QToolButton; class QLabel; class QPlainTextEdit;

class ProbeTree : public QTreeWidget {                 // the statement tree: in-place rename and drag and drop are the core's
    Q_OBJECT
public:
    explicit ProbeTree(QWidget *parent);
    std::function<void(int row, int pos, bool copy)> drop;
protected:
    void startDrag(Qt::DropActions) override;
    void dragEnterEvent(QDragEnterEvent *) override;
    void dragMoveEvent(QDragMoveEvent *) override;
    void dragLeaveEvent(QDragLeaveEvent *) override;
    void dropEvent(QDropEvent *) override;
    void paintEvent(QPaintEvent *) override;
private:
    int at(const QPoint &p, int *pos) const;           // row + drop position (FUN_18002f500: thirds)
    int markRow_ = -1, markPos_ = 0;
};

class ProbeDialog : public FloatDlg {
    Q_OBJECT
public:
    explicit ProbeDialog(QWidget *parent);
    void refresh();
    void resizeBody(int w, int h);
    QString buttonsOutside() const;                    // tests: the toolbar buttons that are not wholly inside the dialog
    std::function<void(const std::function<void()> &)> withGL;
signals:
    void changed();
private:
    void run(const std::function<void()> &fn);
    void command(int id);
    void treeMenu(const QPoint &p); 
    void layoutPanes();
    void fillGrid(); void commitGcode();
    ProbeTree *tree_ = nullptr; ProbeGrid *grid_ = nullptr; ProbeHelp *help_ = nullptr; QLabel *empty_ = nullptr, *msg_ = nullptr; QPlainTextEdit *gcode_ = nullptr;
    QList<QWidget *> bars_; QHash<int, QToolButton *> tb_; QPushButton *btn_[4] = {};
    QSet<uint> folded_;
    QWidget *grip_ = nullptr;
    bool filling_ = false;
};
