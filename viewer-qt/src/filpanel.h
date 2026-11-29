// filpanel - Solids > Modify > Constant Fillet: the function panel (MCGeomSld WPF SolidsFilletManagerView, title sld 823 "Constant Radius
// Fillet", formats/solid_fillet.md 2) and, while the entities are picked, the Solid Selection dialog (mcgeomsldres 1413: Edge / Face / Body,
// UnSelect All, OK; solid_fillet.md 1.2) as Qt widgets in one dock. The model, every rule and every action are core_ui's
// (viewer/core_ui/cui_fillet.c: fl_p, fl_validate, fl_set_*, fl_accept ...); this file only shows it.
#pragma once
#include <QWidget>

class QLabel;
class QGroupBox; class QLineEdit; class QCheckBox; class QComboBox; class QPushButton; class QListWidget; class QTabBar; class QStackedWidget;

class FilletPanel : public QWidget {
    Q_OBJECT
public:
    explicit FilletPanel(QWidget *parent = nullptr);
    void refresh();                                    // values / enabled states / errors from the model
signals:
    void changed();                                    // the model changed (preview + redraw)
    void button(int code);                             // 0 OK, 1 OK-New / OK-Regen, 2 Cancel, 3 End Selection
private:
    void edited();
    bool filling_ = false; int comboMode_ = 0;   // 0 Overflow, 1 Shell's Direction, 2 Boolean's Type
    QStackedWidget *mode_ = nullptr;                   // 0 the Solid Selection dialog, 1 the panel
    // Solid Selection (1413)
    QPushButton *bEdge_, *bFace_, *bBody_, *unselAll_, *selOk_; QLabel *selCount_;
    // panel
    QTabBar *tabs_; QStackedWidget *pages_;
    QLabel *nameLab_; QLineEdit *name_; QCheckBox *prop_, *mitre_; QComboBox *overflow_;
    QListWidget *list_; QPushButton *addSel_, *reselAll_;
    QLabel *radLab_, *d2Lab_, *ovLab_; QLineEdit *radius_, *d2_; QPushButton *switch_; QGroupBox *radGroup_; QCheckBox *nonassoc_;
    QGroupBox *refGroup_ = nullptr; QLabel *refLab_; QPushButton *refBtn_;   // Draft: Reference Face
    QGroupBox *planeGroup_ = nullptr; QLineEdit *pl_[6]; QLabel *plLab_[2];   // Trim by Plane: origin / normal
    QGroupBox *surfGroup_ = nullptr; QLabel *surfLab_; QPushButton *surfBtn_; QCheckBox *useTrimmed_, *useParent_;   // Trim to Surface/Sheet: Surface/Sheet + the trimmed / parent radios
    QGroupBox *dplGroup_ = nullptr; QLineEdit *dpl_[6]; QCheckBox *dAssoc_;   // Draft to Plane: the plane (origin / normal), Make associative to plane
    QGroupBox *ddirGroup_ = nullptr; QLabel *ddirLab_; QPushButton *ddirBtn_;   // Draft to Edge: the direction
    QGroupBox *patGroup_ = nullptr; QLineEdit *pat_[6]; QLabel *patLab_[6]; QCheckBox *patFull_ = nullptr, *patFlag_[5] = { nullptr, nullptr, nullptr, nullptr, nullptr };   // Patterns
    // Variable Fillet (solidsvariablefilletmanagerview.baml): Flow, Vertices, the Radius buttons
    QGroupBox *flowGroup_ = nullptr, *vertGroup_ = nullptr; class QRadioButton *flowLin_ = nullptr, *flowSmooth_ = nullptr; QPushButton *vrBtn_[7] = {};
    // Face to Face Fillet (solidsfacefacefilletmanagerview.baml): Type, Selection 2, Width / Ratio, Hold Line, Continuous curvature, Help point
    QGroupBox *fxTypeGroup_ = nullptr, *sel2Group_ = nullptr, *widthGroup_ = nullptr, *holdGroup_ = nullptr, *selGroup_ = nullptr;
    class QRadioButton *fxType_[3] = {}, *fxHold_[2] = {}; QListWidget *list2_ = nullptr, *list3_ = nullptr; QPushButton *add2_, *resel2_, *add3_, *resel3_, *helpBtn_;
    QLineEdit *width_, *ratio_; QLabel *widthLab_, *ratioLab_; QCheckBox *curv_;
    void fillList(QListWidget *w, int L, int base);
    QCheckBox *autoPrev_; QPushButton *prevBtn_;
    QLabel *warn_;
    QPushButton *ok_, *okNew_, *cancel_;
};
