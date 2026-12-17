// acsettings - AutoCursor Settings, opmanres dialog 779 (doAutocursorDlg 0x1800db460, FT command 3340; OK =
// FUN_1800da800), laid out from its template (exports/opmanres_dialogs.tsv, dialog units -> px) and bound to core_ui's
// ac_snap / ac_ang_step (viewer/core_ui/cui_snap.c). viewer/mcamui.c draw_key_windows "show_acset".
#pragma once
#include <QDialog>

class QCheckBox; class QLineEdit;

class AcSettingsDialog : public QDialog {
    Q_OBJECT
public:
    explicit AcSettingsDialog(QWidget *parent = nullptr);
protected:
    void accept() override;
private:
    QCheckBox *cb_[14] = {};                           // indexed by ACS_*
    QCheckBox *fp_ = nullptr;                          // 357 "Default to Fast Point mode" (fast_data[10])
    QCheckBox *pk_ = nullptr;                          // 362 "Enable power keys" (fast_data[0xb])
    QLineEdit *ang_ = nullptr;
};

// Fast Point: CFastPointDlg, opmanres dialog 1588 (154 x 17 DLU, one Edit 291, no caption), modal, at the graphics window's
// top-left + 2 px (FUN_1800f4d80); OK (Enter) = core_ui fp_enter (parse_pnt), Esc = Cancel. INIT: the typed character, if any.
class FastPointDialog : public QDialog {
    Q_OBJECT
public:
    FastPointDialog(QWidget *view, int initial);
    QLineEdit *edit() const { return ed_; }
    static FastPointDialog *open_;                     // the one open (tests)
signals:
    void entered(const QString &text);
protected:
    void accept() override;
private:
    QLineEdit *ed_ = nullptr;
};
