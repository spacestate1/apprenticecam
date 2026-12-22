#include "retire.h"
#include "textfit.h"
#include "toolwiz.h"
#include "icons.h"
#include <QLabel>
#include <QPushButton>
#include <QCheckBox>
#include <QComboBox>
#include <QLineEdit>
#include <QFrame>
#include <QScrollArea>
#include <QVBoxLayout>
#include <QHBoxLayout>
#include <QGridLayout>
#include <QPainter>
#include <QPainterPath>
#include <QToolButton>
#include <QMenu>
#include <QEvent>
#include <QVector3D>
#include <QLinearGradient>
#include <QFontMetrics>
#include <QImage>
#include <QDialog>
#include <QTreeWidget>
#include <QHeaderView>
#include <QFileDialog>
#include <QMessageBox>
#include <QTimer>
#include <QFileInfo>
#include <algorithm>
#include <functional>
#include <cmath>
#include <cstdio>
#include <cstring>
extern "C" {
#include "toolprofile.h"
}

static const QColor HEAD(30, 50, 135), GREYT(150, 150, 150), DIS(160, 160, 160);   /* mcamui tw_group / greyed labels */
static void dlgFont(QWidget *w) { w->setFont(TextFit::dialogFont(w->font())); }   /* the dialogs' font (UI-4; was Noto Sans 12 px as mcamui) */
template <class T> static T *mk(QWidget *parent) { T *w = new T(parent); dlgFont(w); w->show(); return w; }
static QLabel *label(QWidget *p, const QString &t, const QColor &c = QColor()) {
    auto *l = mk<QLabel>(p); l->setText(t); if (c.isValid()) l->setStyleSheet(QString("color: rgb(%1,%2,%3);").arg(c.red()).arg(c.green()).arg(c.blue())); return l; }

/* ------------------------------------------------------------------------------------------------ default icons (no pack)
   The pack holds Mastercam's own icons (uxshared_*.png, tools/extract_icons.py uxshared_icons: UXSharedResources icons/
   bitmaps.toolmanager). Without the pack these are ours, drawn here - the same idea, never Mastercam's bitmaps. */
static QPixmap twPix(int w, int h, const std::function<void(QPainter &)> &f) {
    QPixmap pm(w, h); pm.fill(Qt::transparent); QPainter g(&pm); g.setRenderHint(QPainter::Antialiasing); f(g); return pm;
}
static void twLink(QPainter &g, QPointF c, double s, double ang) {   /* a chain link: two rounded rings */
    g.save(); g.translate(c); g.rotate(ang); g.setBrush(Qt::NoBrush); g.setPen(QPen(QColor(90, 90, 100), 1.3 * s));
    g.drawRoundedRect(QRectF(-4.2 * s, -1.6 * s, 5 * s, 3.2 * s), 1.6 * s, 1.6 * s); g.drawRoundedRect(QRectF(-0.8 * s, -1.6 * s, 5 * s, 3.2 * s), 1.6 * s, 1.6 * s);
    g.restore();
}
static void twLevels(QPainter &g) {                                     /* three stacked sheets (levels) */
    for (int k = 2; k >= 0; k--) {
        QPolygonF q; double y = 6.5 + k * 3; q << QPointF(3, y) << QPointF(15, y) << QPointF(13, y + 2.5) << QPointF(1, y + 2.5);
        g.setPen(QPen(QColor(70, 90, 120), 0.8)); g.setBrush(k == 1 ? QColor(120, 170, 230) : QColor(225, 232, 242)); g.drawPolygon(q);
    }
}
static void twArrow(QPainter &g, double y, int dir) {                   /* a blue arrow along y, pointing left (-1) or right (+1) */
    double a = dir < 0 ? 3 : 15, b = dir < 0 ? 12 : 6; QPolygonF p;
    p << QPointF(a, y) << QPointF(a - dir * 3.5, y - 3) << QPointF(a - dir * 3.5, y - 1.2) << QPointF(b, y - 1.2) << QPointF(b, y + 1.2)
      << QPointF(a - dir * 3.5, y + 1.2) << QPointF(a - dir * 3.5, y + 3);
    g.setPen(QPen(QColor(30, 60, 140), 0.6)); g.setBrush(QColor(60, 110, 210)); g.drawPolygon(p);
}
static QPixmap twIconGaf(int c) {
    return twPix(16, 16, [c](QPainter &g) {
        switch (c) {
        case TWG_LEVEL: twLevels(g); twArrow(g, 13.5, -1); twLink(g, QPointF(5, 3.5), 0.8, -35); break;          /* level -> tool */
        case TWG_SAVE_LEVEL: twLevels(g); twArrow(g, 13.5, +1); twLink(g, QPointF(5, 3.5), 0.8, -35); break;     /* tool -> level */
        case TWG_FILE: {                                                                                         /* a page + link */
            QPolygonF pg; pg << QPointF(5, 1.5) << QPointF(11.5, 1.5) << QPointF(14.5, 4.5) << QPointF(14.5, 14.5) << QPointF(5, 14.5);
            g.setPen(QPen(QColor(90, 100, 120), 0.9)); g.setBrush(QColor(245, 247, 252)); g.drawPolygon(pg);
            g.drawLine(QPointF(11.5, 1.5), QPointF(11.5, 4.5)); g.drawLine(QPointF(11.5, 4.5), QPointF(14.5, 4.5));
            twLink(g, QPointF(5.5, 7), 1.0, -45); break; }
        case TWG_BREAK:                                                                                          /* a link pulled apart */
            g.setPen(QPen(QColor(90, 90, 100), 1.4)); g.setBrush(Qt::NoBrush);
            g.drawRoundedRect(QRectF(0.8, 5.5, 6, 5), 2.5, 2.5); g.drawRoundedRect(QRectF(9.2, 5.5, 6, 5), 2.5, 2.5);
            g.setPen(QPen(QColor(60, 80, 130), 0.9));
            for (int k = -1; k <= 1; k++) { g.drawLine(QPointF(8 + k * 2.2, 1), QPointF(8 + k * 1.5, 3.5)); g.drawLine(QPointF(8 + k * 2.2, 15), QPointF(8 + k * 1.5, 12.5)); }
            break;
        case TWG_RESET: {                                                                                        /* a bin + a round arrow */
            QPolygonF b; b << QPointF(3, 4) << QPointF(13, 4) << QPointF(11.8, 15) << QPointF(4.2, 15);
            g.setPen(QPen(QColor(90, 100, 110), 0.9)); g.setBrush(QColor(225, 230, 236)); g.drawPolygon(b); g.drawLine(QPointF(2, 3.5), QPointF(14, 3.5));
            g.setPen(QPen(QColor(30, 150, 60), 1.5)); g.setBrush(Qt::NoBrush); g.drawArc(QRectF(5, 7, 6, 6), 30 * 16, 280 * 16);
            QPolygonF h; h << QPointF(10.8, 6.6) << QPointF(12.6, 9.4) << QPointF(9.4, 9.6); g.setBrush(QColor(30, 150, 60)); g.setPen(Qt::NoPen); g.drawPolygon(h);
            break; }
        case TWG_RENDER: case TWG_RENDER_MC: case TWG_RENDER_IMP: {                                             /* a tool on a block */
            bool imp = c == TWG_RENDER_IMP;
            g.setPen(QPen(QColor(60, 60, 60), 0.9)); g.setBrush(QColor(190, 190, 190)); g.drawRect(QRectF(6, 1.5, 4, 9));
            if (imp) { g.setBrush(QColor(150, 150, 150)); g.drawRect(QRectF(7, 5, 2, 2.5)); }
            g.setBrush(imp ? QColor(40, 160, 230) : QColor(160, 120, 60)); g.drawRect(QRectF(1.5, 10.5, 13, 4)); break; }
        }
    });
}
static QPixmap twIconShank(int style) {                                  /* straight / tapered / reduced neck */
    return twPix(16, 16, [style](QPainter &g) {
        QPen grey(QColor(80, 80, 80), 1.4), red(QColor(220, 20, 20), 1.4);
        if (style == 0) { g.setPen(grey); g.drawLine(QPointF(5, 1.5), QPointF(5, 14.5)); g.drawLine(QPointF(11, 1.5), QPointF(11, 14.5)); return; }
        if (style == 1) {
            g.setPen(grey); g.drawLine(QPointF(3, 1.5), QPointF(3, 4.5)); g.drawLine(QPointF(13, 1.5), QPointF(13, 4.5));
            g.drawLine(QPointF(6, 9.5), QPointF(6, 14.5)); g.drawLine(QPointF(10, 9.5), QPointF(10, 14.5));
            g.setPen(red); g.drawLine(QPointF(3, 4.5), QPointF(6, 9.5)); g.drawLine(QPointF(13, 4.5), QPointF(10, 9.5)); return;
        }
        g.setPen(grey); g.drawLine(QPointF(4, 1.5), QPointF(4, 4)); g.drawLine(QPointF(12, 1.5), QPointF(12, 4));
        g.drawLine(QPointF(4, 12), QPointF(4, 14.5)); g.drawLine(QPointF(12, 12), QPointF(12, 14.5));
        g.setPen(red); QPainterPath l, r; l.moveTo(4, 4); l.cubicTo(7.5, 6, 7.5, 10, 4, 12); r.moveTo(12, 4); r.cubicTo(8.5, 6, 8.5, 10, 12, 12);
        g.setBrush(Qt::NoBrush); g.drawPath(l); g.drawPath(r);
    });
}
static QPixmap twIconLinked(int w, int h) {                             /* LinkedFields: a bracket joining the two boxes + a link */
    return twPix(w, h, [w, h](QPainter &g) {
        g.setPen(QPen(QColor(160, 160, 160), 1)); g.drawLine(QPointF(1, 1.5), QPointF(w / 2.0, 1.5)); g.drawLine(QPointF(w / 2.0, 1.5), QPointF(w / 2.0, h - 1.5));
        g.drawLine(QPointF(1, h - 1.5), QPointF(w / 2.0, h - 1.5)); twLink(g, QPointF(w / 2.0 + 0.5, h / 2.0), 0.9, 0);
    });
}
static const char *const TWG_PACK[TWG_N] = {   /* tooldefinepageview.baml ImageSourceSmall keys -> icons.toolmanager.baml files */
    "uxshared_linkprofilefromlevel16.png", "uxshared_linkprofiletolevel16.png", "uxshared_linkprofilefromfile16.png", "uxshared_link-break16.png",
    "uxshared_removeprofile16.png", "uxshared_rendered-view-buttonmc16.png", "uxshared_rendered-view-buttonmc16.png", "uxshared_rendered-view-buttonimp16.png", nullptr };
static const char *const SHANK_PACK[3] = { "uxshared_straightshank16.png", "uxshared_taperedshank16.png", "uxshared_reducedshank16.png" };
static QIcon twIcon(const char *pack, const QPixmap &drawn) {
    const QString nm = QString("#file:%1").arg(pack);
    return Icons::hasImage(nm) ? Icons::icon(nm, 16, 16) : QIcon(drawn);
}

/* ------------------------------------------------------------------------------------------------ AdvancedExpander toggles
   UXSharedResources themes/advancedexpander.baml: GroupBoxExpanderToggleButtonStyle (the header's 17 px circle, fill #F0F0F0 ->
   #E5E5E5, stroke #A6A6A6; hover #D6E6F2 -> #C8DCEB / #1E95ED; pressed #98BEDA -> #ADCCE3 / #0068B4; the arrow Path, stroke 2:
   collapsed M1,1.5 L4.5,5 L8,1.5, expanded M1,5 L4.5,1.5 L8,5) and AdvancedExpanderToggleButtonStyle (a 16 px bar, the same arrow,
   background hover #CCCCCC / pressed #B7B7B7 over the expander's #DEDEDE) */
class TwToggle : public QAbstractButton {
public:
    TwToggle(QWidget *p, bool bar) : QAbstractButton(p), bar_(bar) { setCheckable(true); setAttribute(Qt::WA_Hover); setCursor(Qt::ArrowCursor); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter g(this); g.setRenderHint(QPainter::Antialiasing);
        bool hov = underMouse(), prs = isDown();
        QPointF o;
        if (bar_) {
            if (prs) g.fillRect(rect(), QColor(0xB7, 0xB7, 0xB7)); else if (hov) g.fillRect(rect(), QColor(0xCC, 0xCC, 0xCC));
            o = QPointF(width() / 2.0 - 4.5, height() / 2.0 - 3.25);
        } else {
            QRectF c(0.5, 0.5, 16, 16); QLinearGradient lg(0, 0, 0, 17);
            lg.setColorAt(0, prs ? QColor(0x98, 0xBE, 0xDA) : hov ? QColor(0xD6, 0xE6, 0xF2) : QColor(0xF0, 0xF0, 0xF0));
            lg.setColorAt(1, prs ? QColor(0xAD, 0xCC, 0xE3) : hov ? QColor(0xC8, 0xDC, 0xEB) : QColor(0xE5, 0xE5, 0xE5));
            g.setBrush(lg); g.setPen(prs ? QColor(0x00, 0x68, 0xB4) : hov ? QColor(0x1E, 0x95, 0xED) : QColor(0xA6, 0xA6, 0xA6)); g.drawEllipse(c);
            o = QPointF(8.5 - 4.5, 8.5 - 3.25);
        }
        g.setPen(QPen(Qt::black, 2)); g.setBrush(Qt::NoBrush);
        QPolygonF a; if (isChecked()) a << o + QPointF(1, 5) << o + QPointF(4.5, 1.5) << o + QPointF(8, 5); else a << o + QPointF(1, 1.5) << o + QPointF(4.5, 5) << o + QPointF(8, 1.5);
        g.drawPolyline(a);
    }
private:
    bool bar_;
};

/* ------------------------------------------------------------------------------------------------ the preview (GAFControl3DView)
   formats/toolmanager_ui.md 2.5a. Decoded: the profile = ToolProfileGenerator.GenerateWithOutline (the parametric profile of
   tlcore TlProfileBuilderParametric = viewer/toolprofile.c tp_build, the thread teeth up to Cutting length), cut by FillProfile at
   y = CuttingDepth and y = ShoulderLength into the cutting / shoulder / non-cutting parts, each a revolution (AddProfileRevolution,
   sweep step pi/32) in its MastercamConfigReader colour (tw_gaf_colors); the camera Isometric then Top (looking at the profile
   plane, the tool axis up), FitSpacing 15; one dimension line (tw_dim_line). Approximated (the drawing is native gafcontrol.dll,
   NOT DECODED): the lighting (ours: one light from the upper left front, Lambert + a specular term), the gradient direction
   (ours: the start colour at the bottom), the fit (the whole tool, 15 px + 24 px for a dimension, on every redraw - Mastercam
   keeps the camera after the first fit, PersistViewState), the dimension's arrows / leaders (GrLeaderMode auto: arrows inside when there is room);
   not drawn: the glow. Ported: the scale bar (CncGaf::GrIBeam, core_ui tw_gaf_scale_*: drawn on every paint, so it follows the fit) and
   the backdrop watermark (GAFControlWindow +0x908 GrBitmap, gafWatermark below). */
class GafView : public QWidget {
public:
    GafView(QWidget *p, const ToolWizardDialog *d) : QWidget(p), d_(d) {}
    double ppu = 0;                                    // tests: the last paint's pixels per model unit (0 = no tool drawn)
    QString scaleNum, scaleUnits; bool scaleBlack = false; int wmCols = 0, wmRows = 0; bool wmPack = false;
protected:
    void paintEvent(QPaintEvent *) override;
private:
    const ToolWizardDialog *d_;
};
/* the backdrop (GAFControlWindow::SetBackdropPosition 0x18000de90: the GrBitmap at window +0x908, placement = the position, the
   bitmap PNG resource 140 of GAFControlRes.dll (141 for position 1); BackdropPosition default 5 "Tile" -> placement 6). CncGaf::
   GrOGLPipe::Draw(GrBitmap *) 0x10e8c8d0 placement 6: cols = W / w (+1 when w * cols < W), rows = H / w - the tile WIDTH, as there
   (+1 when h * rows < H), the grid from (W / 2 - w * cols / 2, H / 2 - h * rows / 2), tiles side by side at scale 1, blended
   SRC_ALPHA / ONE_MINUS_SRC_ALPHA (glBlendFunc 0x302), behind the model. The pack: gafcontrolres_PNG_140.png (tools/extract_icons.py);
   without it ours - the same idea (a faint white diagonal text on a 216 x 207 tile), never Mastercam's bitmap, no Mastercam name */
static QImage gafWatermarkOurs() {
    static QImage im;
    if (im.isNull()) {
        im = QImage(216, 207, QImage::Format_ARGB32_Premultiplied); im.fill(Qt::transparent);
        QPainter g(&im); g.setRenderHint(QPainter::Antialiasing); g.setRenderHint(QPainter::TextAntialiasing);
        QFont f = g.font(); f.setBold(true); f.setPixelSize(24); g.setFont(f);
        g.setPen(QColor(255, 255, 255, 51));                                   /* white at about 20 % (the pack tile's alpha) */
        g.translate(108, 103.5); g.rotate(-std::atan2(207.0, 216.0) * 180 / M_PI);
        g.drawText(QRectF(-150, -20, 300, 40), Qt::AlignCenter, "apprenticeCAM");
    }
    return im;
}
static void gafWatermark(QPainter &g, int W, int H, GafView *v) {
    static const QString nm = "#file:gafcontrolres_PNG_140.png";
    v->wmPack = Icons::hasImage(nm);
    QImage tile = v->wmPack ? Icons::image(nm).toImage() : gafWatermarkOurs();
    int tw = tile.width(), th = tile.height(); if (tw <= 0 || th <= 0) return;
    int cols = W / tw; if (tw * cols < W) cols++;
    int rows = H / tw; if (th * rows < H) rows++;
    int x0 = W / 2 - tw * cols / 2, y0 = H / 2 - th * rows / 2;
    for (int r = 0; r < rows; r++) for (int c = 0; c < cols; c++) g.drawImage(x0 + c * tw, y0 + r * th, tile);
    v->wmCols = cols; v->wmRows = rows;
}
/* the scale bar (CncGaf::GrIBeam::Tessellate 0x10e33670; core_ui tw_gaf_scale_text / tw_gaf_scale_black): h = 8, s = 1 */
static void gafScaleBar(QPainter &g, int W, int H, double ppu, int metric, const TwGafColors &col, GafView *v) {
    const double h = 8, s = 1, L = TW_GAF_SCALE_LEN;
    const double xr = W - 2.875 * h * s, y = H - (1.5 * h * s + 1.375 * h * s), xl = xr - L, tk = 3 * h * s / 2;
    char num[64]; const char *units; tw_gaf_scale_text(ppu, metric, num, sizeof num, &units);
    v->scaleBlack = tw_gaf_scale_black(&col) != 0; v->scaleNum = QString::fromUtf8(num); v->scaleUnits = QString::fromUtf8(units);
    QColor fg = v->scaleBlack ? Qt::black : Qt::white;
    g.save(); g.setRenderHint(QPainter::Antialiasing, false); g.setPen(QPen(fg, 1)); g.setBrush(Qt::NoBrush);
    g.drawLine(QPointF(xl, y), QPointF(xr, y)); g.drawLine(QPointF(xl, y - tk), QPointF(xl, y + tk)); g.drawLine(QPointF(xr, y - tk), QPointF(xr, y + tk));
    /* Tahoma bold (CreateFontA weight 700, gafut LoadFont 0x112540b0), height -h with UtHeightMode 2 = a CAP height of h * s px: UtFont::GetLogHeight
       0x11253090 divides by GetCapFactor 0x11253cc0 = (tmAscent - tmInternalLeading) / tmHeight of the font made at lfHeight -250 (0.55 when it fails),
       lfHeight = (int)(-h * s / capF - 0.5). Ours: the same factor from the font Qt maps "Tahoma" bold to (em 250: internal leading = height - 250) */
    QFont f("Tahoma"); f.setBold(true); f.setPixelSize(250);
    double capF = 0.55;
    { QFontMetricsF m(f); double th = m.ascent() + m.descent(); if (th > 0) capF = (m.ascent() - (th - 250.0)) / th; if (!(capF > 0)) capF = 0.55; }
    f.setPixelSize(std::max(1, (int)(h * s / capF + 0.5))); g.setFont(f); g.setRenderHint(QPainter::TextAntialiasing);
    int fh = QFontMetrics(f).height(); double mx = (xl + xr) / 2;
    /* both at P0 + (-L / 2, 0) on the bar's y (GrText::GetExtent 0x10f2bb7c..0x10f2bbea): the number alignment 5 = bottom-centre (its box's bottom on the bar),
       the units alignment 3 = top-centre (its box's top on the bar) */
    g.drawText(QRectF(mx - 100, y - fh, 200, fh), Qt::AlignHCenter | Qt::AlignBottom, v->scaleNum);
    g.drawText(QRectF(mx - 100, y, 200, fh), Qt::AlignHCenter | Qt::AlignTop, v->scaleUnits);
    g.restore();
}
static QColor rgb3(const unsigned char *c) { return QColor(c[0], c[1], c[2]); }
static void arrowHead(QPainter &g, QPointF tip, QPointF dir) {          /* a filled arrow head at TIP pointing along DIR (unit) */
    QPointF n(-dir.y(), dir.x()); QPolygonF a; a << tip << tip - dir * 8 + n * 2.6 << tip - dir * 8 - n * 2.6; g.drawPolygon(a);
}
void GafView::paintEvent(QPaintEvent *) {
    QPainter g(this); g.setRenderHint(QPainter::Antialiasing);
    TwGafColors col; tw_gaf_colors(&col);
    QLinearGradient bg(0, height(), 0, 0); bg.setColorAt(0, rgb3(col.bg0)); bg.setColorAt(1, rgb3(col.gradient ? col.bg1 : col.bg0));
    g.fillRect(rect(), bg);
    ppu = 0; scaleNum.clear(); scaleUnits.clear(); wmCols = wmRows = 0;
    const Tool *t = &tedit;
    /* IsErrorState: the ErrorWindowView in place of the GAF window (ShowErrorMessage: IconType 2 = the error icon) */
    const char *err = tw_gaf_err; bool notKept = false, imported = false;   /* ShowErrorMessage (the import / export's InvalidToolException) */
    static TpSeg seg[2048], oseg[2048]; int ns = 0, nos = 0;   /* the rendered profile, the outline (GenerateWithOutline's other one) */
    if (err) ;
    else if (t->lib.is_custom || t->lib.nprof) {   /* GenerateWithOutline: TlProfileDatas or IsCustom -> LoadCustomToolProfile, then the parametric one */
        static TpSeg cs[2048]; int nc = 0;
        if (t->lib.prof_over) notKept = true;
        else if ((nc = tw_custom_profile(t, cs, 2048)) < 0) err = TW_CUSTOM_ERR;   /* InvalidToolCode CustomToolProblemWithFileOrData */
        else if (!(err = tw_validate(t))) {                                      /* LoadParametricToolProfile: CheckToolValidity */
            static TpSeg ps[2048]; int np = 0; TpParams p; tp_params_from_tool(t, &p);
            if (tp_build(&p, ps, 2048, &np) != TP_OK || np <= 0) return;
            imported = tw_render_imported != 0;                                  /* RenderImportedToolInWizard: the custom one rendered */
            memcpy(seg, imported ? cs : ps, sizeof *seg * (ns = imported ? nc : np));
            memcpy(oseg, imported ? ps : cs, sizeof *oseg * (nos = imported ? np : nc));
        }
    } else if (!(err = tw_validate(t))) {
        TpParams p; tp_params_from_tool(t, &p);
        if (tp_build(&p, seg, 2048, &ns) != TP_OK || ns <= 0) return;
    }
    if (!err && !notKept) gafWatermark(g, width(), height(), this);   /* the backdrop, behind the tool */
    if (err || notKept) {
        g.fillRect(rect(), QColor(255, 255, 255));
        if (err) { g.setPen(Qt::NoPen); g.setBrush(QColor(200, 30, 30)); g.drawEllipse(QRectF(10, 12, 18, 18)); g.setPen(QPen(Qt::white, 2.2)); g.drawLine(QPointF(15, 17), QPointF(23, 25)); g.drawLine(QPointF(23, 17), QPointF(15, 25)); }
        g.setPen(QColor(40, 40, 40));
        g.drawText(QRectF(36, 12, width() - 46, height() - 20), Qt::TextWordWrap,
                   err ? QString::fromUtf8(err) : QString("A stored custom tool profile of %1 TlProfileData rows: more than this program keeps (%2) - not drawn.").arg(t->lib.nprof).arg(TL_PROF_MAX));
        return;
    }
    static double r[8192], z[8192]; int n = tp_polyline(seg, ns, r, z, 8192, M_PI / 32);
    if (n < 2) return;
    static double orr[8192], oz[8192]; int on = nos > 0 ? tp_polyline(oseg, nos, orr, oz, 8192, M_PI / 32) : 0;
    double rmax = 1e-9, zmax = 1e-9; for (int i = 0; i < n; i++) { rmax = std::max(rmax, r[i]); zmax = std::max(zmax, z[i]); }
    for (int i = 0; i < on; i++) { rmax = std::max(rmax, orr[i]); zmax = std::max(zmax, oz[i]); }   /* the fit: the whole model */
    const double M = 15 + 24;   /* FitSpacing 15, + room for a dimension's 20 px leaders and its arrows (ours: the fit does not change with the focused box) */
    double sc = std::min((width() - 2 * M) / (2 * rmax), (height() - 2 * M) / zmax);
    double cx = width() / 2.0, by = height() / 2.0 + zmax * sc / 2.0;
    ppu = sc;
    auto P = [&](double x, double y) { return QPointF(cx + x * sc, by - y * sc); };
    /* the parts: y <= CuttingDepth cutting, <= ShoulderLength shoulder, above non-cutting (FillProfile / TrimProfileToYValue) */
    const double cut = t->flute_len, shl = t->shoulder_len;
    auto part = [&](double y) { return y <= cut + 1e-9 ? 2 : y <= shl + 1e-9 ? 1 : 0; };
    const QVector3D L = QVector3D(-0.35f, 0.45f, 0.82f).normalized();
    auto band = [&](double r0, double z0, double r1, double z1) {
        double dr = r1 - r0, dz = z1 - z0, len = std::hypot(dr, dz); if (len < 1e-12 || (std::fabs(dz) * sc < 0.05)) return;
        double nr = dz / len, ny = -dr / len; if (nr < 0) { nr = -nr; ny = -ny; }   /* the outward normal in the profile plane */
        int pk = part((z0 + z1) / 2);
        QColor base = rgb3(col.part[pk == 2 && imported ? 3 : pk]);   /* RenderAsImportedTool: the cutting part in config 5065 (AddProfileMillTool) */
        double rr = std::max(r0, r1); if (rr * sc < 0.3) return;
        QLinearGradient lg(cx - rr * sc, 0, cx + rr * sc, 0);
        for (int k = 0; k <= 16; k++) {
            double th = -M_PI / 2 + M_PI * k / 16, u = std::sin(th);
            QVector3D N((float)(nr * std::sin(th)), (float)ny, (float)(nr * std::cos(th)));
            double dif = std::max(0.0, (double)QVector3D::dotProduct(N, L));
            QVector3D R = 2.0f * QVector3D::dotProduct(N, L) * N - L; double spec = std::pow(std::max(0.0, (double)R.z()), 24) * 0.45;
            double I = 0.32 + 0.68 * dif;
            auto ch = [&](int c) { return std::min(255, (int)(c * I + 255 * spec)); };
            lg.setColorAt((u + 1) / 2, QColor(ch(base.red()), ch(base.green()), ch(base.blue())));
        }
        QPolygonF q; q << P(-r0, z0) << P(r0, z0) << P(r1, z1) << P(-r1, z1);
        g.setPen(Qt::NoPen); g.setBrush(lg); g.drawPolygon(q);
    };
    for (int i = 1; i < n; i++) {
        double r0 = r[i - 1], z0 = z[i - 1], r1 = r[i], z1 = z[i];
        double cuts[2] = { cut, shl }; double a0 = r0, b0 = z0;
        for (double c : cuts)
            if ((b0 < c && z1 > c) || (b0 > c && z1 < c)) { double f = (c - b0) / (z1 - b0), rc = a0 + f * (r1 - a0); band(a0, b0, rc, c); a0 = rc; b0 = c; }
        band(a0, b0, r1, z1);
    }
    /* the outline (ToolGaugeRevolution of the other profile, Opacity 0.5; DrawGaugeRevolution): ours its silhouette at half opacity -
       the gauge revolution's colour / shading is native gafcontrol drawing, NOT DECODED */
    if (on > 1) {
        g.setPen(QPen(QColor(20, 20, 20, 128), 1)); g.setBrush(Qt::NoBrush);
        for (int side = -1; side <= 1; side += 2) { QPolygonF pl; for (int i = 0; i < on; i++) pl << P(side * orr[i], oz[i]); g.drawPolyline(pl); }
    }
    /* the focused box's dimension (AddDimensionLines) */
    [&] {
    int dim = tw_dim_type(t->type, d_->dimField()); TwDim dd;
    if (!dim || !tw_dim_line(t, dim, seg, ns, &dd)) return;
    g.setPen(QPen(QColor(30, 30, 30), 1)); g.setBrush(QColor(30, 30, 30));
    if (dd.kind == 1) {
        QPointF a = P(dd.x1, dd.y1), b = P(dd.x2, dd.y2); double mx = dd.y2 - dd.y1, my = -(dd.x2 - dd.x1), ml = std::hypot(mx, my);
        if (ml < 1e-12) return;
        QPointF side(mx / ml, -my / ml);                                  /* the leader side: (dx, dy) turned -90 deg (model), on screen */
        QPointF a1 = a + side * dd.length, b1 = b + side * dd.length;
        if (dd.length > 0) { g.drawLine(a + side * dd.offset, a1 + side * 3); g.drawLine(b + side * dd.offset, b1 + side * 3); }
        QPointF u = b1 - a1; double ul = std::hypot(u.x(), u.y()); if (ul < 1e-9) return; u /= ul;
        if (dd.mode != 2 && ul > 24) { g.drawLine(a1, b1); arrowHead(g, a1, -u); arrowHead(g, b1, u); }   /* inside, pointing out */
        else { g.drawLine(a1 - u * 14, a1); g.drawLine(b1, b1 + u * 14); arrowHead(g, a1, u); arrowHead(g, b1, -u); }   /* outside, pointing in */
    } else if (dd.kind == 2) {
        QPointF c = P(dd.cx, dd.cy), p1 = P(dd.x1, dd.y1), p2 = P(dd.x2, dd.y2);
        double rad = std::hypot(p2.x() - c.x(), p2.y() - c.y()) + 12;
        double a1 = std::atan2(-(p1.y() - c.y()), p1.x() - c.x()) * 180 / M_PI, a2 = std::atan2(-(p2.y() - c.y()), p2.x() - c.x()) * 180 / M_PI;
        g.drawLine(p1, c + (p1 - c) * (rad + 6) / std::hypot(p1.x() - c.x(), p1.y() - c.y()));
        g.drawLine(p2, c + (p2 - c) * (rad + 6) / std::hypot(p2.x() - c.x(), p2.y() - c.y()));
        g.setBrush(Qt::NoBrush); g.drawArc(QRectF(c.x() - rad, c.y() - rad, 2 * rad, 2 * rad), (int)(a2 * 16), (int)((a1 - a2) * 16));
    }
    }();
    gafScaleBar(g, width(), height(), sc, t->is_metric, col, this);   /* redrawn on every paint (it follows the zoom) */
}

/* ------------------------------------------------------------------------------------------------ ToolWizardDialog */
ToolWizardDialog::ToolWizardDialog(QWidget *parent) : FloatDlg("Define Tool", parent) {
    setObjectName("toolWizard");
    setBodySize(QSize(200 + 810 + 24, 520 + 50));       /* mcamui: a 1040 x 620 window: the 200 px sidebar, the 810 px page, buttons */
    QWidget *b = body();
    side_ = mk<QFrame>(b); static_cast<QFrame *>(side_)->setFrameShape(QFrame::Box); side_->setGeometry(4, 4, 200, 520);
    cap_ = label(b, "", HEAD); cap_->setGeometry(214, 4, 810, 24);
    page_ = mk<QWidget>(b); page_->setGeometry(214, 30, 810, 494);
    static const char *bt[5] = { "Back", "Next", "Finish", "Cancel", "Help" };
    for (int k = 0; k < 5; k++) { btn_[k] = mk<QPushButton>(b); btn_[k]->setText(bt[k]); btn_[k]->setGeometry(4 + k * 84, 532, 80, 26); }
    btn_[4]->setEnabled(false);                        /* HelpBrowser topic 75005: not available */
    connect(btn_[0], &QPushButton::clicked, this, [this] { act([] { tw_back(); }); });
    connect(btn_[1], &QPushButton::clicked, this, [this] { act([] { tw_next(); }); });
    connect(btn_[2], &QPushButton::clicked, this, [this] { act([] { tw_finish(); }); });   /* Finish: CanFinish = !IsReadOnly; an invalid tool does not disable it */
    connect(btn_[3], &QPushButton::clicked, this, [this] { act([] { tw_cancel(); }); });
    connect(this, &FloatDlg::closeClicked, this, [this] { act([] { tw_cancel(); }); });
    /* ToolWizardWarningView (2.10): StdSizeOverwritingToolGeometry */
    warn_ = mk<QFrame>(b); warn_->setFrameShape(QFrame::Box); warn_->setAutoFillBackground(true); warn_->setGeometry(300, 200, 420, 150); warn_->hide();
    label(warn_, "Tool Manager")->setGeometry(10, 6, 400, 18);
    warnText_ = label(warn_, "Changing the standard size overwrites tool geometry settings."); warnText_->setGeometry(10, 30, 400, 20);
    warnText2_ = label(warn_, "Do you wish to continue?"); warnText2_->setGeometry(10, 52, 400, 20);
    warnDont_ = mk<QCheckBox>(warn_); warnDont_->setText("Do not show this warning again for this session."); warnDont_->setGeometry(10, 76, 400, 20);
    auto *y = mk<QPushButton>(warn_); y->setText("Yes"); y->setGeometry(10, 112, 75, 23);
    auto *no = mk<QPushButton>(warn_); no->setText("No"); no->setGeometry(90, 112, 75, 23);
    connect(y, &QPushButton::clicked, this, [this] { bool d = warnDont_->isChecked(); act([d] { if (tw_warn_import) tw_import_answer(1, d); else tw_warn_answer(1, d); }); });
    connect(no, &QPushButton::clicked, this, [this] { bool d = warnDont_->isChecked(); act([d] { if (tw_warn_import) tw_import_answer(0, d); else tw_warn_answer(0, d); }); });
}
void ToolWizardDialog::act(const std::function<void()> &fn) { if (filling_) return; fn(); refresh(true); emit changed(); }
static QByteArray twSig() {
    QByteArray s; s.append((const char *)&tedit, sizeof tedit); s.append((const char *)&tws, sizeof tws);
    int v[13] = { tw_page, tedit_index, tw_warn_row, tw_nsizes, tw_size_pick, tm_lib_tool_edit, cool.open, tw_warn_break, tw_render_imported,
                  tw_warn_import, tw_file_req, tw_level_req, (tw_gaf_err ? 1 : 0) + (tw_gaf_msg ? 2 : 0) };
    s.append((const char *)v, sizeof v); return s;
}
void ToolWizardDialog::refresh(bool force) {
    if (tedit_index < -1) return;
    tedit.has_extras = 1;                              /* as mcamui draw_tool_editor */
    QByteArray s = twSig();
    if (!force && s == sig_) return;
    sig_ = s; filling_ = true;
    setTitle(QString::fromUtf8(tw_title()));
    char cap[96]; tw_caption(cap, sizeof cap); cap_->setText(QString::fromUtf8(cap));
    /* the step list «Current Step:» (edit mode: the type page is removed) */
    for (QWidget *w : side_->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) retireWidget(w);   /* a clicked one may be running its handler (retire.h) */
    label(side_, "Current Step:")->setGeometry(6, 4, 188, 26);
    for (int p = tw_first_page(), y = 32; p < 3; p++, y += 26) {
        auto *l = mk<QPushButton>(side_); l->setText(QString::fromUtf8(TW_TITLES[p])); l->setFlat(true); l->setCheckable(true); l->setChecked(tw_page == p);
        l->setStyleSheet("QPushButton { text-align: left; padding-left: 4px; } QPushButton:checked { background: rgb(51,153,255); color: white; }");
        l->setGeometry(4, y, 192, 24);
        connect(l, &QPushButton::clicked, this, [this, p] { act([p] { tw_goto(p); }); });
    }
    btn_[0]->setEnabled(tw_can_back()); btn_[1]->setEnabled(tw_can_next()); btn_[2]->setEnabled(tw_can_finish());
    buildPage();
    /* ToolWizardWarningView (2.10): StdSizeOverwritingToolGeometry / BreakToolProfileLink */
    bool w = tw_warn_row >= 0 || tw_warn_break || tw_warn_import;
    if (w && !warn_->isVisible()) warnDont_->setChecked(false);
    /* ImportingProfileOverwritingToolParametricData (2.10): its text is the two lines, no «Do you wish to continue?» */
    warnText_->setText(tw_warn_import ? "Do you want to overwrite the existing tool geometry settings " : tw_warn_break ? "Breaking the link to the custom tool geometry source cannot be undone." : "Changing the standard size overwrites tool geometry settings.");
    warnText2_->setText(tw_warn_import ? "with the imported custom profile data?" : "Do you wish to continue?");
    /* the import / export commands' native dialogs (RetrieveCustomProfileFile; SelectLevelDlg) and MessageBoxService.Show: opened after
       this refresh, window-modal and asynchronous (ours: the app's other windows keep running) */
    if (tw_file_req) { tw_file_req = 0; QTimer::singleShot(0, this, [this] { openFileDialog(); }); }
    if (tw_level_req) { tw_level_req = 0; QTimer::singleShot(0, this, [this] { openLevelDialog(); }); }
    if (tw_gaf_msg) {   /* «Exporting tool profile failed.»: title "", OK, the error icon (MessageBoxImage 16) */
        auto *m = new QMessageBox(QMessageBox::Critical, QString(), QString::fromUtf8(tw_gaf_msg), QMessageBox::Ok, this);
        m->setAttribute(Qt::WA_DeleteOnClose); tw_gaf_msg = nullptr; m->open();
    }
    warn_->setVisible(w); if (w) warn_->raise();
    filling_ = false;
}
/* RetrieveCustomProfileFile's file dialog: its native filter and title are NOT DECODED - ours opens .dxf files only (the one type
   ported; FileImportExportStrings «DXF File»), starting at the tool's GeometryFile */
void ToolWizardDialog::openFileDialog() {
    auto *d = new QFileDialog(this, QString(), QFileInfo(QString::fromUtf8(tedit.lib.geom)).absolutePath(), "DXF File (*.dxf)");
    d->setAttribute(Qt::WA_DeleteOnClose); d->setFileMode(QFileDialog::ExistingFile);
    connect(d, &QFileDialog::fileSelected, this, [this](const QString &f) { QByteArray b = f.toUtf8(); act([b] { tw_import_file(b.constData()); }); });
    d->open();
}
/* SelectLevelDlg (SelectLevelViewModel, canAdd true for the export; ApplicationStrings): title «Select Level», the columns «Number»,
   «Level Name», «# Entities», «Level number:» / «Level name:» with their tooltips, OK / Cancel / Help (help id 75010: no help here).
   The first row selected (ListView_OnTargetUpdated); a number that is no level adds a row with an empty, editable name; else the
   selection goes to the closest level (FindClosestLevel); OK enabled with a selection. The BAML layout is NOT DECODED: ours a list
   with the two fields under it */
void ToolWizardDialog::openLevelDialog() {
    auto *d = new QDialog(this); d->setAttribute(Qt::WA_DeleteOnClose); d->setWindowTitle("Select Level");
    auto *v = new QVBoxLayout(d);
    auto *tree = new QTreeWidget(d); tree->setColumnCount(3); tree->setHeaderLabels({ "Number", "Level Name", "# Entities" }); tree->setRootIsDecorated(false);
    static TwLevelRow rows[4096]; int n = tw_level_rows(rows, 4096);
    for (int i = 0; i < n; i++) tree->addTopLevelItem(new QTreeWidgetItem({ QString::number(rows[i].num), QString::fromUtf8(rows[i].name), QString::number(rows[i].nents) }));
    v->addWidget(tree);
    auto *g = new QGridLayout(); v->addLayout(g);
    auto *ln = new QLabel("Level number:", d), *lm = new QLabel("Level name:", d);
    auto *num = new QLineEdit(d), *name = new QLineEdit(d);
    num->setToolTip("Enter the number of an existing level, or a different number to create a new level."); name->setToolTip("Enter the name of the new level.");
    g->addWidget(ln, 0, 0); g->addWidget(num, 0, 1); g->addWidget(lm, 1, 0); g->addWidget(name, 1, 1);
    auto *h = new QHBoxLayout(); v->addLayout(h); h->addStretch();
    auto *ok = new QPushButton("OK", d), *cancel = new QPushButton("Cancel", d), *help = new QPushButton("Help", d); help->setEnabled(false);
    h->addWidget(ok); h->addWidget(cancel); h->addWidget(help);
    auto sync = [tree, num, name, ok] {
        auto *it = tree->currentItem(); ok->setEnabled(it != nullptr);
        if (it) { num->setText(it->text(0)); name->setText(it->text(1)); name->setReadOnly(it->data(0, Qt::UserRole).toInt() != 1); }
    };
    connect(tree, &QTreeWidget::currentItemChanged, d, [sync] { sync(); });
    connect(num, &QLineEdit::editingFinished, d, [tree, num, name, sync] {   /* SelectLevelViewModel: the typed number */
        bool okn = false; int k = num->text().toInt(&okn); if (!okn) return;
        int best = -1; double bd = 1e300;
        for (int i = 0; i < tree->topLevelItemCount(); i++) { int m = tree->topLevelItem(i)->text(0).toInt(); if (m == k) { tree->setCurrentItem(tree->topLevelItem(i)); return; }
                                                              if (std::abs(m - k) < bd) { bd = std::abs(m - k); best = i; } }
        if (k > 0) { auto *it = new QTreeWidgetItem({ QString::number(k), QString(), "0" }); it->setData(0, Qt::UserRole, 1); tree->addTopLevelItem(it); tree->setCurrentItem(it); name->setReadOnly(false); }
        else if (best >= 0) tree->setCurrentItem(tree->topLevelItem(best));
        sync();
    });
    connect(name, &QLineEdit::textEdited, d, [tree](const QString &s) { if (auto *it = tree->currentItem()) if (it->data(0, Qt::UserRole).toInt() == 1) it->setText(1, s); });
    connect(ok, &QPushButton::clicked, d, &QDialog::accept); connect(cancel, &QPushButton::clicked, d, &QDialog::reject);
    connect(d, &QDialog::finished, this, [this, tree](int r) {
        auto *it = tree->currentItem(); int k = r == QDialog::Accepted && it ? it->text(0).toInt() : 0;   /* Cancel: new MastercamLevel() (0) */
        QByteArray nm = it ? it->text(1).toUtf8() : QByteArray();
        act([k, nm] { tw_save_level(k, nm.constData()); });
    });
    if (tree->topLevelItemCount()) tree->setCurrentItem(tree->topLevelItem(0));
    sync(); d->resize(420, 360); d->open();
}
/* the rows of a page into a vertical list (mcamui's nuklear rows: label cell w - 100, a 10 px gap, the 80 px box) */
static QWidget *rowBox(QWidget *parent, QVBoxLayout *v, int h = 22) { auto *r = new QWidget(parent); r->setFixedHeight(h); v->addWidget(r); r->show(); return r; }
void ToolWizardDialog::buildPage() {
    gaf_ = nullptr;                                    /* the preview is rebuilt with the page */
    if (tw_page != 1) loadKey_.clear();                /* the Define view unloaded: its groups start again when it is shown */
    for (QWidget *w : page_->findChildren<QWidget *>(QString(), Qt::FindDirectChildrenOnly)) retireWidget(w);
    ctls_.clear();
    Tool *t = &tedit;
    auto group = [](QWidget *p, QVBoxLayout *v, const char *text) { v->addSpacing(6); auto *l = label(p, QString::fromUtf8(text), HEAD); l->setFixedHeight(20); v->addWidget(l); };
    /* an edit box: commits on Enter / leaving the box (ToolEditBoxConverter 2.5: a plain number >= 0, else the old value stays) */
    auto numBox = [this](QWidget *p, const QString &shown, const QString &key, const std::function<void(double)> &set, bool isInt) {
        auto *e = mk<QLineEdit>(p); e->setText(shown);
        connect(e, &QLineEdit::editingFinished, this, [this, e, set, isInt] {
            if (!e->isModified()) return; e->setModified(false);
            QByteArray b = e->text().toUtf8(); double d; long l;
            if (isInt ? tw_parse_int(b.constData(), &l) : tw_parse_num(b.constData(), &d)) { double v = isInt ? (double)l : d; act([set, v] { set(v); }); }
            else refresh(true);
        });
        ctls_.append({ key, e }); return e;
    };
    auto cell = [](QWidget *row, QWidget *lab, QWidget *box, int w) { lab->setParent(row); lab->setGeometry(0, 0, w - 100, 22); lab->show(); if (box) { box->setParent(row); box->setGeometry(w - 90, 0, 80, 22); box->show(); } };
    if (tw_page == 0) {                                /* Select Tool Type (2.4: ToolTypePageView.GenerateModelList) */
        label(page_, "Select the tool type you wish to create from the list below.")->setGeometry(0, 0, 800, 20);
        auto *box = mk<QFrame>(page_); box->setFrameShape(QFrame::Box); box->setGeometry(0, 24, 800, 400);
        const TwTypeItem *it; int n = tw_type_items(&it); int y = 4;
        static const char *groups[2] = { "Milling", "Holemaking" };
        for (int g = 0; g < 2; g++) {
            label(box, groups[g], HEAD)->setGeometry(6, y, 300, 24); y += 26; int col = 0;
            for (int i = 0; i < n; i++) {
                if (it[i].group != g) continue;
                auto *b = mk<QPushButton>(box); b->setText(QString::fromUtf8(it[i].label)); b->setFlat(true); b->setCheckable(true); b->setChecked(t->type == it[i].type);
                b->setStyleSheet("QPushButton { text-align: left; padding-left: 4px; } QPushButton:checked { background: rgb(51,153,255); color: white; }");
                b->setGeometry(6 + col * 200, y, 196, 26); int ty = it[i].type;
                connect(b, &QPushButton::clicked, this, [this, ty] { act([ty] { tw_pick_type(ty); }); });   /* PreviewSelectedPageChanging */
                ctls_.append({ QString("type:%1").arg(ty), b });
                if (++col == 3) { col = 0; y += 30; }
            }
            if (col) y += 30;
        }
        return;
    }
    if (tw_page == 1) {                                /* Define Tool Geometry (2.5 / 2.6 / 2.5a: toolwiz.c tw_rows, tooldefinepageview.baml) */
        label(page_, "Adjust geometric properties used to define the tool shape.")->setGeometry(0, 0, 800, 20);
        const TwRow *rows; int nr = tw_rows(t->type, &rows);
        /* the view is "loaded" (the page shown, another type, another tool): the groups start expanded (AdvancedExpander.IsExpanded
           default true; the inner AdvancedContent Expander default false) and the views that do (ThreadMillView ... DefineToolPageOnLoaded)
           focus CuttingDiameter - its GotFocus sets VisibleDimensionLine */
        const QString lk = QString("%1/%2/%3").arg(t->type).arg(tedit_index).arg(tm_lib_tool_edit);
        if (lk != loadKey_) {
            loadKey_ = lk; int ng = 0; for (int i = 0; i < nr; i++) ng += rows[i].kind == TWR_GROUP;
            grpOpen_.fill(1, ng); advOpen_.fill(0, ng);
            static const int focusDia[] = { 25, 7, 12, 8, 9, 0, 16, 10, 11, 19, 21, 13, 23, 18, 15, 6, 14, 17, 24 };   /* the views with CuttingDiameter.Focus() on Loaded */
            dimField_ = 0; for (int ty : focusDia) if (ty == t->type) dimField_ = TWF_DIA;
        }
        /* left: ScrollViewer (MaxHeight 400, Padding 0,0,4,0) in the 380 px column (*, 20, 400) */
        auto *sc = mk<QScrollArea>(page_); sc->setGeometry(0, 24, 380, 400); sc->setFrameShape(QFrame::NoFrame); sc->setWidgetResizable(false);
        const int IW = 380 - 21, FW = IW - 4, HW = FW - 4, RW = HW - 16;   /* the content (a vertical scroll bar kept free), a group (Padding 0,0,4,0), its inside (border + 1), a row (margins 8) */
        auto *inner = new QWidget; inner->setFixedWidth(IW); auto *v = new QVBoxLayout(inner); v->setContentsMargins(0, 0, 4, 0); v->setSpacing(0);
        auto cellW = [](QWidget *row, QWidget *lab, QWidget *box, int w, int lw, int bw) { lab->setParent(row); lab->setGeometry(0, 0, lw, 22); lab->show(); if (box) { box->setParent(row); box->setGeometry(w - bw, 0, bw, 22); box->show(); } };
        int corner = tw_corner_index(t), upper = tw_slot_upper_index(t), shank = t->shank_type, tabsel = -1, tabkind = -1;
        int gi = -1; QWidget *gBasic = nullptr, *gAdv = nullptr; QVBoxLayout *vb = nullptr, *va = nullptr;
        bool linkDone = false; QWidget *taperBlk = nullptr;
        auto tabs = [this](QWidget *host, QVBoxLayout *vv, const char *const *lab, const QIcon *icons, const char *const *tips, int n, int cur, const int *en,
                           const QString &key, const std::function<void(int)> &set) {
            auto *r = new QWidget(host); r->setFixedHeight(icons ? 22 : 24); vv->addWidget(r); r->show(); int w = RW / (n > 0 ? n : 1);
            for (int i = 0; i < n; i++) {
                auto *b = mk<QPushButton>(r); b->setCheckable(true); b->setChecked(i == cur); b->setGeometry(i * w, 0, w - (icons ? 0 : 2), icons ? 22 : 24);
                if (icons) { b->setIcon(icons[i]); b->setIconSize(QSize(16, 16)); b->setToolTip(QString::fromUtf8(tips[i])); }
                else b->setText(QString::fromUtf8(lab[i]));
                b->setEnabled(!en || en[i]); connect(b, &QPushButton::clicked, this, [this, i, set] { act([set, i] { set(i); }); });
                ctls_.append({ QString("%1:%2").arg(key).arg(i), b });
            }
            if (icons) vv->addSpacing(4);                /* ButtonTabControl: RowDefinition 4 between the buttons and the tab content */
        };
        for (int i = 0; i < nr; i++) {
            const TwRow *rw = &rows[i];
            if (rw->kind == TWR_GROUP) {                 /* UXSharedResources.AdvancedExpander (themes/advancedexpander.baml) */
                gi++; bool open = gi < grpOpen_.size() ? grpOpen_[gi] : true;
                bool hasAdv = false; for (int j = i + 1; j < nr && rows[j].kind != TWR_GROUP; j++) hasAdv |= rows[j].advanced != 0;
                auto *frame = new QFrame(inner); frame->setObjectName("twgrp"); frame->setStyleSheet("QFrame#twgrp { border: 1px solid #999999; background: #F1F1F1; }");
                auto *fv = new QVBoxLayout(frame); fv->setContentsMargins(1, 1, 1, 1); fv->setSpacing(0);
                auto *hdr = new QWidget(frame); hdr->setFixedHeight(24); fv->addWidget(hdr);
                auto *hl = label(hdr, QString::fromUtf8(rw->label)); hl->setGeometry(4, 0, RW, 24);
                auto *tg = new TwToggle(hdr, false); tg->setGeometry(HW - 3 - 17, 3, 17, 17); tg->setChecked(open); tg->show();
                int g = gi; connect(tg, &QAbstractButton::clicked, this, [this, g](bool on) { if (g < grpOpen_.size()) grpOpen_[g] = on; refresh(true); });
                ctls_.append({ QString("grp:%1").arg(gi), tg });
                gBasic = new QWidget(frame); vb = new QVBoxLayout(gBasic); vb->setContentsMargins(8, 8, 8, 4); vb->setSpacing(4); fv->addWidget(gBasic);
                gBasic->setVisible(open); gAdv = nullptr; va = nullptr;
                if (hasAdv && open) {                    /* the AdvancedContent Expander: a 16 px bar, border-top #CCCCCC, #DEDEDE */
                    auto *bar = new QWidget(frame); bar->setFixedHeight(17); bar->setAutoFillBackground(true); bar->setStyleSheet("background: #DEDEDE; border-top: 1px solid #CCCCCC;");
                    fv->addWidget(bar); bool ao = g < advOpen_.size() && advOpen_[g];
                    auto *at = new TwToggle(bar, true); at->setGeometry(0, 1, HW, 16); at->setChecked(ao); at->setToolTip(ao ? "Hide" : "Show More Options"); at->show();
                    connect(at, &QAbstractButton::clicked, this, [this, g](bool on) { if (g < advOpen_.size()) advOpen_[g] = on; refresh(true); });
                    ctls_.append({ QString("adv:%1").arg(gi), at });
                    gAdv = new QWidget(frame); gAdv->setStyleSheet("background: #DEDEDE;"); va = new QVBoxLayout(gAdv); va->setContentsMargins(8, 4, 8, 4); va->setSpacing(4);
                    fv->addWidget(gAdv); gAdv->setVisible(ao);
                }
                v->addWidget(frame); v->addSpacing(4);  /* Border Margin 0,0,0,4 */
                continue;
            }
            if (!gBasic) continue;
            QWidget *host = rw->advanced && gAdv ? gAdv : gBasic; QVBoxLayout *hv = rw->advanced && va ? va : vb;
            if (rw->advanced && !gAdv) continue;         /* a group collapsed: its rows are not built */
            if (gi >= 0 && gi < grpOpen_.size() && !grpOpen_[gi]) continue;   /* a collapsed group: its rows are not built */
            auto rowBoxIn = [&](int h = 22) { auto *r = new QWidget(host); r->setFixedHeight(h); hv->addWidget(r); r->show(); return r; };
            switch (rw->kind) {
            case TWR_BOX: {
                if (rw->tab >= 0 && rw->tab != tabsel) break;   /* inside a tab that is not selected */
                bool taperTab = tabkind == TWR_SHANK_TABS && rw->tab == 1;   /* noncuttinggeometryview Grid_5: 200 / * / 60 / Auto (LinkedFields 20 px) */
                QWidget *r;
                if (taperTab) {                          /* the two taper rows in one 48 px block: the LinkedFields image spans both */
                    if (!taperBlk) { taperBlk = new QWidget(host); taperBlk->setFixedHeight(48); hv->addWidget(taperBlk); taperBlk->show(); }
                    r = new QWidget(taperBlk); r->setGeometry(0, linkDone ? 26 : 0, RW, 22); r->show();
                } else r = rowBoxIn();
                char shown[48]; tw_format(t, rw->field, shown, sizeof shown);
                QLabel *l = label(r, QString::fromUtf8(rw->field == TWF_THREAD_INFO ? tw_thread_info_label(t) : rw->label));
                const char *fnm = tw_field_name(rw->field);   /* the boxes without a C# Name: f:#FIELD */
                QString key = fnm ? QString("f:%1").arg(QString::fromUtf8(fnm)) : QString("f:#%1").arg(rw->field);
                int bw = taperTab ? 60 : 80, bx = taperTab ? 20 : 0;
                QWidget *box;
                if (!tw_box_enabled(t, rw->field)) { box = label(r, QString::fromUtf8(shown), GREYT); ctls_.append({ key, box }); }
                else { int f = rw->field; box = numBox(r, QString::fromUtf8(shown), key, [f](double d) { tw_set(&tedit, &tws, f, d); }, false);
                       box->setProperty("twfield", f); box->installEventFilter(this); }
                cellW(r, l, nullptr, RW, 200, bw); box->setParent(r); box->setGeometry(RW - bx - bw, 0, bw, 22); box->show();
                if (taperTab && !linkDone) {             /* Image_1 LinkedFields.png, Height 34 Width 20, RowSpan 3, centred */
                    linkDone = true; const QString nm = "#file:uxshared_linkedfields.png";
                    auto *lk = new QLabel(taperBlk); lk->setGeometry(RW - 20, 7, 20, 34);
                    lk->setPixmap(Icons::hasImage(nm) ? Icons::image(nm).scaled(20, 34, Qt::IgnoreAspectRatio, Qt::SmoothTransformation) : twIconLinked(20, 34));
                    lk->show(); ctls_.append({ "linkedfields", lk });
                }
                break; }
            case TWR_CORNER_TABS: { const char *const *lab; int n = tw_corner_items(t->type, &lab);
                tabs(host, hv, lab, nullptr, nullptr, n, corner, nullptr, "corner", [](int k) { tw_set_corner_index(&tedit, &tws, k); }); tabsel = corner; tabkind = TWR_CORNER_TABS; break; }
            case TWR_CORNER_COMBO: { const char *const *lab; int n = tw_corner_items(t->type, &lab);
                auto *r = rowBoxIn(); cellW(r, label(r, QString::fromUtf8(rw->label)), nullptr, RW, RW, 0);
                auto *c = mk<QComboBox>(host); for (int k = 0; k < n; k++) c->addItem(QString::fromUtf8(lab[k])); c->setCurrentIndex(corner); hv->addWidget(c);
                connect(c, QOverload<int>::of(&QComboBox::activated), this, [this](int k) { act([k] { tw_set_corner_index(&tedit, &tws, k); }); });
                ctls_.append({ "corner", c }); tabsel = corner; tabkind = TWR_CORNER_COMBO; break; }
            case TWR_SLOT_CORNERS: {
                auto *cb = mk<QCheckBox>(host); cb->setText("Lock upper and lower corners"); cb->setChecked(tws.lock_corners); hv->addWidget(cb);
                connect(cb, &QCheckBox::toggled, this, [this](bool on) { act([on] { tw_set_lock_corners(&tedit, &tws, on); }); });
                ctls_.append({ "lock", cb });
                const char *const *lab; int n = tw_corner_items(t->type, &lab);
                tabs(host, hv, lab, nullptr, nullptr, n, upper, nullptr, "upper", [](int k) { tw_set_slot_upper_index(&tedit, &tws, k); }); tabsel = upper; tabkind = TWR_SLOT_CORNERS; break; }
            case TWR_THREAD_FORM: { const char *const *shapes; int nsh = tw_thread_form_items(&shapes);   /* threadmillview Grid_1: 130 / * / 150 */
                auto *r = rowBoxIn(); auto *c = mk<QComboBox>(r); for (int k = 0; k < nsh; k++) c->addItem(QString::fromUtf8(shapes[k]));
                c->setCurrentIndex(t->thread_shape >= 0 && t->thread_shape < nsh ? t->thread_shape : 0);
                c->setToolTip("Set the thread form of the threads on the tool.");   /* OverallDimComboBoxThreadShape_ToolTip */
                cellW(r, label(r, QString::fromUtf8(rw->label)), c, RW, 130, 150);
                connect(c, QOverload<int>::of(&QComboBox::activated), this, [this](int k) { act([k] { if (k != tedit.thread_shape) tw_set_thread_form(&tedit, &tws, k); }); });
                ctls_.append({ "thread", c }); break; }
            case TWR_LEFT_HAND: { auto *cb = mk<QCheckBox>(host); cb->setText("Left hand"); cb->setChecked(t->type == 5); hv->addWidget(cb);
                connect(cb, &QCheckBox::toggled, this, [this](bool on) { act([on] { tw_set_left_hand(&tedit, &tws, on); }); });
                ctls_.append({ "lefthand", cb }); break; }
            case TWR_TAP_TIP: { auto *c = mk<QComboBox>(host); c->addItems({ "Plug", "Bottoming" }); c->setCurrentIndex(tw_tap_tip_index(t)); hv->addWidget(c);
                connect(c, QOverload<int>::of(&QComboBox::activated), this, [this](int k) { act([k] { if (k != tw_tap_tip_index(&tedit)) tw_set_tap_tip_index(&tedit, &tws, k); }); });
                ctls_.append({ "taptip", c }); break; }
            case TWR_SHANK_TABS: {                       /* noncuttinggeometryview ButtonTabControl_1: the StraightShank16 / TaperedShank16 /
                                                            ReducedShank16 images, tooltips NonCutGeomButton*_ToolTip */
                static const char *lab[3] = { "Straight Shank", "Tapered Shank", "Reduced Neck Shank" };
                QIcon ic[3]; for (int k = 0; k < 3; k++) ic[k] = twIcon(SHANK_PACK[k], twIconShank(k));
                int en[3] = { 1, tw_shank_possible(t, 1), tw_shank_possible(t, 2) };
                tabs(host, hv, lab, ic, lab, 3, shank, en, "shank", [](int k) { tw_set_shank_style(&tedit, &tws, k); }); tabsel = shank; tabkind = TWR_SHANK_TABS; break; }
            case TWR_STD_SIZES: {                       /* «Standard sizes» (DropdownGridView 2.6.y: core_ui tw_std_*) */
                tw_std_refresh(t);
                if (tw_nsizes <= 0) { auto *l = label(host, "(no catalog: DatabaseCatalog.tooldb not found)", GREYT); l->setFixedHeight(22); hv->addWidget(l); break; }
                auto *c = mk<QComboBox>(host); c->addItem(QString::fromUtf8(tw_std_prompt(t)));
                /* the popup scrolls after 15 rows (ours, the user's request: the DropdownGridView's height is NOT DECODED);
                   combobox-popup 0 = a list popup, so styles that show every row honour maxVisibleItems */
                c->setStyleSheet("QComboBox { combobox-popup: 0; }"); c->setMaxVisibleItems(15);
                for (int k = 0; k < tw_nsizes; k++) { char row[160]; tw_std_row_text(t, k, row, sizeof row); c->addItem(QString::fromUtf8(row)); }
                hv->addWidget(c);
                connect(c, QOverload<int>::of(&QComboBox::activated), this, [this](int k) { if (k >= 1) act([k] { tw_std_choose(k - 1); }); });
                ctls_.append({ "std", c }); break; }
            }
        }
        v->addStretch(1);
        inner->resize(IW, inner->sizeHint().height()); sc->setWidget(inner);
        /* right: GAFControl - Border #999, rows 30 (the toolbar, #F7F7F7, bottom border #999) and 370 (GAFControl3DView) */
        auto *gf = mk<QFrame>(page_); gf->setGeometry(400, 24, 402, 402); gf->setObjectName("twgaf"); gf->setStyleSheet("QFrame#twgaf { border: 1px solid #999999; }");
        auto *tb = new QFrame(gf); tb->setGeometry(1, 1, 400, 30); tb->setObjectName("twgaftb"); tb->setStyleSheet("QFrame#twgaftb { background: #F7F7F7; border: none; border-bottom: 1px solid #999999; }"); tb->show();
        int x = 0;
        for (int c = TWG_LEVEL; c <= TWG_RESET; c++) {   /* Ribbon Buttons, VariantSize Small, Margin 4 */
            auto *b = new QToolButton(tb); b->setAutoRaise(true); b->setIcon(twIcon(TWG_PACK[c], twIconGaf(c))); b->setIconSize(QSize(16, 16));
            b->setGeometry(x + 4, 4, 22, 22); x += 30; b->show();
            QString tip = QString::fromUtf8(TW_GAF_TIPS[c]);
            if (!tw_gaf_ported(c)) tip += "\n(NOT PORTED: needs Mastercam's native profile import / export - formats/toolmanager_ui.md 2.5a)";
            b->setToolTip(tip); b->setEnabled(tw_gaf_enabled(t, c));
            connect(b, &QToolButton::clicked, this, [this, c] { act([c] { tw_gaf_click(c); }); });
            ctls_.append({ QString("gaf:%1").arg(c), b });
        }
        {   /* SplitButton_1: ImageRenderMastercamTool16, Command RenderMastercamToolCommand, menu Render Mastercam Tool / Render Imported Tool */
            auto *sb = new QToolButton(tb); sb->setAutoRaise(true); sb->setIcon(twIcon(TWG_PACK[TWG_RENDER], twIconGaf(TWG_RENDER))); sb->setIconSize(QSize(16, 16));
            sb->setPopupMode(QToolButton::MenuButtonPopup); sb->setGeometry(x + 4, 4, 34, 22); sb->show();
            sb->setToolTip(QString::fromUtf8(TW_GAF_TIPS[TWG_RENDER])); sb->setEnabled(tw_gaf_enabled(t, TWG_RENDER));
            auto *m = new QMenu(sb);
            for (int c : { TWG_RENDER_MC, TWG_RENDER_IMP }) {
                QAction *a = m->addAction(twIcon(TWG_PACK[c], twIconGaf(c)), QString::fromUtf8(TW_GAF_TIPS[c])); a->setToolTip(QString::fromUtf8(TW_GAF_TIPS[c]));
                a->setEnabled(tw_gaf_enabled(t, c)); connect(a, &QAction::triggered, this, [this, c] { act([c] { tw_gaf_click(c); }); });
            }
            sb->setMenu(m);
            connect(sb, &QToolButton::clicked, this, [this] { act([] { tw_gaf_click(TWG_RENDER); }); });
            ctls_.append({ QString("gaf:%1").arg(TWG_RENDER), sb });
        }
        auto *scb = mk<QCheckBox>(tb); scb->setText("Scalable"); scb->adjustSize(); scb->move(400 - 5 - scb->width(), (30 - scb->height()) / 2);   /* Margin 0,0,5,0, right */
        scb->setChecked(t->lib.is_scalable); scb->setEnabled(tw_gaf_enabled(t, TWG_SCALABLE));
        connect(scb, &QCheckBox::toggled, this, [this](bool on) { act([on] { if ((tedit.lib.is_scalable != 0) != on) tw_gaf_click(TWG_SCALABLE); }); });
        ctls_.append({ QString("gaf:%1").arg(TWG_SCALABLE), scb });
        auto *pv = new GafView(gf, this); pv->setGeometry(1, 31, 400, 370); pv->show(); gaf_ = pv;
        return;
    }
    /* Finalize Properties (2.9: core_ui tw_prop_rows, the Operation column 400 px and General + the type panel 350 px) */
    label(page_, "Adjust any miscellaneous properties before finalizing tool creation.")->setGeometry(0, 0, 800, 20);
    QScrollArea *sc[2]; QVBoxLayout *v[2]; QWidget *in[2];
    for (int k = 0; k < 2; k++) {
        sc[k] = mk<QScrollArea>(page_); sc[k]->setGeometry(k ? 420 : 0, 24, k ? 350 : 400, 400); sc[k]->setFrameShape(QFrame::NoFrame); sc[k]->setWidgetResizable(true);
        in[k] = new QWidget; v[k] = new QVBoxLayout(in[k]); v[k]->setContentsMargins(0, 0, 4, 0); v[k]->setSpacing(4);
    }
    TwPRow pr[64]; int n = tw_prop_rows(t, pr, 64);
    for (int k = 0; k < n; k++) {
        const TwPRow &r = pr[k]; int c = r.col, w = c ? 310 : 360; QWidget *inn = in[c]; QVBoxLayout *vv = v[c];
        QString key = QString("p:%1").arg(r.id); int id = r.id;
        switch (r.kind) {
        case TWP_GROUP: group(inn, vv, r.label); break;
        case TWP_INT: case TWP_NUM: { auto *row = rowBox(inn, vv); char b[48]; tw_prop_text(t, id, r.kind == TWP_INT, b, sizeof b);
            cell(row, label(row, QString::fromUtf8(r.label)), numBox(row, QString::fromUtf8(b), key, [id](double d) { tw_prop_set(&tedit, id, d); }, r.kind == TWP_INT), w); break; }
        case TWP_COMBO: { const char *const *items; int cur, m = tw_prop_combo(t, id, &items, &cur);
            auto *row = rowBox(inn, vv); cell(row, label(row, QString::fromUtf8(r.label)), nullptr, w);
            if (m <= 0 && id == 131) { auto *l = label(inn, t->mat_name[0] ? QString::fromUtf8(t->mat_name) : QString("(DatabaseCatalog.tooldb not found)")); vv->addWidget(l); break; }
            auto *cb = mk<QComboBox>(inn); for (int q = 0; q < m; q++) cb->addItem(QString::fromUtf8(items[q])); cb->setCurrentIndex(cur < 0 ? (id == 138 ? -1 : 0) : cur); vv->addWidget(cb);   /* 138: no TlManufacturerID item = no selection */
            connect(cb, QOverload<int>::of(&QComboBox::activated), this, [this, id](int q) { act([id, q] { tw_prop_set_combo(&tedit, id, q); }); });
            ctls_.append({ key, cb }); break; }
        case TWP_TEXT: { auto *row = rowBox(inn, vv); auto *l = label(row, QString::fromUtf8(r.label)); l->setGeometry(0, 0, 140, 22);
            size_t cap; char *s = tw_prop_str(t, id, &cap); auto *e = mk<QLineEdit>(row); e->setText(QString::fromUtf8(s)); e->setGeometry(144, 0, 180, 22); e->setMaxLength((int)cap - 1);
            connect(e, &QLineEdit::editingFinished, this, [this, e, id] { if (!e->isModified()) return; e->setModified(false); QByteArray b = e->text().toUtf8(); act([b, id] { tw_prop_set_str(&tedit, id, b.constData()); }); });
            ctls_.append({ key, e }); break; }
        case TWP_BUTTON: { auto *row = rowBox(inn, vv, 23); auto *b = mk<QPushButton>(row); b->setText(QString::fromUtf8(r.label)); b->setGeometry(0, 0, 75, 23);
            if (r.tip) b->setToolTip(QString::fromUtf8(r.tip));
            connect(b, &QPushButton::clicked, this, [this] { act([] { coolant_dlg_open(&tedit); }); });   /* EditCoolantCommand */
            ctls_.append({ key, b }); break; }
        case TWP_CHECK: {
            if (id == 136) break;                      /* with Rough Tool on one row */
            auto *row = rowBox(inn, vv);
            for (int q = 0; q < (id == 135 ? 2 : 1); q++) {
                int cid = id + q; auto *cb = mk<QCheckBox>(row); cb->setText(QString::fromUtf8(q ? "Finish Tool" : r.label)); cb->setChecked(tw_prop_check(t, cid)); cb->setGeometry(q * (w / 2), 0, w / 2, 22);
                if (r.tip) cb->setToolTip(QString::fromUtf8(r.tip));
                connect(cb, &QCheckBox::toggled, this, [this, cid](bool on) { act([cid, on] { tw_prop_set_check(&tedit, cid, on); }); });
                ctls_.append({ QString("p:%1").arg(cid), cb });
            }
            break; }
        }
    }
    for (int k = 0; k < 2; k++) { v[k]->addStretch(1); sc[k]->setWidget(in[k]); }
}
/* a box focused (WizardEditBoxBehavior.OnEditBoxGotFocus): VisibleDimensionLine = its DimensionType, the preview redrawn */
bool ToolWizardDialog::eventFilter(QObject *o, QEvent *e) {
    if (e->type() == QEvent::FocusIn && o->property("twfield").isValid()) { dimField_ = o->property("twfield").toInt(); if (gaf_) gaf_->update(); }
    return FloatDlg::eventFilter(o, e);
}
void ToolWizardDialog::dump(bool gaf) const {
    printf("    twdlg \"%s\" caption \"%s\" back %d next %d finish %d warn %d\n", windowTitle().toUtf8().constData(), cap_->text().toUtf8().constData(),
           btn_[0]->isEnabled(), btn_[1]->isEnabled(), btn_[2]->isEnabled(), warn_->isVisible());
    for (const auto &c : ctls_) {
        QString v;
        if (auto *le = qobject_cast<QLineEdit *>(c.w)) v = le->text();
        else if (auto *b = qobject_cast<QAbstractButton *>(c.w)) v = b->isCheckable() ? QString::number(b->isChecked()) : b->text();
        else if (auto *co = qobject_cast<QComboBox *>(c.w)) v = co->currentText();
        else if (auto *l = qobject_cast<QLabel *>(c.w)) v = l->pixmap().isNull() ? l->text() + " (grey)" : QString("(image %1x%2)").arg(l->width()).arg(l->height());
        QString tip = c.w->toolTip().section('\n', 0, 0);
        if (auto *tb = qobject_cast<QToolButton *>(c.w); tb && tb->menu())
            for (QAction *a : tb->menu()->actions()) tip += QString(" | menu \"%1\"%2").arg(a->text(), a->isEnabled() ? "" : " (off)");
        printf("      twctl %s = %s%s%s\n", c.key.toUtf8().constData(), v.toUtf8().constData(), c.w->isEnabled() ? "" : " (off)",
               tip.isEmpty() ? "" : QString(" tip \"%1\"").arg(tip).toUtf8().constData());
    }
    if (tw_page == 1) {                                /* the preview: the focused box's dimension (tw_dim_line) */
        const Tool *t = &tedit; TpParams p; tp_params_from_tool(t, &p); static TpSeg seg[2048]; int ns = 0; TwDim d; memset(&d, 0, sizeof d);
        int dim = tw_dim_type(t->type, dimField_);
        if (tp_build(&p, seg, 2048, &ns) == TP_OK && dim) tw_dim_line(t, dim, seg, ns, &d);
        printf("      twpreview dim field %d type %d kind %d (%.6g, %.6g) (%.6g, %.6g) c (%.6g, %.6g) off %d len %d mode %d\n",
               dimField_, dim, d.kind, d.x1, d.y1, d.x2, d.y2, d.cx, d.cy, d.offset, d.length, d.mode);
    }
    if (gaf && tw_page == 1 && gaf_) {                 /* twdlg:gaf - the preview's scale bar and backdrop as last painted */
        auto *v = static_cast<GafView *>(gaf_); v->repaint();
        printf("      twpreview scale ppu %.6g \"%s\" \"%s\" %s backdrop %s %dx%d\n", v->ppu, v->scaleNum.toUtf8().constData(), v->scaleUnits.toUtf8().constData(),
               v->scaleBlack ? "black" : "white", v->wmPack ? "pack" : "ours", v->wmCols, v->wmRows);
    }
}
bool ToolWizardDialog::testSet(const QString &key, const QString &v) {
    static const char *bt[5] = { "back", "next", "finish", "cancel", "help" };
    for (int k = 0; k < 5; k++) if (key == bt[k]) { if (!btn_[k]->isEnabled()) return false; btn_[k]->click(); return true; }
    if (key == "warn") { if (!warn_->isVisible()) return false; if (v.startsWith('d')) warnDont_->setChecked(true);
        for (auto *b : warn_->findChildren<QPushButton *>()) if (b->text() == (v.endsWith('Y') ? "Yes" : "No")) { b->click(); return true; } return false; }
    if (key == "focus") {                              /* the box of field V (TWF_*) focused (tests: offscreen windows get no focus events) */
        for (const auto &c : ctls_) if (c.w->property("twfield").toInt() == v.toInt() && v.toInt() > 0) { c.w->setFocus(); dimField_ = v.toInt(); if (gaf_) gaf_->update(); return true; }
        return false;
    }
    if (key.startsWith("gafmenu:")) {                  /* the render split button's menu item TWG_RENDER_MC / TWG_RENDER_IMP */
        int c = key.mid(8).toInt();
        for (const auto &x : ctls_) if (x.key == QString("gaf:%1").arg(TWG_RENDER)) if (auto *tb = qobject_cast<QToolButton *>(x.w); tb && tb->menu())
            for (QAction *a : tb->menu()->actions()) if (a->text() == QString::fromUtf8(TW_GAF_TIPS[c]) && a->isEnabled()) { a->trigger(); return true; }
        return false;
    }
    if (key == "step") { int p = v.toInt(); for (auto *b : side_->findChildren<QPushButton *>()) if (b->text() == QString::fromUtf8(TW_TITLES[p < 0 || p > 2 ? 0 : p])) { b->click(); return true; } return false; }
    for (const auto &c : ctls_) if (c.key == key && c.w->isEnabled()) {
        if (auto *le = qobject_cast<QLineEdit *>(c.w)) { le->setText(v); le->setModified(true); emit le->editingFinished(); return true; }
        if (auto *co = qobject_cast<QComboBox *>(c.w)) { co->setCurrentIndex(v.toInt()); emit co->activated(v.toInt()); return true; }
        if (auto *b = qobject_cast<QAbstractButton *>(c.w)) { if (qobject_cast<QCheckBox *>(b)) b->setChecked(v.toInt() != 0); else b->click(); return true; }
    }
    return false;
}

/* ------------------------------------------------------------------------------------------------ CoolantDialog */
/* CoolantView (2.12a; model core_ui cool_*): "Standard Coolant" Flood / Mist / Thru-tool On / Off combos (one On at a time:
   OldStyleFloodEnabled ...), "Custom Coolant" rows greyed (not kept by this program's tool record), Help greyed, OK, Cancel;
   rows 25 high 5 apart, columns 20 / 170 / 120 / 20 / 120 as mcamui draw_coolant_dialog */
CoolantDialog::CoolantDialog(QWidget *parent) : FloatDlg("Coolant", parent) {
    setClosable(false); setObjectName("coolant");
    int w = 20 + 150 + 20 + 120 + 20 + 120 + 20 + 30, h = 2 * 31 + 13 * 30 + 15 + 28 + 24;
    setBodySize(QSize(w, h));
    QWidget *b = body(); int y = 6;
    auto head = [b, w](int y, const char *t) { auto *l = label(b, t); l->setGeometry(8, y, 200, 26); auto *ln = mk<QFrame>(b); ln->setFrameShape(QFrame::HLine);
        ln->setGeometry(8 + l->fontMetrics().horizontalAdvance(t) + 8, y + 13, w - 24 - l->fontMetrics().horizontalAdvance(t), 1); ln->setStyleSheet("color: rgb(102,102,102);"); };
    head(y, "Standard Coolant"); y += 31;
    for (int i = 0; i < 3; i++, y += 30) {
        label(b, COOL_NAMES[i])->setGeometry(28, y, 170, 25);
        std_[i] = mk<QComboBox>(b); std_[i]->addItem(COOL_ONOFF[0]); std_[i]->addItem(COOL_ONOFF[1]); std_[i]->setGeometry(198, y, 120, 22);
        connect(std_[i], QOverload<int>::of(&QComboBox::activated), this, [this, i](int k) { if (!filling_) { cool_set(i, k); refresh(); } });
    }
    y += 10; head(y, "Custom Coolant"); y += 31;
    for (int i = 0; i < 10; i++, y += 30) {
        label(b, COOL_CNAMES[i])->setGeometry(28, y, 170, 25);
        for (int q = 0; q < 2; q++) { auto *c = mk<QComboBox>(b); c->setGeometry(198 + q * 140, y, 120, 22); c->setEnabled(false); }   /* NOT DONE (greyed) */
    }
    auto *help = mk<QPushButton>(b); help->setText("Help"); help->setGeometry(8, y + 4, 72, 23); help->setEnabled(false);
    ok_ = mk<QPushButton>(b); ok_->setText("OK"); ok_->setGeometry(w - 72 * 2 - 16, y + 4, 72, 23);
    cancel_ = mk<QPushButton>(b); cancel_->setText("Cancel"); cancel_->setGeometry(w - 72 - 8, y + 4, 72, 23);
    connect(ok_, &QPushButton::clicked, this, [this] { cool_ok(); emit closed(); });
    connect(cancel_, &QPushButton::clicked, this, [this] { cool_cancel(); emit closed(); });   /* CoolantView Cancel: IsCancel = True */
}
void CoolantDialog::refresh() {
    filling_ = true;
    for (int i = 0; i < 3; i++) { std_[i]->setCurrentIndex(cool_idx(i)); std_[i]->setEnabled(cool_enabled(i)); }
    filling_ = false;
}
void CoolantDialog::dump() const {
    printf("    cooldlg");
    for (int i = 0; i < 3; i++) printf(" %s=%s%s", COOL_NAMES[i], std_[i]->currentText().toUtf8().constData(), std_[i]->isEnabled() ? "" : "(grey)");
    printf(" style %d\n", cool.style);
}
bool CoolantDialog::testSet(const QString &key, const QString &v) {
    if (key == "ok") { ok_->click(); return true; }
    if (key == "cancel") { cancel_->click(); return true; }
    int i = key.toInt(); if (i < 0 || i > 2 || !std_[i]->isEnabled()) return false;
    std_[i]->setCurrentIndex(v.toInt()); emit std_[i]->activated(v.toInt()); return true;
}
