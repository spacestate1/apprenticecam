// opdiagram - the toolpath dialog's pictures with no asset pack, drawn from the op's live values (see opdiagram.h).
#include "opdiagram.h"
#include "core_ui/core_ui.h"
#include <QWidget>
#include <QPointer>
#include <QPainter>
#include <QPainterPath>
#include <QLinearGradient>
#include <QCoreApplication>
#include <QImage>
#include <QRegularExpression>
#include <QList>
#include <cmath>
#include <algorithm>

namespace {

enum Kind { K_NONE, K_LINK, K_DEPTH, K_LEAD, K_MULTI, K_TABS, K_STOCK, K_COMP, K_DIR, K_PKROUGH, K_PKFIN, K_FACE, K_DRILL,
            K_TIP, K_SLOT, K_HELIX, K_TMCUT, K_TMLEAD, K_TMMULTI, K_PTTYPE };

// which diagram goes where a page asks for mcmillres picture ID (cui_opdlg.c pp_page_pic / pf_pic name them)
Kind kindOf(const QString &file) {
    static const QRegularExpression re("^mcmillres_(?:BMP|BMPK|PNG)_(\\d+)\\.png$");
    auto m = re.match(file); if (!m.hasMatch()) return K_NONE;
    const int id = m.captured(1).toInt();
    if (id == 25741 || id == 25782) return K_LINK;
    if (id >= 25704 && id <= 25711) return K_DEPTH;
    if (id == 25657 || id == 25658 || id == 25659 || id == 25664) return K_LEAD;
    if (id == 25909 || id == 25910) return K_MULTI;
    if (id == 25758 || id == 25764 || id == 25769 || id == 25775) return K_TABS;
    if ((id >= 25744 && id <= 25747) || (id >= 25947 && id <= 25949)) return K_STOCK;
    if (id == 178 || id == 181 || id == 188) return K_COMP;
    if (id == 25742 || id == 25743) return K_DIR;
    if (id == 25838 || id == 25839) return K_PKROUGH;
    if (id == 25817) return K_PKFIN;
    if (id >= 25753 && id <= 25756) return K_FACE;
    if (id >= 25802 && id <= 25810) return K_DRILL;
    if (id == 25811) return K_TIP;
    if (id == 25783 || id == 25784) return K_SLOT;
    if (id == 25879) return K_HELIX;
    // Thread Mill (threadmill-ui3): the pictures its pages switch by the focused control (core_ui cui_opdlg.c pf_tmc_pic / pf_tml_pic /
    // pf_tmm_pic, from the 2824 / 2969 / 2825 message maps) - Cut 0x651f..0x6527, Lead In/Out 0x652a..0x652f, Multi Passes 0x6484..0x648c;
    // Linking 2837: 0x6530 (HSTThreadmillLinkPage InitPage FUN_1801938e0)
    if (id >= 25887 && id <= 25895) return K_TMCUT;
    if (id >= 25898 && id <= 25903) return K_TMLEAD;
    if (id >= 25732 && id <= 25740) return K_TMMULTI;
    if (id == 25904) return K_LINK;
    // the point-based Toolpath Type page 2800's example picture (core_ui pp_page_pic, UpdateExampleBitmap FUN_180187920): 0x654e..0x6552
    // Drill / Circle Mill / Point / Helix Bore / Thread Mill
    if (id >= 25934 && id <= 25938) return K_PTTYPE;
    return K_NONE;
}

// ---- style
const QColor INK(55, 71, 79), RAPID(224, 123, 0), FEED(30, 158, 85), FIN(122, 72, 170), LEVEL(140, 140, 140),
             OUTL(46, 64, 87), HATCH(143, 166, 189), STOCKC(232, 168, 40), NEGC(205, 50, 50), STEEL1(236, 238, 240),
             STEEL2(150, 156, 162);

QPen pen1(const QColor &c, Qt::PenStyle st = Qt::SolidLine) {
    QPen p(c, 1.0, st); p.setCosmetic(true); p.setCapStyle(Qt::FlatCap); p.setJoinStyle(Qt::RoundJoin);
    if (st == Qt::DashLine) p.setDashPattern({ 4, 3 });
    return p;
}

// material: a gradient, 45 degree hatching, a 1 px outline
void material(QPainter &g, const QPainterPath &path) {
    QRectF b = path.boundingRect();
    QLinearGradient gr(b.topLeft(), b.bottomLeft()); gr.setColorAt(0, QColor(220, 230, 240)); gr.setColorAt(1, QColor(175, 194, 214));
    g.fillPath(path, gr);
    g.save(); g.setClipPath(path); g.setPen(pen1(HATCH));
    for (double x = b.left() - b.height(); x < b.right(); x += 7) g.drawLine(QPointF(x, b.bottom()), QPointF(x + b.height(), b.top()));
    g.restore();
    g.setPen(pen1(OUTL)); g.setBrush(Qt::NoBrush); g.drawPath(path);
}
QPainterPath poly(std::initializer_list<QPointF> pts) { QPainterPath p; bool f = true; for (auto q : pts) { if (f) p.moveTo(q), f = false; else p.lineTo(q); } p.closeSubpath(); return p; }

// a fine open chevron at TIP pointing along FROM -> TIP
void chevron(QPainter &g, QPointF from, QPointF tip, const QColor &c) {
    QPointF d = tip - from; double l = std::hypot(d.x(), d.y()); if (l < 1e-6) return;
    d /= l; QPointF n(-d.y(), d.x()); const double L = 5, W = 3;
    g.setPen(pen1(c)); g.drawLine(tip, tip - d * L + n * W); g.drawLine(tip, tip - d * L - n * W);
}
// a move with its chevron at the end
void stroke(QPainter &g, QPointF a, QPointF b, const QColor &c, bool rapid) {
    g.setPen(pen1(c, rapid ? Qt::DashLine : Qt::SolidLine)); g.drawLine(a, b); chevron(g, a, b, c);
}
// a path (polyline) with a chevron on its last segment
void movePath(QPainter &g, const QPainterPath &p, const QColor &c, bool rapid = false) {
    g.setPen(pen1(c, rapid ? Qt::DashLine : Qt::SolidLine)); g.setBrush(Qt::NoBrush); g.drawPath(p);
    const double t1 = p.percentAtLength(std::max(0.0, p.length() - 6));
    chevron(g, p.pointAtPercent(t1), p.pointAtPercent(1.0), c);
}
// a dimension: a thin line with a tick at each end and text beside it
void dim(QPainter &g, QPointF a, QPointF b, const QString &t, bool textLeft = false) {
    g.setPen(pen1(INK)); g.drawLine(a, b);
    QPointF d = b - a; double l = std::hypot(d.x(), d.y()); if (l < 1e-6) return; d /= l; QPointF n(-d.y(), d.x());
    g.drawLine(a - n * 3, a + n * 3); g.drawLine(b - n * 3, b + n * 3);
    if (t.isEmpty()) return;
    QPointF m = (a + b) / 2; QFontMetricsF fm(g.font()); double tw = fm.horizontalAdvance(t);
    QPointF at = std::fabs(d.x()) > std::fabs(d.y()) ? QPointF(m.x() - tw / 2, m.y() - 3)
                                                     : QPointF(textLeft ? m.x() - tw - 4 : m.x() + 4, m.y() + fm.ascent() / 2 - 1);
    g.drawText(at, t);
}
void text(QPainter &g, QPointF at, const QString &t, const QColor &c = INK) { g.setPen(c); g.drawText(at, t); }

// a vector end mill: shank + fluted body, tip at TIP, body width W, total height H
void endmill(QPainter &g, QPointF tip, double W, double H) {
    QRectF body(tip.x() - W / 2, tip.y() - H * 0.55, W, H * 0.55), shank(tip.x() - W * 0.42, tip.y() - H, W * 0.84, H * 0.45);
    QLinearGradient gr(body.topLeft(), body.topRight()); gr.setColorAt(0, STEEL2); gr.setColorAt(0.45, STEEL1); gr.setColorAt(1, STEEL2);
    g.setPen(pen1(OUTL)); g.setBrush(gr); g.drawRect(shank); g.drawRect(body); g.setBrush(Qt::NoBrush);
    g.save(); g.setClipRect(body); g.setPen(pen1(QColor(110, 116, 122)));
    for (double y = body.top() - W; y < body.bottom() + W; y += W * 0.55) g.drawLine(QPointF(body.left(), y + W * 0.5), QPointF(body.right(), y));
    g.restore();
}
// a vector drill: tip at TIP with point angle ANG (deg)
void drill(QPainter &g, QPointF tip, double W, double H, double ang) {
    double th = (W / 2) / std::tan(std::max(30.0, std::min(170.0, ang)) * M_PI / 360);
    QPainterPath p = poly({ QPointF(tip.x() - W / 2, tip.y() - H), QPointF(tip.x() + W / 2, tip.y() - H), QPointF(tip.x() + W / 2, tip.y() - th),
                            tip, QPointF(tip.x() - W / 2, tip.y() - th) });
    QLinearGradient gr(QPointF(tip.x() - W / 2, 0), QPointF(tip.x() + W / 2, 0)); gr.setColorAt(0, STEEL2); gr.setColorAt(0.45, STEEL1); gr.setColorAt(1, STEEL2);
    g.setPen(pen1(OUTL)); g.setBrush(gr); g.drawPath(p); g.setBrush(Qt::NoBrush);
    g.save(); g.setClipPath(p); g.setPen(pen1(QColor(110, 116, 122)));
    for (double y = tip.y() - H - W; y < tip.y(); y += W * 0.6) g.drawLine(QPointF(tip.x() - W / 2, y + W * 0.55), QPointF(tip.x() + W / 2, y));
    g.restore();
}
// a tool seen from above: a circle
void toolTop(QPainter &g, QPointF c, double r) {
    QRadialGradient gr(c - QPointF(r * 0.3, r * 0.3), r * 1.2); gr.setColorAt(0, STEEL1); gr.setColorAt(1, STEEL2);
    g.setPen(pen1(OUTL)); g.setBrush(gr); g.drawEllipse(c, r, r); g.setBrush(Qt::NoBrush);
}
QString num(double v) { QString s = QString::number(v, 'f', 3); while (s.contains('.') && (s.endsWith('0') || s.endsWith('.'))) s.chop(1); return s; }

class Diagram;
QList<QPointer<QWidget>> &all() { static QList<QPointer<QWidget>> l; return l; }

class Diagram : public QWidget {
public:
    Diagram(QWidget *parent, const QRect &r, Kind k, int id) : QWidget(parent), k_(k), id_(id) {
        setGeometry(r); setAttribute(Qt::WA_TransparentForMouseEvents);
        if (k == K_LINK && id != 25782 && id != 25904) loadPhoto();
        QFont f = font(); f.setPixelSize(9); setFont(f);
        all().append(this); show();
    }
    void setRow(int i, QWidget *w) { if (i >= 0 && i < 5) rows_[i] = w; update(); }
protected:
    void paintEvent(QPaintEvent *) override {
        QPainter g(this); g.setRenderHint(QPainter::Antialiasing); g.setFont(font());
        const CamParams &p = pending.p; const double W = width(), H = height();
        switch (k_) {
        case K_LINK: link(g, p, W, H); break;
        case K_DEPTH: depth(g, p, W, H); break;
        case K_LEAD: lead(g, p, W, H); break;
        case K_MULTI: multi(g, p, W, H); break;
        case K_TABS: tabs(g, p, W, H); break;
        case K_STOCK: stock(g, p, W, H); break;
        case K_COMP: comp(g, p, W, H); break;
        case K_DIR: dir(g, W, H); break;
        case K_PKROUGH: pkrough(g, p, W, H); break;
        case K_PKFIN: pkfin(g, p, W, H); break;
        case K_FACE: face(g, p, W, H); break;
        case K_DRILL: drillcyc(g, p, W, H); break;
        case K_TIP: tip(g, p, W, H); break;
        case K_SLOT: slot(g, p, W, H); break;
        case K_HELIX: helix(g, p, W, H); break;
        case K_TMCUT: tmcut(g, p, W, H); break;
        case K_TMLEAD: tmlead(g, p, W, H); break;
        case K_TMMULTI: tmmulti(g, p, W, H); break;
        case K_PTTYPE: pttype(g, W, H); break;
        default: break;
        }
    }
private:
    Kind k_; int id_; QImage photo_; int tipY_ = -1; double axisX_ = 0; QPointer<QWidget> rows_[5];
    // the value control ID of the shown page holds (its edits included; formats/opdlg_fields.tsv), else D (the op's own)
    static double V(int id, double d) { double v; return pf_shown_value(id, &v) ? v : d; }

    void loadPhoto() {
        photo_ = QImage(QCoreApplication::applicationDirPath() + "/images/linking_holder.png");
        if (photo_.isNull()) return;
        photo_ = photo_.convertToFormat(QImage::Format_ARGB32);
        for (int y = photo_.height() - 1; y >= 0 && tipY_ < 0; y--)
            for (int x = 0; x < photo_.width(); x++) if (qAlpha(photo_.pixel(x, y)) > 128) { tipY_ = y; break; }
        int y = std::max(0, tipY_ - 6), x0 = -1, x1 = -1;
        for (int x = 0; x < photo_.width(); x++) if (qAlpha(photo_.pixel(x, y)) > 128) { if (x0 < 0) x0 = x; x1 = x; }
        axisX_ = x0 < 0 ? photo_.width() / 2.0 : (x0 + x1) / 2.0;
    }

    // ---- Linking: schematic levels, the tool, the moves, leaders to tags beside each row (live row positions)
    void link(QPainter &g, const CamParams &p, double W, double H) {
        if (id_ == 25904) { tmlink(g, p, W, H); return; }
        const bool dr = id_ == 25782 || p.type == CAM_DRILL;
        const double kx = W / 183.0, ky = H / 453.0;
        auto P = [&](double x, double y) { return QPointF(x * kx, y * ky); };
        const double LV[5] = { 196, 236, 272, 328, 396 };
        const double COL[5] = { 140, 146, 152, 158, 164 };
        const char *TAG[5] = { "C", "R", "F", "T", "D" };
        if (dr) {   // a drilled hole
            material(g, poly({ P(4, 328), P(58, 328), P(58, 396), P(84, 396), P(84, 328), P(132, 328), P(132, 434), P(4, 434) }));
            drill(g, P(71, LV[0]), 20 * kx, 150 * ky, p.tip_angle > 0 ? p.tip_angle : 118);
        } else {
            material(g, poly({ P(4, 328), P(30, 328), P(30, 396), P(112, 396), P(112, 328), P(132, 328), P(132, 434), P(4, 434) }));
            const double top = 12;
            if (!photo_.isNull() && tipY_ > 0) {
                double s = (LV[0] - top) * ky / tipY_;
                g.setRenderHint(QPainter::SmoothPixmapTransform);
                g.drawImage(QRectF(71 * kx - axisX_ * s, top * ky, photo_.width() * s, tipY_ * s), photo_, QRectF(0, 0, photo_.width(), tipY_));
            } else endmill(g, P(71, LV[0]), 18 * kx, 150 * ky);
        }
        const double LX0[5] = { 34, 34, 34, 132, dr ? 84.0 : 112.0 };
        for (int i = 0; i < 5; i++) {
            if (dr && i == 2) continue;                             // drilling: no feed plane row (lk_rows)
            g.setPen(pen1(LEVEL, Qt::DotLine)); g.drawLine(P(LX0[i], LV[i]), P(COL[i], LV[i]));
        }
        if (dr) {
            stroke(g, P(64, LV[0] + 2), P(64, LV[1] - 1), RAPID, true); stroke(g, P(64, LV[1] + 1), P(64, LV[4] - 1), FEED, false);
            stroke(g, P(78, LV[4] - 1), P(78, LV[1] + 1), RAPID, true);
        } else {
            stroke(g, P(62, LV[0] + 2), P(62, LV[2] - 1), RAPID, true); stroke(g, P(62, LV[2] + 1), P(62, LV[4] - 1), FEED, false);
            stroke(g, P(80, LV[4] - 1), P(80, LV[2] + 1), FEED, false); stroke(g, P(80, LV[2] - 1), P(80, LV[1] + 1), RAPID, true);
        }
        const double tagR = 6, tagX = 183 - tagR - 1;
        QFont f = font(); f.setPixelSize(std::max(7, (int)std::lround(8 * ky))); f.setBold(true); g.setFont(f);
        for (int i = 0; i < 5; i++) {
            if (dr && i == 2) continue;
            double ry = LV[i];
            if (rows_[i]) { QPoint c = mapFromGlobal(rows_[i]->mapToGlobal(rows_[i]->rect().center())); ry = c.y() / ky; }
            ry = std::clamp(ry, tagR + 1.0, 453.0 - tagR - 1);
            QPainterPath lp; const double r = 3, x = COL[i], y0 = LV[i], d = ry < y0 ? -1 : 1;
            lp.moveTo(P(x - r, y0));
            if (std::fabs(ry - y0) > 2 * r) { lp.quadTo(P(x, y0), P(x, y0 + d * r)); lp.lineTo(P(x, ry - d * r)); lp.quadTo(P(x, ry), P(x + r, ry)); }
            else lp.lineTo(P(x, ry));
            lp.lineTo(P(tagX - tagR, ry));
            const QColor ci = rows_[i] && !rows_[i]->isEnabled() ? LEVEL : INK;       // a row switched off: its leader greyed
            g.setPen(pen1(ci)); g.setBrush(Qt::NoBrush); g.drawPath(lp);
            QRectF tc(P(tagX - tagR, ry - tagR), P(tagX + tagR, ry + tagR));
            g.setBrush(Qt::white); g.drawEllipse(tc); g.setBrush(Qt::NoBrush); g.drawText(tc, Qt::AlignCenter, TAG[i]);
        }
    }

    // ---- Depth Cuts: a section through the pocket, one line per cut at its depth (rough green, finish purple), tapered walls
    void depth(QPainter &g, const CamParams &p, double W, double H) {
        // page 25598: 3012 Depth cuts, 1228 Max rough step, 1233 # Finish cuts, 25195 Finish step, 1381 Tapered walls, 1252 Taper angle
        const double D = std::max(1e-9, p.top_z - p.final_z);
        const bool on = V(3012, p.mc_ok ? p.mc_depth_on : (p.stepdown > 1e-9 && p.stepdown < D)) != 0;
        const double step = V(1228, p.stepdown);
        const int nf = on ? std::max(0, (int)V(1233, p.mc_ok ? p.mc_depth_nf : 0)) : 0; const double fs = nf ? std::max(0.0, V(25195, p.mc_depth_fs)) : 0;
        const double rough = std::max(0.0, D - nf * fs);
        int nr = on && step > 1e-9 ? (int)std::ceil(rough / step - 1e-9) : 1; nr = std::max(1, nr);
        const bool taper = V(1381, p.dc_taper) != 0; const double taperA = V(1252, p.dc_taper_a * 180 / M_PI) * M_PI / 180;
        const double x0 = 4, x1 = W - 4, yt = H * 0.2, yb = H - 4, yf = yt + (yb - yt) * 0.72;
        const double pl = W * 0.3, pr = W * 0.7;
        double off = 0;
        if (taper && taperA > 1e-9) off = std::min((pr - pl) * 0.3, std::max(2.0, (yf - yt) * std::tan(taperA)));   // the true angle
        material(g, poly({ QPointF(x0, yt), QPointF(pl, yt), QPointF(pl + off, yf), QPointF(pr - off, yf), QPointF(pr, yt),
                           QPointF(x1, yt), QPointF(x1, yb), QPointF(x0, yb) }));
        auto wallX = [&](double y, bool left) { double t = (y - yt) / (yf - yt); return left ? pl + off * t : pr - off * t; };
        auto Y = [&](double z) { return yt + (yf - yt) * (z / D); };
        const int shown = std::min(nr, 14);
        for (int i = 1; i <= shown; i++) {
            double z = (i == shown) ? rough : std::min(rough, i * (nr <= 14 ? step : rough / shown));
            double y = Y(z); g.setPen(pen1(FEED)); g.drawLine(QPointF(wallX(y, true) + 1, y), QPointF(wallX(y, false) - 1, y));
        }
        for (int i = 1; i <= nf; i++) {
            double y = Y(rough + i * fs); g.setPen(pen1(FIN)); g.drawLine(QPointF(wallX(y, true) + 1, y), QPointF(wallX(y, false) - 1, y));
        }
        QString t = QString("%1 rough").arg(nr); if (nf) t += QString(" + %1 finish").arg(nf);
        text(g, QPointF(x0, yt - 5), t);
        if (on && nr > 1) dim(g, QPointF(x1 - 8, Y(0)), QPointF(x1 - 8, Y(std::min(rough, step))), num(step), true);
    }

    // ---- Lead In/Out: plan view of the pass along the wall, the entry / exit line + arc at their live lengths and sweeps
    void lead(QPainter &g, const CamParams &p, double W, double H) {
        // page 3013 / 2793: 25158 Lead In/Out, 3391 Entry, 3392 Exit, 25167 / 25182 Perpendicular, 25165 / 25180 line length,
        // 25171 / 25185 arc radius, 25174 / 25187 sweep (deg)
        const double tr = std::max(1e-6, p.tool_dia / 2);
        const bool lon = V(25158, p.lead_on) != 0, in = lon && V(3391, p.lead_in_on) != 0, out = lon && V(3392, p.lead_out_on) != 0;
        const bool inPerp = V(25167, p.lead_in_perp) != 0, outPerp = V(25182, p.lead_out_perp) != 0;
        const double inL = V(25165, p.lead_len), inR = V(25171, p.lead_r), outL = V(25180, p.lead_xlen), outR = V(25185, p.lead_xr);
        auto sweep = [](double deg) { return deg > 1e-4 ? std::min(deg, 180.0) * M_PI / 180 : 0.0; };
        const double si = sweep(V(25174, p.lead_sw * 180 / M_PI)), so = sweep(V(25187, p.lead_xsw * 180 / M_PI));
        const double reach = std::max({ in ? inR + inL : 0.0, out ? outR + outL : 0.0, tr * 2 });
        const double s = std::min(W * 0.55, H * 0.34) / reach;
        const double px = W * 0.66, ye = H * 0.36, yx = H * 0.64, wallX = px + tr * s;
        material(g, poly({ QPointF(wallX, 2), QPointF(W - 2, 2), QPointF(W - 2, H - 2), QPointF(wallX, H - 2) }));
        g.setPen(pen1(FEED)); g.drawLine(QPointF(px, ye), QPointF(px, yx)); chevron(g, QPointF(px, ye), QPointF(px, (ye + yx) / 2), FEED);
        QPointF start(px, ye);
        if (in) {   // centre on the free side; the arc ends at the pass going down (+y)
            const double R = inR * s, L = inL * s; QPointF C(px - R, ye);
            QPointF S = C + QPointF(R * std::cos(-si), R * std::sin(-si));
            QPainterPath a; a.moveTo(S);
            for (int k = 1; k <= 24; k++) { double f = -si + si * k / 24; a.lineTo(C + QPointF(R * std::cos(f), R * std::sin(f))); }
            QPointF L0 = inPerp ? S + QPointF(std::cos(-si), std::sin(-si)) * L : S - QPointF(std::sin(si), std::cos(si)) * L;
            if (L > 0.5) { QPainterPath l; l.moveTo(L0); l.lineTo(S); movePath(g, l, FEED); }
            if (R > 0.5 && si > 0) movePath(g, a, FEED);
            start = L > 0.5 ? L0 : S;
        }
        toolTop(g, start, tr * s);
        if (out) {
            const double R = outR * s, L = outL * s; QPointF C(px - R, yx);
            QPainterPath a; a.moveTo(QPointF(px, yx)); QPointF T(px, yx);
            for (int k = 1; k <= 24; k++) { double f = so * k / 24; T = C + QPointF(R * std::cos(f), R * std::sin(f)); a.lineTo(T); }
            if (R > 0.5 && so > 0) movePath(g, a, FEED);
            QPointF E = outPerp ? T + QPointF(std::cos(so), std::sin(so)) * L : T + QPointF(-std::sin(so), std::cos(so)) * L;
            if (L > 0.5) { QPainterPath l; l.moveTo(T); l.lineTo(E); movePath(g, l, FEED); }
        }
        text(g, QPointF(3, 11), in ? (inPerp ? "Entry: perpendicular" : "Entry: tangent") : "No entry");
        text(g, QPointF(3, H - 4), out ? (outPerp ? "Exit: perpendicular" : "Exit: tangent") : "No exit");
    }

    // ---- Multi Passes: plan of the part, one offset per pass (finish purple, rough green) at their live spacings
    void multi(QPainter &g, const CamParams &p, double W, double H) {
        // page 25591: 1264 / 1267 rough number / spacing, 1271 / 1275 finish number / spacing
        const bool mpOn = V(2945, p.mc_mp_on) != 0;                                     // 2945 Multi Passes
        const int nr = mpOn ? std::max(0, (int)V(1264, p.mc_mp_nr)) : 0, nf = mpOn ? std::max(0, (int)V(1271, p.finish_n)) : 0;
        const double rs = std::max(0.0, V(1267, p.mc_mp_rs)), fs = std::max(0.0, V(1275, p.finish_step)), tr = std::max(1e-6, p.tool_dia / 2);
        const double half = std::min(W, H) * 0.2, room = std::min(W, H) / 2 - half - 3;
        const double total = std::max(1e-6, nf * fs + nr * rs + tr * 0.6);
        const double s = room / total; QPointF c(W / 2, H / 2);
        QPainterPath part; part.addRect(QRectF(c.x() - half, c.y() - half, 2 * half, 2 * half)); material(g, part);
        auto loop = [&](double d, const QColor &col) { g.setPen(pen1(col)); g.setBrush(Qt::NoBrush);
            g.drawRoundedRect(QRectF(c.x() - half - d, c.y() - half - d, 2 * (half + d), 2 * (half + d)), d, d); };
        loop(tr * 0.6 * s, FIN);                                                        // the final pass
        for (int i = 1; i < nf; i++) loop((tr * 0.6 + i * fs) * s, FIN);
        for (int j = 1; j <= nr; j++) loop((tr * 0.6 + std::max(0, nf - 1) * fs + j * rs) * s, FEED);
        text(g, QPointF(3, 11), mpOn ? QString("%1 rough, %2 finish").arg(nr).arg(std::max(1, nf)) : QString("Multi passes off"));
    }

    // ---- Tabs: an elevation along the cut - the path at depth climbing over the tab (full / partial, vertical / ramped)
    void tabs(QPainter &g, const CamParams &p, double W, double H) {
        // page 2834: 1067 Full, 1201 Ramp moves, 1213 ramp angle (deg), 1085 Width, 1088 Tab thickness, 1111 number of tabs
        const bool full = V(1067, p.tab_full) != 0, ramped = V(1201, p.tab_ramp) != 0;
        const double tabW = V(1085, p.tab_w), tabH = V(1088, p.tab_h), ang = V(1213, p.tab_ang * 180 / M_PI) * M_PI / 180;
        const int ntab = std::max(1, (int)V(1111, p.tab_n));
        const double x0 = 4, x1 = W - 4, sh = std::min(H * 0.6, W * 0.75), yt = (H - sh) / 2 + 8, yb = yt + sh, yd = yt + sh * 0.6;
        const double D = std::max(1e-9, p.top_z - p.final_z);
        const double tw = std::clamp(tabW > 0 ? tabW / std::max(1e-9, D) * (yd - yt) : (x1 - x0) * 0.25, 6.0, (x1 - x0) * 0.45);
        const double th = full ? (yd - yt) : std::clamp(tabH / D * (yd - yt), 3.0, yd - yt);
        const double cx = (x0 + x1) / 2, ty = yd - th;
        const double ramp = ramped ? std::min(th / std::tan(std::clamp(ang, 0.05, M_PI / 2)), (x1 - x0) * 0.2) : 0;   // the angle from the floor
        material(g, poly({ QPointF(x0, yd), QPointF(x1, yd), QPointF(x1, yb), QPointF(x0, yb) }));                 // below the cut
        QPainterPath tab = poly({ QPointF(cx - tw / 2 - ramp, yd), QPointF(cx - tw / 2, ty), QPointF(cx + tw / 2, ty), QPointF(cx + tw / 2 + ramp, yd) });
        material(g, tab);                                                                                          // the tab left standing
        g.setPen(pen1(LEVEL, Qt::DotLine)); g.drawLine(QPointF(x0, yt), QPointF(x1, yt));
        text(g, QPointF(x0, yt - 3), "Top of stock", LEVEL);
        QPainterPath path; path.moveTo(x0, yd - 1); path.lineTo(cx - tw / 2 - ramp, yd - 1); path.lineTo(cx - tw / 2, ty - 1);
        path.lineTo(cx + tw / 2, ty - 1); path.lineTo(cx + tw / 2 + ramp, yd - 1); path.lineTo(x1, yd - 1);
        movePath(g, path, FEED);
        dim(g, QPointF(cx - tw / 2, ty - 8), QPointF(cx + tw / 2, ty - 8), num(tabW));
        if (!full) dim(g, QPointF(x1 - 6, yd), QPointF(x1 - 6, ty), num(tabH), true);
        // 1092 Manual, 1103 Number of tabs / 1118 Max. distance (1121)
        const QString how = V(1092, !p.tab_auto) != 0 ? QString("Manual tabs") : V(1118, p.tab_bydist) != 0
            ? QString("Tabs every %1").arg(num(V(1121, p.tab_maxd))) : QString("%1 tab%2").arg(ntab).arg(ntab == 1 ? "" : "s");
        text(g, QPointF(x0, yt - 16), QString("%1, %2%3").arg(how).arg(full ? "full" : "partial").arg(ramped ? ", ramped" : ""));
    }

    // ---- Stock to leave: a pocket section with the tool; the wall / floor stock as bands (amber left on, red cut into)
    void stock(QPainter &g, const CamParams &p, double W, double H) {
        const double sx = V(927, p.stock_xy), sf = V(928, pp_hf.fstock), D = std::max(1e-6, p.tool_dia);   // 927 walls, 928 floors
        const double x0 = 3, x1 = W - 3, yt = H * 0.22, yb = H - 3, yf = yt + (yb - yt) * 0.7, pl = W * 0.22, pr = W * 0.78;
        material(g, poly({ QPointF(x0, yt), QPointF(pl, yt), QPointF(pl, yf), QPointF(pr, yf), QPointF(pr, yt), QPointF(x1, yt), QPointF(x1, yb), QPointF(x0, yb) }));
        auto band = [&](double v, double room) { return std::clamp(std::fabs(v) / D * room * 2, 2.0, room); };
        const double room = (pr - pl) * 0.18;
        if (std::fabs(sx) > 1e-9) { double b = band(sx, room); QColor c = sx > 0 ? STOCKC : NEGC;
            double l = sx > 0 ? pl : pl - b, r = sx > 0 ? pr - b : pr;
            g.fillRect(QRectF(l, yt, b, yf - yt), c); g.fillRect(QRectF(r, yt, b, yf - yt), c); }
        if (std::fabs(sf) > 1e-9) { double b = band(sf, (yf - yt) * 0.18); QColor c = sf > 0 ? STOCKC : NEGC;
            g.fillRect(QRectF(pl, sf > 0 ? yf - b : yf, pr - pl, b), c); }
        endmill(g, QPointF((pl + pr) / 2, yf - std::max(0.0, sf > 0 ? band(sf, (yf - yt) * 0.18) : 0) - 1), (pr - pl) * 0.32, (yf - 4) * 1.0);
        if (W >= 140) text(g, QPointF(x0, 10), QString("Walls %1").arg(num(sx)), std::fabs(sx) > 1e-9 ? (sx > 0 ? INK : NEGC) : LEVEL);
        if (W >= 140) text(g, QPointF(W / 2 + 2, 10), QString("Floors %1").arg(num(sf)), std::fabs(sf) > 1e-9 ? (sf > 0 ? INK : NEGC) : LEVEL);
    }

    // ---- Compensation side: the chain and the tool left / right / on it
    void comp(QPainter &g, const CamParams &p, double W, double H) {
        const double cx = W / 2, r = std::min(W * 0.22, H * 0.28);
        stroke(g, QPointF(cx, H - 2), QPointF(cx, 2), INK, false);
        const bool right = V(1274, p.side == 2) != 0;
        const double off = p.side == SIDE_ON ? 0 : right ? r : -r;
        toolTop(g, QPointF(cx + off, H * 0.55), r);
    }

    // ---- Climb / conventional: the tool turning clockwise against the material, the feed direction set by the method
    void dir(QPainter &g, double W, double H) {
        const bool climb = pf_rec_u8(0x123a) != 0;
        const double r = std::min(W * 0.16, H * 0.3); QPointF c(W / 2, H * 0.45);
        material(g, poly({ QPointF(2, c.y() + r * 0.55), QPointF(W - 2, c.y() + r * 0.55), QPointF(W - 2, H - 2), QPointF(2, H - 2) }));
        toolTop(g, c, r);
        QPainterPath a; for (int k = 0; k <= 20; k++) { double f = -M_PI * 0.9 + M_PI * 1.3 * k / 20;   // clockwise on screen
            QPointF q = c + QPointF(std::cos(f), std::sin(f)) * r * 0.65; if (!k) a.moveTo(q); else a.lineTo(q); }
        movePath(g, a, NEGC);
        const double y = c.y() - r * 0.1;
        if (climb) stroke(g, QPointF(4, y), QPointF(c.x() - r - 3, y), FEED, false);
        else stroke(g, QPointF(W - 4, y), QPointF(c.x() + r + 3, y), FEED, false);
        text(g, QPointF(3, 10), climb ? "Climb" : "Conventional");
    }

    // ---- Pocket roughing, Trochoidal cuts group (page 3003): the trochoidal path at the live Loop radius (2173) and Loop spacing
    // (2174); record 0x1408 = the trochoidal mode (0 Off: drawn grey; else Full material only / Entire pocket)
    void pkrough(QPainter &g, const CamParams &p, double W, double H) {
        (void)p;
        const bool on = pp_rs16(0x1408) != 0;
        const double R = std::max(1e-6, V(2173, 5)), S = std::max(1e-6, V(2174, 5));
        const int loops = 3;
        const double span = 2 * R + S * loops, sc = std::min((W - 8) / span, (H - 16) / (2 * R + 2));
        const double cy = H / 2 + 4, x0 = 4 + R * sc;
        QPainterPath tp;
        for (int k = 0; k <= loops * 48; k++) {
            double t = 2 * M_PI * k / 48, x = x0 + (S * t / (2 * M_PI)) * sc + R * sc * std::cos(t + M_PI), y = cy + R * sc * std::sin(t + M_PI);
            if (!k) tp.moveTo(x, y); else tp.lineTo(x, y);
        }
        movePath(g, tp, on ? FEED : LEVEL);
        g.setPen(pen1(LEVEL, Qt::DotLine)); g.drawLine(QPointF(x0, cy), QPointF(x0 + S * loops * sc, cy));
        dim(g, QPointF(x0, cy - R * sc - 4), QPointF(x0 + S * sc, cy - R * sc - 4), num(S));
        dim(g, QPointF(x0 + S * loops * sc + R * sc + 3, cy), QPointF(x0 + S * loops * sc + R * sc + 3, cy - R * sc), num(R), true);
    }

    // ---- Pocket finishing, Thin wall group (page 3004): the wall with the rough depth steps (green, the Depth Cuts step) and the
    // live number of Z finish passes per rough depth cut (2184, purple) between them; the XY finish passes (1369 Passes, 1370 Spacing)
    // as purple lines beside the wall
    void pkfin(QPainter &g, const CamParams &p, double W, double H) {
        const int zf = std::max(0, (int)V(2184, 1)), n = std::max(1, (int)V(1369, p.finish_n));
        const double fs = std::max(0.0, V(1370, p.finish_step)), D = std::max(1e-6, p.tool_dia);
        const double yt = H * 0.16, yb = H - 3, wx = W * 0.4, yf = yt + (yb - yt) * 0.78;
        material(g, poly({ QPointF(3, yt), QPointF(wx, yt), QPointF(wx, yf), QPointF(W - 3, yf), QPointF(W - 3, yb), QPointF(3, yb) }));
        const double tw = std::min(W * 0.16, (W - wx) * 0.3), sc = tw / D;
        const int rough = 2; const double rs = (yf - yt) / rough;
        endmill(g, QPointF(wx + 1 + tw / 2 + (n - 1) * fs * sc, yt + rs), tw, rs + 2);   // its top at the top of stock
        for (int r = 1; r <= rough; r++) {
            double y = yt + r * rs; g.setPen(pen1(FEED)); g.drawLine(QPointF(wx + 1, y), QPointF(W - 6, y));
            for (int k = 1; k <= zf; k++) { double yz = y - rs * k / (zf + 1); g.setPen(pen1(FIN)); g.drawLine(QPointF(wx + 1, yz), QPointF(wx + 1 + tw * 1.6, yz)); }
        }
        for (int i = 0; i < n && i < 6; i++) { double x = wx + 1 + tw / 2 + i * fs * sc; g.setPen(pen1(FIN, Qt::DotLine)); g.drawLine(QPointF(x, yt - 4), QPointF(x, yf)); }
        text(g, QPointF(3, 10), QString("%1 XY pass%2, %3 Z per depth cut").arg(n).arg(n == 1 ? "" : "es").arg(zf));
    }

    // ---- Face: the stock from above and the pattern of the live style, overlap and angle
    void face(QPainter &g, const CamParams &p, double W, double H) {
        const int style = (int)V(1855, p.face_style);   // page 2942: 1855 Style, 1737 Across overlap %, 1758 Roughing angle
        // 1722 Max. stepover %, 1737 Across overlap %, 1748 Along overlap % (of the tool diameter)
        const double so = std::clamp(V(1722, 75), 10.0, 100.0) / 100, across = V(1737, p.face_overlap) / 100,
                     along = V(1748, p.face_along > 0 ? p.face_along : 50) / 100, angle = V(1758, p.face_angle);
        QRectF st(W * 0.22, H * 0.22, W * 0.56, H * 0.56);
        material(g, [&] { QPainterPath q; q.addRect(st); return q; }());
        const double r = std::min(st.height() / 4.5, st.width() / 5), step = 2 * r * so, ext = std::max(0.0, 2 * r * along - r);
        const double y0 = st.top() + r - 2 * r * across;                                    // the first pass: the tool past the edge by the across overlap
        g.save(); g.translate(st.center()); g.rotate(-angle); g.translate(-st.center());
        const double xl = st.left() - ext, xr = st.right() + ext; QPainterPath path; int k = 0;
        if (style == 5) {                                                               // Dynamic: an inward loop
            QRectF q = st.adjusted(-r * 0.6, -r * 0.6, r * 0.6, r * 0.6); path.moveTo(q.left(), q.bottom());
            for (int i = 0; i < 4 && q.width() > r && q.height() > r; i++) {
                path.lineTo(q.left(), q.top()); path.lineTo(q.right(), q.top()); path.lineTo(q.right(), q.bottom());
                q.adjust(step * 0.5, step * 0.5, -step * 0.5, -step * 0.5); path.lineTo(q.left(), q.bottom());
            }
            movePath(g, path, FEED);
        } else if (style == 3) {                                                        // One pass
            path.moveTo(xl, st.center().y()); path.lineTo(xr, st.center().y()); movePath(g, path, FEED);
        } else {
            toolTop(g, QPointF(xl - r, y0), r);
            for (double y = y0; y < st.bottom() - r + 2 * r * across + 0.5; y += step, k++) {
                const bool fwd = style == 0 ? (k % 2 == 0) : true;            // Zigzag alternates; One way always forward
                QPainterPath l; l.moveTo(fwd ? xl : xr, y); l.lineTo(fwd ? xr : xl, y); movePath(g, l, FEED);
                if (y + step < st.bottom() - r + 2 * r * across + 0.5) {
                    if (style == 0) { QPainterPath t; t.moveTo(fwd ? xr : xl, y); t.lineTo(fwd ? xr : xl, y + step); movePath(g, t, FEED); }
                    else stroke(g, QPointF(xr, y), QPointF(xl, y + step), RAPID, true);
                }
            }
        }
        g.restore();
        text(g, QPointF(3, 10), style == 0 ? "Zigzag" : style == 3 ? "One pass" : style == 5 ? "Dynamic" : "One way");
    }

    // ---- Drill cycles: a section of the hole with the drill and the moves of the live cycle (pecks from the live peck)
    void drillcyc(QPainter &g, const CamParams &p, double W, double H) {
        // page 25595: 1056 Cycle, 1072 1st peck, 1089 Dwell
        const int cy = (int)V(1056, p.drill_cycle); const double D = std::max(1e-6, p.top_z - p.final_z), peck = V(1072, p.peck), dwell = V(1089, p.drill_dwell);
        const double yt = H * 0.42, yb = H - 3, hw = W * 0.09, cx = W * 0.4, yd = yt + (yb - yt) * 0.75;
        material(g, poly({ QPointF(3, yt), QPointF(cx - hw, yt), QPointF(cx - hw, yd), QPointF(cx + hw, yd), QPointF(cx + hw, yt),
                           QPointF(W - 3, yt), QPointF(W - 3, yb), QPointF(3, yb) }));
        if (cy == 3) { g.setPen(pen1(OUTL)); for (double y = yt + 3; y < yd; y += 4) { g.drawLine(QPointF(cx - hw, y), QPointF(cx - hw + 3, y + 2)); g.drawLine(QPointF(cx + hw, y), QPointF(cx + hw - 3, y + 2)); } }
        drill(g, QPointF(cx, yt - (yt * 0.15)), hw * 1.9, yt * 0.8, p.tip_angle > 0 ? p.tip_angle : 118);
        const double xa = cx + hw + 8, ry = yt - 8, Y = (yd - yt);
        auto Z = [&](double z) { return yt + Y * std::clamp(z / D, 0.0, 1.0); };
        if (cy == 1 || cy == 2) {                                                          // Peck / Chip break: steps
            const double pk = peck > 1e-9 ? peck : D / 3; int n = std::clamp((int)std::ceil(D / pk - 1e-9), 1, 8);
            double x = xa, z0 = 0;
            for (int i = 1; i <= n; i++, x += 5) {
                double z = std::min(D, i * D / n); stroke(g, QPointF(x, Z(z0)), QPointF(x, Z(z)), FEED, false);
                if (i < n) { double back = cy == 1 ? ry : Z(z) - 4; stroke(g, QPointF(x + 2.5, Z(z)), QPointF(x + 2.5, back), RAPID, true); }
                z0 = cy == 1 ? z0 : z; if (cy == 1) z0 = z;
            }
            stroke(g, QPointF(x, Z(D)), QPointF(x, ry), RAPID, true);
            text(g, QPointF(3, 10), QString("%1: %2 peck%3").arg(cy == 1 ? "Peck drill" : "Chip break").arg(n).arg(n == 1 ? "" : "s"));
        } else {
            static const char *nm[] = { "Drill / counterbore", "", "", "Tap", "Bore #1", "Bore #2", "Misc. #1", "Misc. #2" };
            stroke(g, QPointF(xa, ry), QPointF(xa, Z(D)), FEED, false);
            const bool feedOut = cy == 3 || cy == 4;                                       // tap / bore #1 feed back out
            stroke(g, QPointF(xa + 6, Z(D)), QPointF(xa + 6, ry), feedOut ? FEED : RAPID, !feedOut);
            text(g, QPointF(3, 10), nm[std::clamp(cy, 0, 7)]);
        }
        if (dwell > 1e-9) { g.setPen(pen1(INK)); g.drawEllipse(QPointF(xa + 3, Z(D) + 5), 2.5, 2.5); }
        g.setPen(pen1(LEVEL, Qt::DotLine)); g.drawLine(QPointF(cx - hw, ry), QPointF(W - 3, ry)); text(g, QPointF(W - 34, ry - 2), "R plane", LEVEL);
    }

    // ---- Tip compensation: a through hole, the drill past the bottom by the live breakthrough, its tip angle
    void tip(QPainter &g, const CamParams &p, double W, double H) {
        // page 25594: 1338 Breakthrough amount, 1204 Tip angle, 1202 Tool diameter
        const double ang = V(1204, p.tip_angle > 0 ? p.tip_angle : 118), Dd = std::max(1e-6, V(1202, p.tool_dia)), bta = V(1338, p.drill_bt);
        const double yt = H * 0.3, yb = H * 0.72, hw = W * 0.13, cx = W * 0.4;
        material(g, poly({ QPointF(3, yt), QPointF(cx - hw, yt), QPointF(cx - hw, yb), QPointF(3, yb) }));
        material(g, poly({ QPointF(cx + hw, yt), QPointF(W - 3, yt), QPointF(W - 3, yb), QPointF(cx + hw, yb) }));
        const double tipLen = hw / std::tan(ang * M_PI / 360), bt = std::clamp(bta / Dd * hw * 2, 0.0, H - yb - 4);
        const double tipY = yb + bt + tipLen * (p.tip_comp ? 1 : 0);
        drill(g, QPointF(cx, tipY), hw * 2 - 2, tipY - 4, ang);
        g.setPen(pen1(LEVEL, Qt::DotLine)); g.drawLine(QPointF(cx + hw, yb), QPointF(W - 3, yb));
        if (bt > 1) dim(g, QPointF(cx + hw + 6, yb), QPointF(cx + hw + 6, yb + bt), num(bta));
        text(g, QPointF(3, H - 4), QString("Tip %1\xc2\xb0%2").arg(num(ang)).arg(p.tip_comp ? ", compensated" : ""));
    }

    // ---- Slot (page 3020): the slot from above; rough loops out from the centre at the live stepover (2079 %), the finish loops at
    // the live Number (1731) / Spacing (1739) against the wall, the tool where the cut starts
    void slot(QPainter &g, const CamParams &p, double W, double H) {
        QPainterPath outer; outer.addRect(QRectF(3, 3, W - 6, H - 6));
        const double r = std::min(W * 0.4, H * 0.5) * 0.62; QRectF sl(W / 2 - W * 0.36, H / 2 - r, W * 0.72, 2 * r);
        QPainterPath hole; hole.addRoundedRect(sl, r, r); material(g, outer.subtracted(hole));
        const double D = std::max(1e-6, p.tool_dia), tr = r * 0.32, sc = tr / (D / 2);
        const double so = std::clamp(V(2079, 50), 5.0, 100.0) / 100 * 2 * tr;   // 2079 = the % edit, 2077 its absolute twin
        const int nf = std::max(0, (int)V(1731, p.finish_n)); const double fsp = std::max(0.0, V(1739, p.finish_step)) * sc;
        const double finTot = nf ? (nf - 1) * fsp : 0, wallC = r - tr;                       // the last finish pass: the tool at the wall
        const double cx0 = sl.left() + r, cx1 = sl.right() - r, cy = sl.center().y();
        auto loop = [&](double d, const QColor &c, Qt::PenStyle st = Qt::SolidLine) { g.setPen(pen1(c, st)); g.setBrush(Qt::NoBrush);
            if (d < 0.5) g.drawLine(QPointF(cx0, cy), QPointF(cx1, cy)); else g.drawRoundedRect(QRectF(cx0 - d, cy - d, cx1 - cx0 + 2 * d, 2 * d), d, d); };
        double d = 0; for (int i = 0; i < 12 && d <= wallC - finTot - fsp * (nf ? 1 : 0) + 0.01; i++, d += so) loop(d, FEED);
        for (int i = 0; i < nf && i < 6; i++) loop(wallC - (nf - 1 - i) * fsp, FIN);
        toolTop(g, QPointF(cx0, cy), tr);
        if (V(2083, 0) > 0) chevron(g, QPointF(cx0 - tr, cy), QPointF(cx0 + 2, cy), RAPID);   // a ramped entry
        text(g, QPointF(6, 14), QString("Stepover %1%, %2 finish").arg(num(V(2079, 50))).arg(nf));
    }

    // ---- Helix bore (page 2823): a section of the bore, the helix at the live Rough pitch (1700); the turns = depth / pitch (3 drawn,
    // without a count, while the op has no depth yet)
    void helix(QPainter &g, const CamParams &p, double W, double H) {
        const double D = p.top_z - p.final_z, hp = V(1700, p.helix_pitch), pitch = hp > 1e-9 ? hp : std::max(D, 1.0) / 4;
        const bool known = D > 1e-6;
        const int turns = known ? std::clamp((int)std::ceil(D / pitch - 1e-9), 1, 24) : 3;
        const double yt = H * 0.1, yb = H - 6, xl = W * 0.22, xr = W * 0.78;
        material(g, poly({ QPointF(3, yt), QPointF(xl, yt), QPointF(xl, yb), QPointF(3, yb) }));
        material(g, poly({ QPointF(xr, yt), QPointF(W - 3, yt), QPointF(W - 3, yb), QPointF(xr, yb) }));
        const double dy = (yb - yt - 8) / turns, cx = (xl + xr) / 2, rx = (xr - xl) / 2 - 4, ry = std::min(dy * 0.45, rx * 0.22);
        QPainterPath front, back;
        for (int t = 0; t < turns; t++) {
            const double y0 = yt + 4 + t * dy;
            for (int k = 0; k <= 20; k++) {           // front half: left to right, going down half a pitch
                double f = M_PI * k / 20; QPointF q(cx - rx * std::cos(f), y0 + dy * 0.5 * k / 20 + ry * std::sin(f));
                if (!t && !k) front.moveTo(q); else if (!k) front.moveTo(q); else front.lineTo(q);
            }
            for (int k = 0; k <= 20; k++) {           // back half: right to left, the other half pitch
                double f = M_PI * k / 20; QPointF q(cx + rx * std::cos(f), y0 + dy * 0.5 + dy * 0.5 * k / 20 - ry * std::sin(f));
                if (!k) back.moveTo(q); else back.lineTo(q);
            }
        }
        g.setPen(pen1(FEED, Qt::DotLine)); g.drawPath(back); movePath(g, front, FEED);
        dim(g, QPointF(xr - 6, yt + 4), QPointF(xr - 6, yt + 4 + dy), num(pitch), true);
        text(g, QPointF(3, yt - 2 > 9 ? yt - 2 : 10), known ? QString("%1 turn%2, pitch %3").arg(turns).arg(turns == 1 ? "" : "s").arg(num(pitch))
                                                          : QString("Pitch %1").arg(num(pitch)));
    }

    // ======== Thread Mill (threadmill-ui3). Values: the shown page's controls (V), else the op's (pending.p)
    // a tapped hole (ID) or a stud (OD) in section between YT and YB: crests / roots one pitch PP (px) apart, thread depth DP (px);
    // the hole / stud half width R at the top, narrowing by TT (px per px down) for a taper
    void threadBody(QPainter &g, bool id, double cx, double R, double yt, double yb, double pp, double dp, double tt, double W) {
        auto wallX = [&](double y, int side, bool crest) {            // side -1 left wall, +1 right wall
            double r = R - (y - yt) * tt; return cx + side * (id ? (crest ? r - dp : r) : (crest ? r : r - dp)); };
        for (int side = -1; side <= 1; side += 2) {
            QPainterPath m;
            if (id) { m.moveTo(QPointF(side < 0 ? 3 : W - 3, yt)); m.lineTo(QPointF(wallX(yt, side, false), yt)); }
            else { m.moveTo(QPointF(cx, yt)); m.lineTo(QPointF(wallX(yt, side, true), yt)); }
            for (double y = yt; y < yb - 1e-6; y += pp) {
                double ym = std::min(yb, y + pp / 2), y1 = std::min(yb, y + pp);
                m.lineTo(QPointF(wallX(y, side, !id), y)); m.lineTo(QPointF(wallX(ym, side, id), ym)); m.lineTo(QPointF(wallX(y1, side, !id), y1));
            }
            if (id) m.lineTo(QPointF(side < 0 ? 3 : W - 3, yb)); else m.lineTo(QPointF(cx, yb));
            m.closeSubpath(); material(g, m);
        }
        if (id) material(g, poly({ QPointF(3, yb), QPointF(W - 3, yb), QPointF(W - 3, std::min(yb + 12, yb + (yb - yt) * 0.08)), QPointF(3, std::min(yb + 12, yb + (yb - yt) * 0.08)) }));
    }
    // the tool's centre helix between YT and YB: TURNS turns of half width RX, ellipse height RY; RH = right hand (the near side rises
    // to the right); front solid, back dotted, in C
    void threadHelix(QPainter &g, double cx, double rx, double ry, double yt, double yb, int turns, bool rh, const QColor &c) {
        QPainterPath front, back; const double dy = (yb - yt) / std::max(1, turns);
        for (int t = 0; t < turns; t++) {
            const double y0 = yb - t * dy;                           // bottom up (Mastercam's default direction)
            for (int k = 0; k <= 20; k++) {                          // near half: one side to the other, rising half a pitch
                double f = M_PI * k / 20, x = rh ? cx - rx * std::cos(f) : cx + rx * std::cos(f);
                QPointF q(x, y0 - dy * 0.5 * k / 20 + ry * std::sin(f)); if (!k) front.moveTo(q); else front.lineTo(q);
            }
            for (int k = 0; k <= 20; k++) {
                double f = M_PI * k / 20, x = rh ? cx + rx * std::cos(f) : cx - rx * std::cos(f);
                QPointF q(x, y0 - dy * 0.5 - dy * 0.5 * k / 20 - ry * std::sin(f)); if (!k) back.moveTo(q); else back.lineTo(q);
            }
        }
        g.setPen(pen1(c, Qt::DotLine)); g.setBrush(Qt::NoBrush); g.drawPath(back); movePath(g, front, c);
    }
    // a thread mill from the side: shank, a body with N teeth (V profiles) on both sides, its lowest tooth at TIP
    void threadTool(QPainter &g, QPointF tip, double w, double toothH, int n, double shankH, bool mark) {
        n = std::clamp(n, 1, 12);
        const double bodyH = toothH * n, x0 = tip.x() - w / 2, x1 = tip.x() + w / 2, yb = tip.y(), yt = yb - bodyH;
        QPainterPath b; b.moveTo(QPointF(x0 + w * 0.15, yt));
        for (int i = 0; i < n; i++) { double y = yt + i * toothH; b.lineTo(QPointF(x0 + w * 0.15, y)); b.lineTo(QPointF(x0, y + toothH / 2)); b.lineTo(QPointF(x0 + w * 0.15, y + toothH)); }
        b.lineTo(QPointF(x1 - w * 0.15, yb));
        for (int i = n - 1; i >= 0; i--) { double y = yt + i * toothH; b.lineTo(QPointF(x1 - w * 0.15, y + toothH)); b.lineTo(QPointF(x1, y + toothH / 2)); b.lineTo(QPointF(x1 - w * 0.15, y)); }
        b.closeSubpath();
        QRectF shank(tip.x() - w * 0.3, yt - shankH, w * 0.6, shankH);
        QLinearGradient gr(QPointF(x0, 0), QPointF(x1, 0)); gr.setColorAt(0, STEEL2); gr.setColorAt(0.45, STEEL1); gr.setColorAt(1, STEEL2);
        g.setPen(pen1(OUTL)); g.setBrush(gr); g.drawRect(shank); g.drawPath(b); g.setBrush(Qt::NoBrush);
        if (mark) {                                                   // the active teeth: a bracket with a tick at each
            g.setPen(pen1(NEGC)); const double bx = x0 - 8;
            g.drawLine(QPointF(bx, yt + toothH / 2), QPointF(bx, yb - toothH / 2));
            for (int i = 0; i < n; i++) g.drawLine(QPointF(bx, yt + toothH * (i + 0.5)), QPointF(x0 - 1, yt + toothH * (i + 0.5)));
        }
    }
    // a plan view: the hole (ID: the material around a circle; OD: the stud), the thread's major circle radius R at C
    void threadPlan(QPainter &g, bool id, QPointF c, double R, double W, double H) {
        QPainterPath m;
        if (id) { m.addRect(QRectF(3, 3, W - 6, H - 6)); QPainterPath h; h.addEllipse(c, R, R); m = m.subtracted(h); }
        else m.addEllipse(c, R, R);
        material(g, m);
    }
    // an arc of radius r about c from a0 to a1 (radians, screen y down = clockwise positive)
    static QPainterPath arcPath(QPointF c, double r, double a0, double a1) {
        QPainterPath a; const int n = std::max(4, (int)(std::fabs(a1 - a0) * 12));
        for (int k = 0; k <= n; k++) { double f = a0 + (a1 - a0) * k / n; QPointF q = c + QPointF(r * std::cos(f), r * std::sin(f)); if (!k) a.moveTo(q); else a.lineTo(q); }
        return a;
    }

    // ---- Cut Parameters 2824: which value the focused control shows (id_ = the page's picture, pf_tmc_pic)
    void tmcut(QPainter &g, const CamParams &p, double W, double H) {
        const bool id = p.thread_internal != 0, rh = p.thread_rh != 0;
        const double pitch = std::max(1e-6, V(1659, p.thread_pitch)), ta = V(1723, 0);
        switch (id_) {
        case 25887: {   // 1647 Number of active teeth
            const int n = std::max(1, (int)V(1647, 1));
            const double th = std::min(H * 0.6 / std::min(n, 12), W * 0.12);
            threadTool(g, QPointF(W * 0.55, H * 0.85), W * 0.36, th, n, H * 0.85 - th * std::min(n, 12) - 6, true);
            text(g, QPointF(3, 11), QString("%1 active %2").arg(n).arg(n == 1 ? "tooth" : "teeth"));
            return; }
        case 25889: case 25890: {   // 1660 Thread start angle / 1661 Allowance: plan views
            const QPointF c(W / 2, H * 0.52); const double R = std::min(W, H) * 0.36, tr = R * 0.45;
            threadPlan(g, id, c, R, W, H);
            if (id_ == 25889) {
                const double a = V(1660, 0) * M_PI / 180, pr = id ? R - tr : R + tr;
                g.setPen(pen1(FEED)); g.setBrush(Qt::NoBrush); g.drawEllipse(c, pr, pr);
                QPointF s = c + QPointF(pr * std::cos(-a), pr * std::sin(-a));
                g.setPen(pen1(INK)); g.drawLine(c, c + QPointF(R + 8, 0));
                g.setPen(pen1(NEGC)); g.drawLine(c, s); QPainterPath arc = arcPath(c, R * 0.35, 0, -a);
                if (std::fabs(a) > 1e-6) movePath(g, arc, NEGC);
                toolTop(g, s, tr * 0.7);
                text(g, QPointF(3, 11), QString("Start angle %1").arg(num(V(1660, 0))));
            } else {
                const double al = V(1661, 0), pr = id ? R - tr : R + tr,
                         sh = std::fabs(al) < 1e-9 ? 0.0 : std::copysign(std::clamp(std::fabs(al) * 40, 4.0, tr * 0.6), al);   // shown enlarged
                g.setPen(pen1(LEVEL, Qt::DotLine)); g.setBrush(Qt::NoBrush); g.drawEllipse(c, pr, pr);
                g.setPen(pen1(FEED)); g.drawEllipse(c, pr + (id ? sh : -sh), pr + (id ? sh : -sh));
                QPointF a0 = c + QPointF(R * 0.70710678, -R * 0.70710678), d = (a0 - c) / R;
                if (std::fabs(al) > 1e-9) { stroke(g, a0 + d * 14, a0 + d * 2, NEGC, false); stroke(g, a0 - d * 14, a0 - d * 2, NEGC, false); }
                text(g, QPointF(3, 11), QString("Allowance %1").arg(num(al)));
            }
            return; }
        default: break;
        }
        // section views: 25888 pitch, 25891 taper, 25892 / 25893 ID / OD, 25894 / 25895 right / left hand
        const double yt = H * 0.14, yb = H * 0.86, cx = W / 2, R = W * 0.33;
        const int turns = std::clamp(std::max(3, (int)std::lround(std::max(0.0, p.top_z - p.final_z) / pitch)), 3, 6);
        const double pp = (yb - yt) / turns, dp = std::min(pp * 0.45, R * 0.18);
        const double tt = id_ == 25891 ? std::tan(std::clamp(ta, -30.0, 30.0) * M_PI / 180) : 0;
        const bool showId = id_ == 25892 ? true : id_ == 25893 ? false : id;
        const bool showRh = id_ == 25894 ? true : id_ == 25895 ? false : rh;
        threadBody(g, showId, cx, R, yt, yb, pp, dp, std::fabs(tt), W);
        const double hr = showId ? R - dp * 1.5 : R + dp * 0.5;
        const QColor hc = (id_ >= 25892) ? NEGC : FEED;
        threadHelix(g, cx, std::min(hr, W / 2 - 4), std::min(pp * 0.3, hr * 0.2), yt + pp * 0.25, yb - pp * 0.25, turns, showRh, hc);
        if (id_ == 25888) dim(g, QPointF(W - 10, yt + pp * 0.25), QPointF(W - 10, yt + pp * 1.25), num(pitch), true);
        if (id_ == 25891) {
            g.setPen(pen1(INK, Qt::DashLine)); g.drawLine(QPointF(cx, yt - 6), QPointF(cx, yb + 4));
            const double xs = cx - R, xe = cx - R + (yb - yt) * std::fabs(tt);
            g.setPen(pen1(NEGC)); g.drawLine(QPointF(xs, yt - 6), QPointF(xs, yb)); g.drawLine(QPointF(xs, yt - 6), QPointF(xe, yb));
        }
        QString cap = id_ == 25888 ? QString("Pitch %1").arg(num(pitch)) : id_ == 25891 ? QString("Taper %1°").arg(num(ta))
                    : id_ == 25892 ? QString("ID thread") : id_ == 25893 ? QString("OD thread") : id_ == 25894 ? QString("Right-hand") : QString("Left-hand");
        text(g, QPointF(3, 11), cap);
    }

    // ---- Lead In/Out 2969 (pf_tml_pic): 25898 arc clearance, 25899 line length, 25900 start at center, 25901 perpendicular entry,
    //      25902 / 25903 helical entry / exit at the top / bottom
    void tmlead(QPainter &g, const CamParams &p, double W, double H) {
        const bool id = p.thread_internal != 0;
        const double clr = std::max(0.0, V(1668, 0)), len = std::max(0.0, V(1670, 0));
        const bool centre = V(1714, 0) != 0, perp = V(1711, 0) != 0, top = V(1645, 0) != 0, bot = V(1671, 0) != 0;
        if (id_ <= 25901) {   // plan: the thread circle, the tool's path circle, the entry from inside (ID) / outside (OD)
            const QPointF c(W / 2, H * 0.5); const double R = std::min(W, H) * 0.38, tr = R * 0.22;
            threadPlan(g, id, c, id ? R : R * 0.75, W, H);
            const double rr = id ? R : R * 0.75, prr = id ? rr - tr : rr + tr;
            g.setPen(pen1(FEED)); g.setBrush(Qt::NoBrush); g.drawEllipse(c, prr, prr);
            // the entry: from S (the centre, or clearance + line inside the path) along a line, then an arc onto the path at angle 0
            const QPointF P0 = c + QPointF(prr, 0); const double sgn = id ? -1 : 1;
            const double ra = std::max(6.0, std::min(prr * 0.45, 10 + clr * 3)), la = id_ == 25899 || len > 0 ? std::max(8.0, std::min(prr * 0.4, 8 + len * 3)) : 0;
            QPainterPath e; QPointF A;
            if (perp || id_ == 25901) { A = P0 + QPointF(sgn * ra, 0); e.moveTo(A); e.lineTo(P0); }
            else { QPointF ac = P0 + QPointF(sgn * ra, 0); e = arcPath(ac, ra, id ? -M_PI / 2 : M_PI / 2, id ? 0 : M_PI); A = e.pointAtPercent(0); }
            QPointF S = A + QPointF(sgn * la, 0);
            if (centre || id_ == 25900) S = c;
            QPainterPath full; full.moveTo(S); full.lineTo(A); full.connectPath(e);
            movePath(g, full, id_ == 25900 || id_ == 25901 ? NEGC : FEED);
            toolTop(g, S, tr * 0.6);
            if (id_ == 25898) dim(g, P0, P0 + QPointF(sgn * ra, 0), num(clr));
            if (id_ == 25899) dim(g, A + QPointF(0, 6), S + QPointF(0, 6), num(len));
            text(g, QPointF(3, 11), id_ == 25898 ? QString("Arc clearance %1").arg(num(clr)) : id_ == 25899 ? QString("Line length %1").arg(num(len))
                                   : id_ == 25900 ? QString(centre ? "Start at center" : "Start at center: off") : QString(perp ? "Perpendicular entry" : "Perpendicular entry: off"));
            return;
        }
        // section: the helix with its helical entry / exit (25902 top, 25903 bottom) drawn as a widening ramp turn
        const double yt = H * 0.16, yb = H * 0.84, cx = W * 0.45, R = W * 0.3; const int turns = 4;
        const double pp = (yb - yt) / turns, dp = std::min(pp * 0.45, R * 0.18);
        threadBody(g, id, cx, R, yt, yb, pp, dp, 0, W);
        const double hr = id ? R - dp * 1.5 : R + dp * 0.5;
        threadHelix(g, cx, hr, std::min(pp * 0.3, hr * 0.2), yt + pp * 0.25, yb - pp * 0.25, turns, p.thread_rh != 0, FEED);
        const bool on = id_ == 25902 ? top : bot; const double y = id_ == 25902 ? yt + pp * 0.25 : yb - pp * 0.25;
        QPainterPath ramp; const double x0 = cx + hr, dir = id_ == 25902 ? -1 : 1;
        for (int k = 0; k <= 16; k++) { double f = k / 16.0; QPointF q(x0 + f * W * 0.18, y + dir * f * pp * 0.5 - std::sin(f * M_PI) * 3); if (!k) ramp.moveTo(q); else ramp.lineTo(q); }
        if (on) movePath(g, id_ == 25902 ? ramp : ramp.toReversed(), NEGC);
        else { g.setPen(pen1(LEVEL, Qt::DotLine)); g.drawPath(ramp); }
        text(g, QPointF(3, 11), QString(id_ == 25902 ? "Helical entry / exit at top" : "Helical entry / exit at bottom") + (on ? "" : ": off"));
    }

    // ---- Multi Passes 2825 (pf_tmm_pic): the thread's profile in section, one tool position per radial pass
    //      25739 / 25740 off / on, 25738 / 25733 rough number / stepover, 25736 / 25737 finish number / stepover, 25732 spring passes
    void tmmulti(QPainter &g, const CamParams &p, double W, double H) {
        const bool on = id_ == 25739 ? false : id_ == 25740 ? true : V(2945, p.mc_mp_on) != 0;
        const int nr = on ? std::max(0, (int)V(1264, p.mc_mp_nr)) : 0, nf = on ? std::max(1, (int)V(1271, p.mc_mp_nf)) : 1, ns = std::max(0, (int)V(580, 0));
        const double rs = V(1267, p.mc_mp_rs), fs = V(1275, p.mc_mp_fs);
        // a plan of the hole wall's arc (ID): material outside, one path circle per pass (rough green, finish purple, spring dashed red)
        const QPointF c(W / 2, H * 0.55); const double R = std::min(W, H) * 0.42;
        threadPlan(g, true, c, R, W, H);
        const int n = std::min(nr + nf, 10); const double step = R * 0.5 / std::max(1, n);
        for (int i = 0; i < n; i++) {
            const bool fin = i >= n - nf; const double r = R * 0.45 + step * (i + 1);
            const bool hl = (id_ == 25738 || id_ == 25733) ? !fin : (id_ == 25736 || id_ == 25737) ? fin : false;
            g.setPen(pen1(hl ? NEGC : fin ? FIN : FEED)); g.setBrush(Qt::NoBrush); g.drawEllipse(c, r, r);
        }
        const double rl = R * 0.45 + step * n;
        if (ns > 0 || id_ == 25732) { g.setPen(pen1(id_ == 25732 ? NEGC : FIN, Qt::DashLine)); g.drawEllipse(c, rl + 2, rl + 2); }
        if (id_ == 25733 && n >= 2) dim(g, c + QPointF(0, -(R * 0.45 + step)), c + QPointF(0, -(R * 0.45 + 2 * step)), num(rs), true);
        if (id_ == 25737 && n >= 2) dim(g, c + QPointF(0, -(rl - step)), c + QPointF(0, -rl), num(fs), true);
        text(g, QPointF(3, 11), !on ? QString("Multi passes off") : id_ == 25732 ? QString("%1 spring pass%2").arg(ns).arg(ns == 1 ? "" : "es")
                               : QString("%1 rough, %2 finish").arg(nr).arg(nf));
    }

    // ---- the point-based Toolpath Type page 2800 (TMUI-4): one example of each type, in section (Drill, Helix Bore, Thread Mill) or in
    //      plan (Circle Mill, Point) - an illustration of the type picked, not of the op's values
    void pttype(QPainter &g, double W, double H) {
        const int t = id_ - 25934;
        static const char *NM[5] = { "Drill", "Circle Mill", "Point", "Helix Bore", "Thread Mill" };
        if (t == 1 || t == 2) {                                   // plan
            QRectF b(8, 18, W - 16, H - 26);
            QPainterPath m; m.addRect(b);
            if (t == 1) {
                const QPointF c = b.center(); const double R = std::min(b.width(), b.height()) * 0.36;
                QPainterPath h; h.addEllipse(c, R, R); material(g, m.subtracted(h));
                g.setPen(pen1(OUTL)); g.drawEllipse(c, R, R);
                const double tr = R * 0.22;
                QPainterPath sp; for (int k = 0; k <= 96; k++) { double f = k / 96.0, a = f * 4 * M_PI, r = (R - tr) * std::min(1.0, f * 1.6);
                    QPointF q = c + QPointF(r * std::cos(a), r * std::sin(a)); if (!k) sp.moveTo(q); else sp.lineTo(q); }
                movePath(g, sp, FEED);
                toolTop(g, c + QPointF(R - tr, 0), tr);
            } else {
                material(g, m);
                const QPointF P[4] = { QPointF(b.left() + b.width() * 0.18, b.top() + b.height() * 0.7), QPointF(b.left() + b.width() * 0.42, b.top() + b.height() * 0.3),
                                       QPointF(b.left() + b.width() * 0.66, b.top() + b.height() * 0.62), QPointF(b.left() + b.width() * 0.86, b.top() + b.height() * 0.26) };
                for (int i = 0; i < 3; i++) stroke(g, P[i], P[i + 1], i == 1 ? FEED : RAPID, i != 1);
                g.setPen(pen1(INK)); for (const QPointF &q : P) { g.drawLine(q - QPointF(4, 4), q + QPointF(4, 4)); g.drawLine(q - QPointF(-4, 4), q + QPointF(-4, 4)); }
                toolTop(g, P[3], 7);
            }
        } else {                                                  // section: a block with the hole, the tool above / in it
            const double top = H * 0.42, bot = H * 0.92, cx = W / 2, R = W * 0.12;
            if (t == 4) {
                const double pp = (bot - top) / 7;
                threadBody(g, true, cx, R, top, bot, pp, pp * 0.35, 0, W);
                threadHelix(g, cx, R * 0.55, std::min(pp * 0.3, R * 0.15), top + pp * 0.5, bot - pp * 0.5, 5, true, FEED);
                threadTool(g, QPointF(cx, bot - pp * 0.5), R * 0.9, pp, 3, top - 8, false);
            } else {
                const double hb = t == 0 ? bot - (bot - top) * 0.45 : bot - (bot - top) * 0.1;
                QPainterPath m; m.addRect(QRectF(3, top, W - 6, bot - top));
                QPainterPath h; h.moveTo(QPointF(cx - R, top - 1)); h.lineTo(QPointF(cx + R, top - 1)); h.lineTo(QPointF(cx + R, hb));
                if (t == 0) h.lineTo(QPointF(cx, hb + R * 0.6)); else h.lineTo(QPointF(cx, hb));
                h.lineTo(QPointF(cx - R, hb)); h.closeSubpath();
                material(g, m.subtracted(h));
                if (t == 0) {
                    stroke(g, QPointF(cx + R * 1.6, 14), QPointF(cx + R * 1.6, top - 4), RAPID, true);
                    stroke(g, QPointF(cx + R * 1.6, top - 4), QPointF(cx + R * 1.6, hb + R * 0.6), FEED, false);
                    drill(g, QPointF(cx, hb + R * 0.6), R * 1.9, (hb + R * 0.6) - 14, 118);
                } else {
                    const double pp = (hb - top) / 4;
                    threadHelix(g, cx, R * 0.6, std::min(pp * 0.3, R * 0.2), top, hb - 2, 4, true, FEED);
                    endmill(g, QPointF(cx, hb - 2), R * 0.8, hb - 16);
                }
            }
        }
        text(g, QPointF(3, 11), NM[std::clamp(t, 0, 4)]);
    }

    // ---- Linking 2837 (0x6530): the thread mill above a tapped hole, the levels Clearance / Feed plane / Top of thread / Thread depth
    //      with a leader to each row (no Retract: the page has none)
    void tmlink(QPainter &g, const CamParams &p, double W, double H) {
        const double kx = W / 183.0, ky = H / 453.0;
        auto P = [&](double x, double y) { return QPointF(x * kx, y * ky); };
        const double LV[5] = { 196, 0, 272, 328, 420 }, COL[5] = { 140, 0, 152, 158, 164 };
        const char *TAG[5] = { "C", "", "F", "T", "D" };
        const double pp = 16 * ky;
        threadBody(g, true, 71 * kx, 40 * kx, LV[3] * ky, LV[4] * ky, pp, 6 * kx, 0, 132 * kx);
        threadTool(g, P(71, LV[0]), 26 * kx, 10 * ky, 3, 150 * ky, false);
        for (int i : { 0, 2, 3, 4 }) { g.setPen(pen1(LEVEL, Qt::DotLine)); g.drawLine(P(i == 3 || i == 4 ? 112 : 34, LV[i]), P(COL[i], LV[i])); }
        stroke(g, P(62, LV[0] + 2), P(62, LV[2] - 1), RAPID, true); stroke(g, P(62, LV[2] + 1), P(62, LV[4] - 4), FEED, false);
        stroke(g, P(80, LV[4] - 4), P(80, LV[2] + 1), FEED, false); stroke(g, P(80, LV[2] - 1), P(80, LV[0] + 2), RAPID, true);
        const double tagR = 6, tagX = 183 - tagR - 1;
        QFont f = font(); f.setPixelSize(std::max(7, (int)std::lround(8 * ky))); f.setBold(true); g.setFont(f);
        for (int i : { 0, 2, 3, 4 }) {
            double ry = LV[i];
            if (rows_[i]) { QPoint c = mapFromGlobal(rows_[i]->mapToGlobal(rows_[i]->rect().center())); ry = c.y() / ky; }
            ry = std::clamp(ry, tagR + 1.0, 453.0 - tagR - 1);
            QPainterPath lp; const double r = 3, x = COL[i], y0 = LV[i], d = ry < y0 ? -1 : 1;
            lp.moveTo(P(x - r, y0));
            if (std::fabs(ry - y0) > 2 * r) { lp.quadTo(P(x, y0), P(x, y0 + d * r)); lp.lineTo(P(x, ry - d * r)); lp.quadTo(P(x, ry), P(x + r, ry)); }
            else lp.lineTo(P(x, ry));
            lp.lineTo(P(tagX - tagR, ry));
            g.setPen(pen1(rows_[i] && !rows_[i]->isEnabled() ? LEVEL : INK)); g.setBrush(Qt::NoBrush); g.drawPath(lp);
            QRectF tc(P(tagX - tagR, ry - tagR), P(tagX + tagR, ry + tagR));
            g.setBrush(Qt::white); g.drawEllipse(tc); g.setBrush(Qt::NoBrush); g.drawText(tc, Qt::AlignCenter, TAG[i]);
        }
        (void)p;
    }
};

} // namespace

namespace OpDiagram {
QWidget *make(QWidget *parent, const QRect &r, const QString &file) {
    Kind k = kindOf(file); if (k == K_NONE || r.isEmpty()) return nullptr;
    static const QRegularExpression re("_(\\d+)\\.png$"); int id = re.match(file).captured(1).toInt();
    return new Diagram(parent, r, k, id);
}
// the type list's 24 x 24 images (2800's list 25468: opmanres PNG 25062..25066 Drill / Circle Mill / Point / Helix Bore / Thread Mill)
QPixmap typeIcon(int id) {
    const int t = id - 25062; if (t < 0 || t > 4) return QPixmap();
    QPixmap pm(48, 48); pm.setDevicePixelRatio(2); pm.fill(Qt::transparent);
    QPainter g(&pm); g.setRenderHint(QPainter::Antialiasing);
    const QPointF c(12, 12);
    if (t == 1) { g.setPen(pen1(OUTL)); g.setBrush(QColor(220, 230, 240)); g.drawEllipse(c, 9, 9);
                  QPainterPath sp; for (int k = 0; k <= 40; k++) { double f = k / 40.0, a = f * 3 * M_PI, r = 6.5 * f; QPointF q = c + QPointF(r * std::cos(a), r * std::sin(a)); if (!k) sp.moveTo(q); else sp.lineTo(q); }
                  g.setBrush(Qt::NoBrush); g.setPen(pen1(FEED)); g.drawPath(sp); }
    else if (t == 2) { const QPointF P[3] = { QPointF(4, 18), QPointF(11, 6), QPointF(20, 14) };
                  g.setPen(pen1(RAPID, Qt::DashLine)); g.drawLine(P[0], P[1]); g.setPen(pen1(FEED)); g.drawLine(P[1], P[2]);
                  g.setPen(pen1(INK)); for (const QPointF &q : P) { g.drawLine(q - QPointF(2.5, 2.5), q + QPointF(2.5, 2.5)); g.drawLine(q - QPointF(-2.5, 2.5), q + QPointF(-2.5, 2.5)); } }
    else {
        material(g, poly({ QPointF(1, 11), QPointF(23, 11), QPointF(23, 23), QPointF(1, 23) }));
        g.setPen(Qt::NoPen); g.setBrush(Qt::white); g.drawRect(QRectF(8, 10.5, 8, t == 0 ? 9 : 10)); g.setBrush(Qt::NoBrush);
        if (t == 0) drill(g, QPointF(12, 21), 6, 20, 118);
        else if (t == 3) { endmill(g, QPointF(12, 19.5), 4, 19); g.setPen(pen1(FEED)); for (double y = 12; y < 20; y += 3) g.drawLine(QPointF(8.5, y + 1.5), QPointF(15.5, y)); }
        else { g.setPen(pen1(OUTL)); for (double y = 11; y < 21; y += 2.5) { g.drawLine(QPointF(8, y), QPointF(9.5, y + 1.25)); g.drawLine(QPointF(16, y), QPointF(14.5, y + 1.25)); }
               QLinearGradient gr(QPointF(10, 0), QPointF(14, 0)); gr.setColorAt(0, STEEL2); gr.setColorAt(0.45, STEEL1); gr.setColorAt(1, STEEL2);
               g.setBrush(gr); g.drawRect(QRectF(10.5, 1, 3, 19)); g.setBrush(Qt::NoBrush); }
    }
    return pm;
}
void setRow(QWidget *d, int i, QWidget *row) { if (auto *x = dynamic_cast<Diagram *>(d)) x->setRow(i, row); }
void updateAll() {
    auto &l = all(); l.removeAll(QPointer<QWidget>());
    for (auto &w : l) if (w) w->update();
}
}
