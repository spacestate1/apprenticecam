#include <algorithm>
#include "icons.h"
#include <QSvgRenderer>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QCoreApplication>
#include "uilayout.h"
#include "core_bridge.h"
#include <QFile>
#include <QHash>
#include <QImage>
#include <QPainter>
#include <QFont>
#include <QDir>
#include <cstring>
#include <cstdint>

namespace {
QByteArray pack;              // "MCUIICN1" u32 count, then {u16 len, name, u32 len, PNG} (mcamui.c ipack_find)
bool pack_tried = false;
bool pack_off = false;        // --default-icons
QHash<QString, QPair<qint64, int>> pack_index;   // name -> offset, length
struct MapEnt { QString s, l; };
QHash<QString, MapEnt> imap; bool imap_tried = false;
QHash<QString, QImage> img_cache;

void loadPack() {
    if (pack_tried || pack_off) return;
    pack_tried = true;
    QString p = qEnvironmentVariable("MCAMUI_ICON_PACK");
    if (p.isEmpty()) { char b[1100]; p = QString::fromUtf8(qc_config_file(b, sizeof b, "icons.pack")); }
    QFile f(p);
    if (!f.open(QIODevice::ReadOnly)) return;
    pack = f.readAll();
    if (pack.size() <= 12 || memcmp(pack.constData(), "MCUIICN1", 8)) { pack.clear(); return; }
    const unsigned char *d = (const unsigned char *)pack.constData(); size_t n = pack.size(), o = 12;
    uint32_t cnt; memcpy(&cnt, d + 8, 4);
    for (uint32_t i = 0; i < cnt && o + 2 <= n; i++) {
        uint16_t l; memcpy(&l, d + o, 2); o += 2;
        if (o + l + 4 > n) break;
        QString nm = QString::fromUtf8((const char *)d + o, l); o += l;
        uint32_t dl; memcpy(&dl, d + o, 4); o += 4;
        if (o + dl > n) break;
        if (!pack_index.contains(nm)) pack_index.insert(nm, qMakePair((qint64)o, (int)dl));   // first wins (linear search)
        o += dl;
    }
}

QImage loadImage(const QString &file) {             // mcamui.c icon_tex
    if (file.isEmpty()) return QImage();
    auto c = img_cache.find(file); if (c != img_cache.end()) return c.value();
    QImage im;
    QString dir = pack_off ? QString() : qEnvironmentVariable("MCAMUI_ICONS");
    if (pack_off) {}
    else if (!dir.isEmpty()) im.load(QDir(dir).filePath(file));
    else {
        loadPack();
        auto it = pack_index.find(file);
        if (it != pack_index.end()) im.loadFromData((const uchar *)pack.constData() + it->first, it->second, "PNG");
    }
    if (!im.isNull()) im = im.convertToFormat(QImage::Format_ARGB32);
    img_cache.insert(file, im);
    return im;
}

void loadMap() {
    if (imap_tried) return;
    imap_tried = true;
    QFile f(uiDir() + "/icon_map.tsv");
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) return;
    while (!f.atEnd()) {
        QString line = QString::fromUtf8(f.readLine());
        while (line.endsWith('\n') || line.endsWith('\r')) line.chop(1);
        QStringList p = line.split('\t'); if (p.size() < 2) continue;
        if (!imap.contains(p[0])) imap.insert(p[0], MapEnt{ p[1], p.size() > 2 ? p[2] : QString() });
    }
}

// the images of NAME: small, large (mcamui.c icon_resolve)
void resolve(const QString &name, QImage &s, QImage &l) {
    if (name.startsWith("#file:")) { s = loadImage(name.mid(6)); return; }
    if (name.startsWith("#strip:") || name.startsWith("#strip14:")) {   // "#strip:FILE:index" - a 16 (14) px cell
        bool c14 = name[6] == '1'; int cp = c14 ? 14 : 16;
        QString f = name.mid(c14 ? 9 : 7); int c = f.lastIndexOf(':'); if (c < 0) return;
        int cell = f.mid(c + 1).toInt(); f = f.left(c);
        QImage strip = loadImage(f); if (strip.isNull()) return;
        if ((cell + 1) * cp <= strip.width()) s = strip.copy(cell * cp, 0, cp, qMin(cp, strip.height()));
        return;
    }
    loadMap();
    auto it = imap.find(name);
    if (it != imap.end()) { s = loadImage(it->s); l = loadImage(it->l); }
}

QPixmap faded(const QPixmap &p) {                   // greyed controls draw their image faded (icon_tint alpha 80)
    QPixmap o(p.size()); o.fill(Qt::transparent);
    QPainter g(&o); g.setOpacity(80 / 255.0); g.drawPixmap(0, 0, p); g.end();
    return o;
}

// an image drawn into a W x H box keeping its aspect (gallery images are 64 x 32)
QPixmap fit(const QImage &im, int w, int h) {
    QPixmap o(w, h); o.fill(Qt::transparent);
    double s = qMin((double)w / im.width(), (double)h / im.height());
    int dw = qRound(im.width() * s), dh = qRound(im.height() * s);
    QPainter g(&o); g.setRenderHint(QPainter::SmoothPixmapTransform);
    g.drawImage(QRect((w - dw) / 2, (h - dh) / 2, dw, dh), im); g.end();
    return o;
}
}


// a pictogram for a label with no image (ours, 2026-11-23, user: "auto generate them"): chosen by words in the label, drawn
// in the tile's ink colour inside box r. Returns false when no word matches (the tile then shows initials).
static bool has(const QString &t, std::initializer_list<const char *> ws) { for (auto w : ws) if (t.contains(QLatin1String(w))) return true; return false; }
static bool glyph(QPainter &g, const QString &label, QRectF r, const QColor &ink) {
    QString t = label.toLower();
    double u = r.width(), x0 = r.left(), y0 = r.top();
    auto P = [&](double x, double y) { return QPointF(x0 + x * u, y0 + y * u); };   // 0..1 box
    QPen pen(ink, qMax(1.0, u * 0.11), Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    g.setPen(pen); g.setBrush(Qt::NoBrush);
    auto arrow = [&](QPointF a, QPointF b) {
        g.drawLine(a, b); QLineF l(b, a); l.setLength(u * 0.22);
        QLineF h1 = l; h1.setAngle(l.angle() + 30); QLineF h2 = l; h2.setAngle(l.angle() - 30);
        g.drawLine(b, h1.p2()); g.drawLine(b, h2.p2());
    };
    auto poly = [&](std::initializer_list<QPointF> pts) { QPolygonF pg; for (auto q : pts) pg << q; g.drawPolyline(pg); };
    // Chaining dialog buttons (their pack bitmaps are mccoreres_BMP_n: with no pack the label is all there is)
    if (t == "unselect" || t == "unselect all") { g.setBrush(ink); g.drawPolygon(QPolygonF({P(.12, .06), P(.12, .62), P(.27, .48), P(.38, .74), P(.48, .69), P(.37, .44), P(.58, .44)})); g.setBrush(Qt::NoBrush); g.drawLine(P(.62, .62), P(.92, .92)); g.drawLine(P(.92, .62), P(.62, .92)); if (t == "unselect all") g.drawRect(QRectF(P(.5, .08), QSizeF(u * .4, u * .35))); }
    else if (t == "reverse") { arrow(P(.1, .32), P(.9, .32)); arrow(P(.9, .68), P(.1, .68)); }
    else if (t == "back") arrow(P(.9, .5), P(.1, .5));
    else if (t == "forward") arrow(P(.1, .5), P(.9, .5));
    else if (t == "last") { arrow(P(.08, .5), P(.74, .5)); g.drawLine(P(.9, .15), P(.9, .85)); }
    else if (t == "end chain") { QPainterPath e(P(.06, .75)); e.cubicTo(P(.3, .1), P(.5, 1.0), P(.84, .3)); g.drawPath(e); g.setBrush(ink); g.drawEllipse(QRectF(P(.78, .22), QSizeF(u * .17, u * .17))); g.setBrush(Qt::NoBrush); }
    else if (t == "chain" || t == "linked edges" || t == "chain feature") { g.drawRoundedRect(QRectF(P(.04, .3), QSizeF(u * .5, u * .4)), u * .2, u * .2); g.drawRoundedRect(QRectF(P(.46, .3), QSizeF(u * .5, u * .4)), u * .2, u * .2); }
    else if (t == "single" || t == "point") { g.setBrush(ink); g.drawEllipse(QRectF(P(.36, .36), QSizeF(u * .28, u * .28))); g.setBrush(Qt::NoBrush); g.drawLine(P(.5, .05), P(.5, .25)); g.drawLine(P(.5, .75), P(.5, .95)); g.drawLine(P(.05, .5), P(.25, .5)); g.drawLine(P(.75, .5), P(.95, .5)); }
    else if (t == "vector") arrow(P(.12, .88), P(.88, .12));
    else if (t == "polygon") g.drawPolygon(QPolygonF({P(.5, .06), P(.94, .38), P(.78, .9), P(.22, .9), P(.06, .38)}));
    else if (t == "area") { g.setBrush(ink.lighter(180)); g.drawRect(QRectF(P(.1, .15), QSizeF(u * .8, u * .7))); g.setBrush(Qt::NoBrush); }
    else if (t == "partial" || t == "partial loop") { g.drawLine(P(.08, .7), P(.45, .7)); g.drawLine(P(.45, .7), P(.45, .3)); g.setPen(QPen(ink, pen.widthF(), Qt::DotLine)); g.drawLine(P(.45, .3), P(.92, .3)); g.drawLine(P(.92, .3), P(.92, .7)); g.setPen(pen); }
    else if (t == "wireframe") { g.drawRect(QRectF(P(.1, .3), QSizeF(u * .55, u * .55))); g.drawRect(QRectF(P(.32, .1), QSizeF(u * .55, u * .55))); g.drawLine(P(.1, .3), P(.32, .1)); g.drawLine(P(.65, .3), P(.87, .1)); g.drawLine(P(.1, .85), P(.32, .65)); g.drawLine(P(.65, .85), P(.87, .65)); }
    else if (t == "dynamic") { arrow(P(.5, .5), P(.5, .06)); arrow(P(.5, .5), P(.5, .94)); arrow(P(.5, .5), P(.06, .5)); arrow(P(.5, .5), P(.94, .5)); }
    else if (t == "loop") g.drawEllipse(QRectF(P(.1, .2), QSizeF(u * .8, u * .6)));
    else if (t == "face" || t == "from back") { g.setBrush(ink.lighter(170)); g.drawPolygon(QPolygonF({P(.5, .08), P(.9, .28), P(.5, .48), P(.1, .28)})); g.setBrush(Qt::NoBrush); poly({P(.1, .28), P(.1, .7), P(.5, .92), P(.9, .7), P(.9, .28)}); g.drawLine(P(.5, .48), P(.5, .92)); if (t == "from back") g.drawLine(P(.5, .62), P(.5, .62)); }
    else     if (has(t, {"delete", "clear", "remove", "exit", "close"})) { g.drawLine(P(.15, .15), P(.85, .85)); g.drawLine(P(.85, .15), P(.15, .85)); }
    // Backplot (transport and display buttons)
    else if (t.startsWith("play")) { g.setBrush(ink); g.drawPolygon(QPolygonF({P(.25, .12), P(.85, .5), P(.25, .88)})); g.setBrush(Qt::NoBrush); }
    else if (t == "stop") { g.setBrush(ink); g.drawRect(QRectF(P(.2, .2), QSizeF(u * .6, u * .6))); g.setBrush(Qt::NoBrush); }
    else if (t.startsWith("previous stop")) { g.setBrush(ink); g.drawPolygon(QPolygonF({P(.5, .2), P(.5, .8), P(.12, .5)})); g.drawPolygon(QPolygonF({P(.88, .2), P(.88, .8), P(.5, .5)})); g.setBrush(Qt::NoBrush); }
    else if (t.startsWith("next stop")) { g.setBrush(ink); g.drawPolygon(QPolygonF({P(.12, .2), P(.12, .8), P(.5, .5)})); g.drawPolygon(QPolygonF({P(.5, .2), P(.5, .8), P(.88, .5)})); g.setBrush(Qt::NoBrush); }
    else if (t.startsWith("step back")) { g.setBrush(ink); g.drawPolygon(QPolygonF({P(.7, .15), P(.7, .85), P(.2, .5)})); g.setBrush(Qt::NoBrush); g.drawLine(P(.85, .15), P(.85, .85)); }
    else if (t.startsWith("step forward")) { g.setBrush(ink); g.drawPolygon(QPolygonF({P(.3, .15), P(.3, .85), P(.8, .5)})); g.setBrush(Qt::NoBrush); g.drawLine(P(.15, .15), P(.15, .85)); }
    else if (t == "trace mode") { poly({P(.08, .8), P(.3, .3), P(.55, .65), P(.9, .2)}); g.setBrush(ink); g.drawEllipse(QRectF(P(.82, .12), QSizeF(u * .16, u * .16))); g.setBrush(Qt::NoBrush); }
    else if (t == "run mode") { g.setBrush(ink); g.drawPolygon(QPolygonF({P(.2, .1), P(.8, .45), P(.2, .8)})); g.setBrush(Qt::NoBrush); g.drawLine(P(.12, .93), P(.88, .93)); }
    else if (has(t, {"conditional stop"})) { g.drawRect(QRectF(P(.15, .15), QSizeF(u * .7, u * .7))); g.setBrush(ink); g.drawEllipse(QRectF(P(.4, .4), QSizeF(u * .2, u * .2))); g.setBrush(Qt::NoBrush); }
    else if (has(t, {"expand or contract", "expand", "contract"})) { arrow(P(.5, .5), P(.5, .06)); arrow(P(.5, .5), P(.5, .94)); g.drawLine(P(.15, .5), P(.85, .5)); }
    else if (has(t, {"turn off restricted"})) { g.setPen(QPen(ink, pen.widthF(), Qt::DashLine)); g.drawRect(QRectF(P(.1, .15), QSizeF(u * .8, u * .7))); g.setPen(pen); g.drawLine(P(.15, .9), P(.85, .1)); }
    else if (has(t, {"restrict"})) { g.setPen(QPen(ink, pen.widthF(), Qt::DashLine)); g.drawRect(QRectF(P(.1, .15), QSizeF(u * .8, u * .7))); g.setPen(pen); }
    else if (has(t, {"rapid"})) { g.setPen(QPen(ink, pen.widthF(), Qt::DashLine)); g.drawLine(P(.08, .5), P(.7, .5)); g.setPen(pen); arrow(P(.62, .5), P(.92, .5)); }
    else if (has(t, {"duplicates"})) { g.drawLine(P(.15, .15), P(.85, .85)); g.drawLine(P(.85, .15), P(.15, .85)); }   // delete duplicates: the red X
    else if (has(t, {"capture", "copy image", "camera", "snapshot"})) { g.drawRect(QRectF(P(.08, .28), QSizeF(u * .84, u * .56))); g.drawRect(QRectF(P(.34, .14), QSizeF(u * .3, u * .14))); g.drawEllipse(QRectF(P(.34, .4), QSizeF(u * .32, u * .32))); }
    else if (has(t, {"save"})) { g.drawPolygon(QPolygonF({P(.1, .1), P(.78, .1), P(.9, .22), P(.9, .9), P(.1, .9)})); g.drawRect(QRectF(P(.28, .1), QSizeF(u * .38, u * .24))); g.drawRect(QRectF(P(.26, .54), QSizeF(u * .48, u * .36))); }
    else if (has(t, {"calculator", "feed speed"})) { g.drawRect(QRectF(P(.18, .06), QSizeF(u * .64, u * .88))); g.drawRect(QRectF(P(.26, .14), QSizeF(u * .48, u * .2))); for (int i = 0; i < 3; i++) for (int j = 0; j < 3; j++) g.drawPoint(P(.32 + i * .18, .5 + j * .15)); }
    else if (has(t, {"disabled", "not available"})) { g.drawEllipse(QRectF(P(.12, .12), QSizeF(u * .76, u * .76))); g.drawLine(P(.2, .8), P(.8, .2)); }
    else if (has(t, {"hide", "unhide", "visible", "show", "preview"})) { QPainterPath e(P(.04, .5)); e.quadTo(P(.5, -.12), P(.96, .5)); e.quadTo(P(.5, 1.12), P(.04, .5)); g.drawPath(e); g.drawEllipse(QRectF(P(.36, .36), QSizeF(u * .28, u * .28))); if (t.contains("unhide") == false && t.contains("hide")) g.drawLine(P(.12, .9), P(.88, .1)); }
    else if (has(t, {"level", "layer"})) { for (int i = 0; i < 3; i++) g.drawPolygon(QPolygonF({P(.1, .72 - i * .22), P(.5, .52 - i * .22), P(.9, .72 - i * .22), P(.5, .92 - i * .22)})); }
    else if (has(t, {"atp", "wizard", "automatic toolpath"})) { g.drawLine(P(.12, .88), P(.62, .38)); g.drawLine(P(.7, .1), P(.7, .3)); g.drawLine(P(.6, .2), P(.8, .2)); g.drawLine(P(.82, .5), P(.82, .66)); g.drawLine(P(.74, .58), P(.9, .58)); }
    else if (has(t, {"generate"})) { QFont f = g.font(); f.setPixelSize(qMax(7, (int)(u * .62))); f.setBold(true); g.setFont(f); g.setPen(ink); g.drawText(r, Qt::AlignCenter, "G1"); }
    else if (has(t, {"colors", "color codes"})) { for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) { g.setBrush(i == j ? QBrush(ink) : QBrush(ink.lighter(170))); g.drawRect(QRectF(P(.1 + i * .45, .1 + j * .45), QSizeF(u * .35, u * .35))); } g.setBrush(Qt::NoBrush); }
    else if (has(t, {"window"})) { g.setPen(QPen(ink, pen.widthF(), Qt::DashLine)); g.drawRect(QRectF(P(.1, .15), QSizeF(u * .8, u * .7))); g.setPen(pen); }
    else if (has(t, {"document"})) { g.drawPolyline(QPolygonF({P(.3, .08), P(.18, .08), P(.18, .92), P(.82, .92), P(.82, .34)})); g.drawPolygon(QPolygonF({P(.3, .08), P(.82, .34), P(.3, .34)})); g.drawLine(P(.32, .55), P(.68, .55)); g.drawLine(P(.32, .72), P(.68, .72)); }
    else if (has(t, {"info"})) { g.drawEllipse(QRectF(P(.08, .08), QSizeF(u * .84, u * .84))); g.drawLine(P(.5, .44), P(.5, .72)); g.drawPoint(P(.5, .28)); }
    else if (has(t, {"zip"})) { g.drawRect(QRectF(P(.18, .08), QSizeF(u * .64, u * .84))); for (int i = 0; i < 4; i++) g.drawLine(P(.42, .12 + i * .2), P(.58, .12 + i * .2 + .1)); }
    else if (has(t, {"community", "account", "network", "social"})) { g.drawEllipse(QRectF(P(.1, .2), QSizeF(u * .28, u * .28))); g.drawEllipse(QRectF(P(.62, .2), QSizeF(u * .28, u * .28))); g.drawArc(QRectF(P(.0, .55), QSizeF(u * .48, u * .5)), 0, 180 * 16); g.drawArc(QRectF(P(.52, .55), QSizeF(u * .48, u * .5)), 0, 180 * 16); }
    else if (has(t, {"merge", "join", "combine"})) { arrow(P(.05, .2), P(.5, .55)); arrow(P(.05, .8), P(.5, .45)); g.drawLine(P(.5, .5), P(.95, .5)); }
    else if (has(t, {"align"})) { g.drawLine(P(.12, .1), P(.12, .9)); g.drawLine(P(.12, .28), P(.85, .28)); g.drawLine(P(.12, .5), P(.6, .5)); g.drawLine(P(.12, .72), P(.75, .72)); }
    else if (has(t, {"mirror", "flip"})) { g.setPen(QPen(ink, pen.widthF(), Qt::DashLine)); g.drawLine(P(.5, .05), P(.5, .95)); g.setPen(pen);
        g.drawPolygon(QPolygonF({P(.4, .25), P(.4, .75), P(.08, .75)})); g.drawPolygon(QPolygonF({P(.6, .25), P(.6, .75), P(.92, .75)})); }
    else if (has(t, {"flatten", "compress"})) { arrow(P(.5, .05), P(.5, .42)); arrow(P(.5, .95), P(.5, .58)); g.drawLine(P(.1, .5), P(.9, .5)); }
    else if (has(t, {"filter"})) { g.drawPolygon(QPolygonF({P(.08, .12), P(.92, .12), P(.58, .52), P(.58, .88), P(.42, .78), P(.42, .52)})); }
    else if (has(t, {"find", "search"})) { g.drawEllipse(QRectF(P(.1, .1), QSizeF(u * .5, u * .5))); g.drawLine(P(.52, .52), P(.9, .9)); }
    else if (has(t, {"copy", "duplicate", "clone"})) { g.drawRect(QRectF(P(.1, .3), QSizeF(u * .55, u * .6))); g.drawPolyline(QPolygonF({P(.35, .3), P(.35, .1), P(.9, .1), P(.9, .7), P(.65, .7)})); }
    else if (has(t, {"export", "save"})) { arrow(P(.5, .6), P(.5, .08)); poly({P(.1, .6), P(.1, .92), P(.9, .92), P(.9, .6)}); }
    else if (has(t, {"import", "load", "from file", "open"})) { arrow(P(.5, .08), P(.5, .62)); poly({P(.1, .6), P(.1, .92), P(.9, .92), P(.9, .6)}); }
    else if (has(t, {"check", "analy", "inspect", "verify", "valid"})) { poly({P(.12, .55), P(.4, .82), P(.88, .18)}); }
    else if (has(t, {"zoom"})) { g.drawEllipse(QRectF(P(.1, .1), QSizeF(u * .5, u * .5))); g.drawLine(P(.52, .52), P(.9, .9)); g.drawLine(P(.22, .35), P(.48, .35)); }
    else if (has(t, {"select", "pick"})) { g.setBrush(ink); g.drawPolygon(QPolygonF({P(.2, .08), P(.2, .8), P(.38, .62), P(.52, .92), P(.64, .86), P(.5, .58), P(.76, .58)})); }
    else if (has(t, {"print"})) { g.drawRect(QRectF(P(.1, .35), QSizeF(u * .8, u * .35))); g.drawRect(QRectF(P(.28, .1), QSizeF(u * .44, u * .25))); g.drawRect(QRectF(P(.28, .6), QSizeF(u * .44, u * .3))); }
    else if (has(t, {"rename", "edit", "note"})) { g.drawPolygon(QPolygonF({P(.15, .85), P(.2, .62), P(.7, .12), P(.88, .3), P(.38, .8)})); g.drawLine(P(.6, .22), P(.78, .4)); }
    else if (has(t, {"reload", "convert", "change", "update", "migrat", "regenerate", "rotate"})) { g.drawArc(QRectF(P(.12, .12), QSizeF(u * .76, u * .76)), 40 * 16, 270 * 16); arrow(P(.72, .1), P(.88, .3)); }
    else if (has(t, {"cplane", "tplane", "plane"})) { g.drawPolygon(QPolygonF({P(.1, .75), P(.35, .3), P(.92, .3), P(.67, .75)})); arrow(P(.1, .9), P(.1, .55)); }
    else if (has(t, {"view", "cview", "combine views"})) { g.drawPolygon(QPolygonF({P(.5, .08), P(.9, .3), P(.9, .72), P(.5, .94), P(.1, .72), P(.1, .3)})); g.drawLine(P(.5, .5), P(.5, .94)); g.drawLine(P(.5, .5), P(.9, .3)); g.drawLine(P(.5, .5), P(.1, .3)); }
    else if (has(t, {"color", "glossy", "metallic", "dimmed", "impression", "shad", "material"})) { g.setBrush(QBrush(ink.lighter(160))); g.drawEllipse(QRectF(P(.1, .1), QSizeF(u * .8, u * .8))); g.setBrush(ink); g.drawEllipse(QRectF(P(.3, .25), QSizeF(u * .2, u * .2))); g.drawEllipse(QRectF(P(.55, .35), QSizeF(u * .17, u * .17))); g.drawEllipse(QRectF(P(.35, .6), QSizeF(u * .17, u * .17))); }
    else if (has(t, {"image", "picture", "art", "capture"})) { g.drawRect(QRectF(P(.08, .15), QSizeF(u * .84, u * .7))); poly({P(.08, .8), P(.35, .5), P(.55, .7), P(.7, .55), P(.92, .8)}); g.drawEllipse(QRectF(P(.65, .25), QSizeF(u * .14, u * .14))); }
    else if (has(t, {"config", "advanced", "option", "setting", "control", "definition", "machine", "preference"})) {
        g.drawEllipse(QRectF(P(.3, .3), QSizeF(u * .4, u * .4)));
        for (int i = 0; i < 8; i++) { QLineF l(P(.5, .5), P(.5, .06)); l.setAngle(i * 45.0); QLineF a(l.pointAt(.78), l.pointAt(1)); g.drawLine(a); } }
    else if (has(t, {"help", "contents", "about", "feedback", "tip"})) { g.drawArc(QRectF(P(.25, .08), QSizeF(u * .5, u * .45)), 150 * 16, -240 * 16); g.drawLine(P(.5, .52), P(.5, .64)); g.drawPoint(P(.5, .88)); }
    else if (has(t, {"add", "create", "new", "generate", "insert"})) { g.drawLine(P(.5, .12), P(.5, .88)); g.drawLine(P(.12, .5), P(.88, .5)); }
    else if (has(t, {"curve", "spline", "blend", "flow"})) { QPainterPath pp(P(.08, .8)); pp.cubicTo(P(.3, .1), P(.6, 1.0), P(.92, .2)); g.drawPath(pp); }
    else if (has(t, {"arc", "circle", "round", "center"})) { g.drawEllipse(QRectF(P(.12, .12), QSizeF(u * .76, u * .76))); g.drawPoint(P(.5, .5)); }
    else if (has(t, {"line", "edge", "break", "trim"})) { g.drawLine(P(.1, .88), P(.9, .12)); g.setBrush(ink); g.drawEllipse(QRectF(P(.04, .82), QSizeF(u * .13, u * .13))); g.drawEllipse(QRectF(P(.83, .05), QSizeF(u * .13, u * .13))); }
    else if (has(t, {"point", "endpoint", "node", "position"})) { g.setBrush(ink); g.drawEllipse(QRectF(P(.32, .32), QSizeF(u * .36, u * .36))); }
    else if (has(t, {"all", "group", "multi", "many", "duplicates", "resolution", "grid", "list", "chained"})) { for (int i = 0; i < 2; i++) for (int j = 0; j < 2; j++) g.drawRect(QRectF(P(.1 + i * .45, .1 + j * .45), QSizeF(u * .35, u * .35))); }
    else if (has(t, {"solid", "body", "mesh", "surface", "design", "3d", "feature", "face"})) { g.drawPolygon(QPolygonF({P(.5, .08), P(.9, .28), P(.5, .48), P(.1, .28)})); poly({P(.1, .28), P(.1, .7), P(.5, .92), P(.9, .7), P(.9, .28)}); g.drawLine(P(.5, .48), P(.5, .92)); }
    else if (has(t, {"toolpath", "tool", "holder", "mill", "turn", "drill", "cut"})) { g.drawLine(P(.5, .08), P(.5, .6)); g.drawRect(QRectF(P(.35, .05), QSizeF(u * .3, u * .35))); g.drawLine(P(.12, .92), P(.88, .92)); g.drawLine(P(.5, .6), P(.5, .85)); }
    else return false;
    return true;
}

namespace Icons {
void usePack(bool on) { pack_off = !on; img_cache.clear(); }
bool packLoaded() { loadPack(); return !pack.isEmpty(); }

bool hasImage(const QString &name) { QImage s, l; resolve(name, s, l); return !s.isNull() || !l.isNull(); }
QPixmap image(const QString &name) { QImage s, l; resolve(name, s, l); return QPixmap::fromImage(s.isNull() ? l : s); }

// no image: a generated tile (colour from the name, its initials) - mcamui.c draw_icon
QPixmap tile(const QString &name, int w, int h) {
    QPixmap o(w, h); o.fill(Qt::transparent);
    if (h < 10 || w < 10) return o;
    QString nm = name;
    if (nm.startsWith("#file:")) nm = nm.mid(6); else if (nm.startsWith("#strip14:")) nm = nm.mid(9); else if (nm.startsWith("#strip:")) nm = nm.mid(7);
    unsigned hsh = 2166136261u; for (char ch : name.toUtf8()) hsh = (hsh ^ (unsigned char)ch) * 16777619u;
    float hue = (hsh % 360) / 360.0f;
    (void)hue;                                          // (ours, user: "squares with icons, not colors"): neutral grey square, dark ink
    QColor fill(236, 238, 241), edge(160, 166, 175), ink(52, 70, 91);
    int sz = qMin(w, h); QRectF q((w - sz) / 2.0, (h - sz) / 2.0, sz, sz);
    QString ini;                                       // initials of the first two words (letters / digits)
    bool filename = nm != name;                        // an internal image name: no letters
    int bar = nm.lastIndexOf('|'); if (bar >= 0 && bar + 1 < nm.size()) nm = nm.mid(bar + 1);   // "gallery|item": the item
    bool camel = !filename && !nm.contains(' ') && nm.size() > 1 && nm[1].isLower();             // FT function name: OnFileNew
    if (camel && nm.startsWith("On") && nm.size() > 2 && nm[2].isUpper()) nm = nm.mid(2);
    for (int i = 0; !filename && i < nm.size() && ini.size() < 2; i++) {
        QChar c = nm[i], pc = i ? nm[i - 1] : QChar();
        if ((i == 0 || pc == ' ' || pc == '-' || pc == '/' || pc == '_' || (camel && c.isUpper() && pc.isLower())) && c.isLetterOrNumber())
            ini += c.toUpper();
    }
    QPainter g(&o); g.setRenderHint(QPainter::Antialiasing);
    g.setPen(QPen(edge, 1)); g.setBrush(fill);
    g.drawRect(q.adjusted(0.5, 0.5, -0.5, -0.5));
    if (!filename && glyph(g, nm, q.adjusted(sz * 0.2, sz * 0.2, -sz * 0.2, -sz * 0.2), ink)) ini.clear();   // a pictogram, else the initials
    if (!ini.isEmpty()) {
        QFont f = g.font(); f.setPixelSize(sz >= 24 ? 15 : 10); g.setFont(f);   // font_ui 15 / font_tiny 10
        g.setPen(ink); g.drawText(q, Qt::AlignCenter, ini);
    }
    g.end();
    return o;
}
QPixmap tile(const QString &name, int sz) { return tile(name, sz, sz); }

// the fallback icons (ours, user decision I-1): FreeCAD's LGPL icons, bundled as <exe dir>/icons_oss (map.tsv: label or gallery
// item -> SVG, made by tools/oss_icons.py; LICENSES.txt). Used only when the pack has no image for the name.
QHash<QString, QString> oss_map; bool oss_tried = false;
QString ossFile(const QString &name) {
    if (!oss_tried) {
        oss_tried = true;
        QFile f(QCoreApplication::applicationDirPath() + "/icons_oss/map.tsv");
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            while (!f.atEnd()) {
                QString line = QString::fromUtf8(f.readLine()).trimmed(); if (line.isEmpty() || line.startsWith("# ")) continue;   /* '# ' = a comment; keys may start with '#file:' */
                QStringList p = line.split('\t'); if (p.size() >= 2) oss_map.insert(p[0], p[1]);
            }
    }
    QString key = name;
    if (!oss_map.contains(key) && !key.startsWith('#')) {   /* resource names ("#file:..") match exactly only */
        int b = key.indexOf('|'); bool gal = b >= 0; if (gal) key = key.mid(b + 1); int h = key.indexOf('#'); if (h >= 0) key = key.left(h);
        if (gal && oss_map.contains("|" + key)) key = "|" + key;   /* "|name": a gallery item's own entry (a button of that name differs) */
    }
    auto it = oss_map.constFind(key);
    return it == oss_map.constEnd() ? QString() : QCoreApplication::applicationDirPath() + "/icons_oss/" + it.value();
}
QPixmap ossPixmap(const QString &file, int w, int h) {
    QSvgRenderer r(file); if (!r.isValid()) return QPixmap();
    QImage im(w, h, QImage::Format_ARGB32_Premultiplied); im.fill(Qt::transparent);
    QSizeF vb = r.viewBoxF().size(); if (vb.isEmpty()) vb = r.defaultSize();   /* keep the SVG's aspect ratio, centred in the cell (a */
    double k = vb.isEmpty() ? 1.0 : std::min(w / vb.width(), h / vb.height());   /* wide gallery cell would stretch a square icon) */
    QSizeF d = vb.isEmpty() ? QSizeF(w, h) : vb * k;
    QPainter pa(&im); r.render(&pa, QRectF((w - d.width()) / 2, (h - d.height()) / 2, d.width(), d.height())); pa.end();
    return QPixmap::fromImage(im);
}

// a label's fallback image with no tile behind it (ours): the bundled open-source icon, else the pictogram; null = none
QPixmap fallback(const QString &label, int w, int h) {
    QString of = ossFile(label);
    if (!of.isEmpty()) { QPixmap p = ossPixmap(of, w, h); if (!p.isNull()) return p; }
    QPixmap o(w, h); o.fill(Qt::transparent);
    int sz = qMin(w, h); QRectF q((w - sz) / 2.0, (h - sz) / 2.0, sz, sz);
    QPainter g(&o); g.setRenderHint(QPainter::Antialiasing);
    bool ok = glyph(g, label, q.adjusted(sz * 0.1, sz * 0.1, -sz * 0.1, -sz * 0.1), QColor(52, 70, 91)); g.end();
    return ok ? o : QPixmap();
}

QIcon icon(const QString &name, int w, int h) {
    QIcon ic;
    if (name.isEmpty()) return ic;
    QImage s, l; resolve(name, s, l);
    auto add = [&](const QPixmap &p) { ic.addPixmap(p, QIcon::Normal); ic.addPixmap(faded(p), QIcon::Disabled); };
    if (s.isNull() && l.isNull()) {                          /* no pack image: the bundled open-source icon (ours), else the tile */
        QString of = ossFile(name);
        if (!of.isEmpty()) { QPixmap p = ossPixmap(of, w, h); if (!p.isNull()) { add(p); if (w == h && w <= 16) add(ossPixmap(of, 32, 32)); return ic; } }
    }
    if (s.isNull() && l.isNull()) {
        add(tile(name, w, h));
        if (w == h && w <= 16) add(tile(name, 32, 32));
        return ic;
    }
    // k = r.h > 20 && tex[1] ? 1 : tex[0] ? 0 : 1 (draw_icon): large boxes take the large image when there is one
    const QImage &pick = (h > 20 && !l.isNull()) || s.isNull() ? l : s;
    add(fit(pick, w, h));
    if (w == h && w <= 16 && !l.isNull()) add(fit(l, 32, 32));
    if (w == h && w > 20 && !s.isNull()) add(fit(s, 16, 16));
    return ic;
}
}
