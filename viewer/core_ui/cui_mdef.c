/* cui_mdef.c - the Machine Definition Manager (Machine > Machine Definition; mcmachinedef CMachineToolMgr, dialog 1177) and the
 * component property sheet (CComponentDlg, dialog 1178), read-only (formats/machine_def_ui.md; user decision MD-1 (3)).
 *
 * The dialog shows an MdefView (viewer/mdef_view.h) a machine definition reader fills; this file applies the decoded rules on top
 * of it: the title (InitDlgTitle FUN_18010b420), which controls are shown (FUN_18010a0d0), the unused component groups
 * (FUN_18010ae90 / AddAvailableGroup FUN_180109270 over CMachineInterfaceParams::InitGroupInfo), the post combo and folder
 * (FUN_18010a690), the component library list (FUN_18010a4d0), the tree (CMDMMachineTreeCtrl::Build @0x180150ec0), the type
 * strings / page lists of the component classes (TypeStrID, InitDialogIDs, InitTabIDs) and the toolbar (FUN_18010bb50).
 * Read-only (MDU-2 PENDING, formats/user_decisions.md): every editing control, toolbar button and menu command is greyed; OK and
 * Cancel close without writing anything; Properties opens the sheet with the component's name and its tabs (the pages' contents:
 * NOT DECODED, machine_def_ui.md 4). */
#include "core_ui.h"
#include "../mdef_view.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <unistd.h>
#include "../paths.h"
/* LP-PATH-1: the stored paths shown as host paths (paths.h path_for_display) */
static const char *disp(const char *p) { static char b[4][2048]; static int k; k = (k + 1) & 3; if (!p[0]) return p; return path_for_display(p, b[k], sizeof b[k]); }

#include "cui_mdef_tmpl.inc"

int md_open, md_props_open, md_props_tab;
static MdefView V;
static int group_mode;                                    /* dialog +0xa4a0: opened from a group (Group Properties > Edit) */
static int sel_row = -1, props_row = -1;

const MdTmpl *md_tmpl(int id) { for (int i = 0; MD_TMPL[i].id; i++) if (MD_TMPL[i].id == id) return &MD_TMPL[i]; return 0; }
const MdMenuItem *md_menu(int id) { for (int i = 0; MD_MENUS[i].id; i++) if (MD_MENUS[i].id == id) return MD_MENUS[i].items; return 0; }

void mdv_free(MdefView *v) {
    for (int i = 0; v->node && i < v->nnode; i++) free(v->node[i].params);
    for (int i = 0; v->rec && i < v->nrec; i++) free(v->rec[i].ent);
    free(v->rec);
    free(v->posts); free(v->post_none); free(v->lib); free(v->node);
    memset(v, 0, sizeof *v);
}

/* ---- the component classes (machine_def_ui.md 3.1): factory type -> TypeStrID text, InitDialogIDs pages, InitTabIDs titles */
#define GEO 1                                             /* CMachineComponent::InitDialogIDs: 1184 1266 1185 1186 1183 1205 */
static const struct { int type; const char *cls, *str, *str1; int geo, p[4], tabs; } CT[] = {
    /* tabs: bit 0 Parameters (2079), 1 Geometry (2080), 2 Position/Orientation On Machine (2081), 3 2525 (MTTurret, second) */
    { 1,   "CStockComponent",          "Stock", 0,                GEO, { 1277 }, 6 },
    { 2,   "CMiscComponent",           "Miscellaneous", 0,        GEO, { 1224 }, 6 },
    { 3,   "CMachineBaseComponent",    "Machine Base", 0,         GEO, { 1224 }, 6 },
    { 4,   "CLinearAxisComponent",     "Linear Axis", 0,          GEO, { 1219, 1224 }, 7 },
    { 5,   "CRotaryAxisComponent",     "Rotary Axis", 0,          GEO, { 1220, 1224 }, 7 },
    { 6,   "CGuideBushingComponent",   "Guide Bushing", 0,        GEO, { 1224 }, 6 },
    { 100, "CRectTableComponent",      "Machine Table", 0,        GEO, { 1224 }, 6 },
    { 102, "CWireTableComponent",      "Wire EDM Table", 0,       GEO, { 1224 }, 6 },
    { 103, "CFixtureComponent",        "General Fixture", 0,      GEO, { 1224 }, 6 },
    { 106, "CChuckComponent",          "Chuck", "Collet Chuck",   0,   { 1188, 1181, 1224 }, 7 },
    { 107, "CChuckJawsComponent",      "Chuck Jaws", "Collet",    0,   { 1199 }, 2 },
    { 201, "CToolComponent",           "Tool", 0,                 GEO, { 1267, 1224 }, 7 },
    { 203, "CMultiHeadComponent",      "Router Spindle", 0,       0,   { 1232, 1233, 1273 }, 7 },
    { 204, "CMultiHeadPiggyComponent", "Router PiggyBack Spindle", 0, 0, { 1232, 1233, 1273 }, 7 },
    { 205, "CUpperGuideComponent",     "Upper Wire Guide", 0,     GEO, { 1253, 1224 }, 7 },
    { 206, "CLowerGuideComponent",     "Lower Wire Guide", 0,     GEO, { 1224 }, 6 },
    { 207, "MdToolLocator",            "Tool Locator", 0,         GEO, { 2396 }, 3 },
    { 301, "CToolSpindleComponent",    "Tool Spindle", 0,         GEO, { 1224 }, 7 },
    { 303, "CTurretComponent",         "Turret", 0,               0,   { 1187, 1224 }, 7 },
    { 304, "CAggregateComponent",      "Aggregate", 0,            0,   { 1229, 1228, 1272 }, 7 },
    { 305, "CDrillBlockComponent",     "Drill Block", 0,          0,   { 1231, 1230, 1271 }, 7 },
    { 306, "CGangToolComponent",       "Gang Tool", 0,            0,   { 1268, 1224 }, 7 },
    { 307, "MTTurretComponent",        "Turret", 0,               0,   { 1180, 2394, 1187, 1224 }, 15 },
    { 400, "CATCComponent",            "Automatic Tool Changer", 0, 0, { 1225, 1224 }, 7 },
    { 401, "CTailstockComponent",      "Tailstock", 0,            0,   { 1182, 1189, 1224 }, 7 },
    { 402, "CLatheCenterComponent",    "Center", 0,               0,   { 1197 }, 2 },
    { 403, "CSteadyRestComponent",     "Steady Rest", 0,          0,   { 1198, 1224 }, 7 },
    { 404, "MdMTTailstock",            "MT Tailstock", 0,         GEO, { 0 }, 7 },
};
/* tabs: CMachineComponent::InitTabIDs @0x18008d140 = 2079 / 2080 / 2081; the overrides (l.116777-324542): ChuckJaws / LatheCenter
   2080; Fixture / GuideBushing / LowerGuide / MachineBase / Misc / RectTable / Stock / WireTable 2080 + 2081; MdToolLocator 2079 +
   2080; Turret 2079-2081; MTTurret 2079 + 2525 + 2080 + 2081. The rest (no override): the base's three. */
static int ct_find(int type) { for (unsigned i = 0; i < sizeof CT / sizeof CT[0]; i++) if (CT[i].type == type) return (int)i; return -1; }
const char *md_type_str(int type, int variant) {
    int k = ct_find(type);
    if (k < 0) return "";                                  /* other types: NOT DECODED */
    return variant == 1 && CT[k].str1 ? CT[k].str1 : CT[k].str;
}
const char *md_type_class(int type) { int k = ct_find(type); return k < 0 ? "" : CT[k].cls; }
/* a component's tree image (the classes' ImageIndex overrides, machine_def_ui.md 3.1): an index into the tree's image lists
   (CMachineTreeCtrl::BuildTVImageLists @18012b590); -1 = NOT DECODED (307 MTTurretComponent has no override of its own listed) */
int md_type_image(int type) {
    static const int T[][2] = { { 1, 0x31 }, { 2, 0x32 }, { 3, 0x33 }, { 4, 0x34 }, { 5, 0x35 }, { 6, 0x48 }, { 100, 0x36 }, { 102, 0x41 },
        { 103, 0x49 }, { 106, 0x37 }, { 107, 0x44 }, { 201, 0x46 }, { 203, 0x3f }, { 204, 0x40 }, { 205, 0x42 }, { 206, 0x43 }, { 207, 0x4a },
        { 301, 0x39 }, { 303, 0x3a }, { 304, 0x3d }, { 305, 0x3e }, { 306, 0x47 }, { 400, 0x38 }, { 401, 0x3b }, { 402, 0x45 }, { 403, 0x3c },
        { 404, 0x4b } };
    for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) if (T[i][0] == type) return T[i][1];
    return -1;
}
/* the tree's image bitmaps (mcmachinedef.dll @0x1803195b0 32 px / @0x1803196f0 16 px, 78 each; mcmachinedefres.dll BITMAP ids).
   The size: DAT_1803683c4 (.bss, 0 at start = the 32 px lists; menu 32847 Large icons = 0, 32848 Small icons = 3, CMDMMachineTreeCtrl
   ::Build @180150ec0 picks +0x358 / +0x368) */
static const unsigned short TREE32[78] = { 1296, 1297, 1298, 1299, 1300, 1301, 1302, 1303, 1304, 1306, 1305, 1307, 1308, 1309, 1310, 1311,
    1312, 1313, 1427, 1314, 1420, 1421, 1422, 1424, 1423, 1425, 1426, 1379, 1380, 1381, 1382, 1383, 1384, 1385, 1386, 1388, 1387, 1389, 1390,
    1391, 1392, 1393, 1636, 1637, 1638, 1640, 1639, 1641, 1642, 1522, 1492, 1493, 1494, 1495, 1496, 1502, 1510, 1511, 1513, 1517, 1519, 1514,
    1515, 1516, 1516, 1498, 1520, 1521, 1503, 1518, 1523, 1524, 1505, 1499, 2512, 2514, 2527, 2539 };
static const unsigned short TREE16[78] = { 1315, 1316, 1317, 1318, 1319, 1320, 1321, 1322, 1323, 1325, 1324, 1326, 1327, 1328, 1329, 1330,
    1331, 1332, 1333, 1428, 1429, 1430, 1432, 1431, 1433, 1434, 1435, 1394, 1395, 1396, 1397, 1398, 1399, 1400, 1401, 1403, 1402, 1404, 1405,
    1406, 1407, 1408, 1643, 1644, 1645, 1647, 1646, 1648, 1649, 1576, 1525, 1526, 1527, 1528, 1529, 1535, 1543, 1544, 1546, 1550, 1552, 1547,
    1548, 1549, 1549, 1531, 1569, 1570, 1536, 1551, 1582, 1583, 1538, 1532, 2513, 2515, 2531, 2538 };
static int tree_small;                                    /* DAT_1803683c4 != 0 */
int md_tree_small(void) { return tree_small; }
void md_tree_size(int small) { tree_small = small != 0; }   /* menu 32847 / 32848 (FUN_18010f880): the flag, then Build */
int md_tree_bitmap(int image) { return image < 0 || image >= 78 ? 0 : (tree_small ? TREE16 : TREE32)[image]; }
/* the state images: BuildStateImageLists @180151320, 32 x 16 0x5bf / 0x5c0 / 0x5c1, 24 x 12 0x611 / 0x612 / 0x613 (index 0..2) */
int md_state_bitmap(int state) { return state < 0 || state > 2 ? 0 : (tree_small ? 0x611 : 0x5bf) + state; }
/* InitDialogIDs (machine_def_ui.md 3.1): "geo" = the base's geometry pages (CMachineComponent::InitDialogIDs @0x18008cd80), then
   the class's own */
int md_type_pages(int type, int *pages, int max) {
    static const int geo[6] = { 1184, 1266, 1185, 1186, 1183, 1205 };
    int k = ct_find(type), n = 0;
    if (k < 0) return 0;
    if (CT[k].geo) for (int i = 0; i < 6 && n < max; i++) pages[n++] = geo[i];
    for (int i = 0; i < 4 && CT[k].p[i] && n < max; i++) pages[n++] = CT[k].p[i];
    return n;
}
int md_type_tabs(int type, const char **titles, int max) {
    int k = ct_find(type), n = 0, t = k < 0 ? 7 : CT[k].tabs;
    if (t & 1 && n < max) titles[n++] = "Parameters";
    if (t & 8 && n < max) titles[n++] = "Tool Locator Positions";   /* MTTurret: 0x9dd = string 2525 */
    if (t & 2 && n < max) titles[n++] = "Geometry";
    if (t & 4 && n < max) titles[n++] = "Position/Orientation On Machine";
    return n;
}

/* ---- the page each tab shows (machine_def_ui.md 4.1): CMachineComponent::ShowTabDlg @18008fcf0 (CTurretComponent @1800cf7d0;
   CChuckJawsComponent @180097bf0 / CLatheCenterComponent @1800a6c70: the geometry page only) - 2079 the dialog's +0x16f0 page
   (CreateParamsDlg, template ParamsIDD), 2080 the geometry page (FUN_180099790 by GeoType), 2081 +0x1700 (CreatePosnOrientDlg,
   PosnOrientIDD), 2525 (0x9dd) the additional page (CreateAdditionalParamsDlg, AdditionalParamsIDD) */
static int params_idd(int type, int ext) {   /* the ParamsIDD overrides; CMachineComponent::ParamsIDD @18008dd10 = 0 */
    static const int T[][2] = { { 4, 1219 }, { 5, 1220 }, { 106, 1181 }, { 201, 1267 }, { 203, 1232 }, { 204, 1248 }, { 205, 1253 },
        { 207, 2396 }, { 303, 1180 }, { 307, 2519 }, { 304, 1228 }, { 305, 1231 }, { 306, 1268 }, { 400, 1225 }, { 401, 1182 }, { 403, 1198 } };
    if (type == 301) return ext ? -1 : 1226;              /* CToolSpindleComponent::ParamsIDD @1800ca1c0: 0x4ca; with Mastercam Extensions
                                                             0x94b under a turret / 0x94a under an ATC (Turret() / ATC(): NOT DECODED here) */
    for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) if (T[i][0] == type) return T[i][1];   /* 303 / 307: CTurretComponent @1800ceb50 */
    return 0;
}
static int geo_idd(int type) {   /* the GeoIDD overrides (GeoType 1); CMachineComponent::GeoIDD(int) @18008b7b0 = 0 */
    static const int T[][2] = { { 106, 1188 }, { 107, 1199 }, { 201, 1269 }, { 203, 1233 }, { 204, 1249 }, { 303, 1187 }, { 307, 1187 },
        { 304, 1229 }, { 305, 1230 }, { 401, 1189 }, { 402, 1197 } };
    for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) if (T[i][0] == type) return T[i][1];
    return 0;
}
static int posn_idd(int type) {   /* the PosnOrientIDD overrides; CMachineComponent::PosnOrientIDD @18008dd20 = 0x4c8 (1224) */
    static const int T[][2] = { { 1, 1277 }, { 107, 0 }, { 402, 0 }, { 203, 1273 }, { 204, 1275 }, { 304, 1272 }, { 305, 1271 } };
    for (unsigned i = 0; i < sizeof T / sizeof T[0]; i++) if (T[i][0] == type) return T[i][1];
    return 1224;
}
/* the geometry page by GeoType (params +0x248): FUN_180099790 - 0 1260 "No Geometry", 1 the class's GeoIDD, 2 1183 Solid, 3 1184 Block,
   4 1266 Cylinder, 5 1185 Extrude, 6 1186 Revolved, 7 1205 STL */
static int geo_page(int type, int geo) {
    static const int G[8] = { 1260, 0, 1183, 1184, 1266, 1185, 1186, 1205 };
    if (geo < 0 || geo > 7) return -1;                    /* GeoType not read (ClassEnt components): NOT DECODED */
    return geo == 1 ? geo_idd(type) : G[geo];
}
/* the template of tab K of a component (-1 = NOT DECODED, 0 = none) */
int md_type_tab_page(int type, int geo, int ext, int k) {
    int t = ct_find(type) < 0 ? 7 : CT[ct_find(type)].tabs, ids[4], n = 0;
    if (t & 1) ids[n++] = 2079;
    if (t & 8) ids[n++] = 2525;
    if (t & 2) ids[n++] = 2080;
    if (t & 4) ids[n++] = 2081;
    if (k < 0 || k >= n) return 0;
    switch (ids[k]) {
    case 2079: return params_idd(type, ext);
    case 2525: return 2394;                               /* MTTurretComponent::AdditionalParamsIDD @1801a8230 */
    case 2080: return geo_page(type, geo);
    default: return posn_idd(type);
    }
}

/* ---- group names (CComponentGroup::SetDefaultName @0x1800a25d0, strings 1716-1743) */
static const char *grp_default_name(int cls, int type, int mtype, int vtl) {
    switch (cls) {
    case 0: return "Miscellaneous Components Group";
    case 1: case 100:
        if (type == 0) return "Mill Table Group";
        if (type == 1000) return vtl ? "Lower Spindle Group" : "Left Spindle Group";
        if (type == 1001) return vtl ? "Upper Spindle Group" : "Right Spindle Group";
        if (type == 2000) return "Router Table Group";
        if (type == 3000) return "Wire Table Group";
        break;
    case 2: case 101:
        if (type == 0) return mtype == 4 ? "Cutting Head Group" : mtype == 6 ? "Sinker Head Group" : "Mill Spindle Group";
        if (type == 1000) return vtl ? "Left Lower Tools Group" : "Upper Left Tools Group";
        if (type == 1001) return vtl ? "Right Lower Tools Group" : "Lower Left Tools Group";
        if (type == 1002) return vtl ? "Left Upper Tools Group" : "Upper Right Tools Group";
        if (type == 1003) return vtl ? "Right Upper Tools Group" : "Lower Right Tools Group";
        if (type == 1004) return "Fixed Tools Group";
        if (type == 2000) return "Router Head Group";
        if (type == 3000) return "Upper Wire Guide Group";
        if (type == 3001) return "Lower Wire Guide Group";
        break;
    case 3:
        if (type == 0) return "Pallet Changer Group";
        if (type == 1000) return "Tailstock Group";
        if (type == 1001) return "Steady Rest Group";
        break;
    }
    return "Custom Component Group";                        /* 1716: the name set before the switch */
}
static int grp_mapped(int cls) { return cls == 100 || cls == 101; }   /* DecodeClassAndType: class - 100 < 2 (FUN_18010e950) */

/* CMachineInterfaceParams::GetFirstLastGroupTypes @0x1800fe4d0 */
static void first_last(int mt, int cls, int *a, int *b) {
    *a = *b = 0;
    switch (mt) {
    case 2: if (cls == 1 || cls == 3 || cls == 100) { *a = 1000; *b = 1001; } else if (cls == 2 || cls == 101) { *a = 1000; *b = 1004; } break;
    case 3: if (cls == 3) { *a = 2000; *b = 1999; } else if (cls == 1 || cls == 2 || cls == 100 || cls == 101) { *a = 2000; *b = 2000; } break;
    case 5: if (cls == 1 || cls == 100) { *a = 3000; *b = 3000; } else if (cls == 2 || cls == 101) { *a = 3000; *b = 3001; }
            else if (cls == 3) { *a = 3000; *b = 2999; }
            break;
    }
}

/* ---- derived lists */
static char title_[2 * MDV_PATH + 80];
static char ugrp_txt[64][64]; static int ugrp_cls[64], ugrp_type[64], nugrp;
static const char *ugrp_item[64];
static const char *lib_item[4096]; static int nlib_item;
static char post_txt[64][MDV_PATH]; static const char *post_item[64]; static int post_idx[64], npost_item, post_sel;
static char folder_[MDV_PATH];
static MdRow rows[4096]; static int nrows;

static const char *base_name(const char *p) { const char *s = p; for (const char *q = p; *q; q++) if (*q == '/' || *q == '\\') s = q + 1; return s; }
/* reduce_filename's folder, PathRemoveBackslashA */
static void dir_of(const char *p, char *out, int n) {
    const char *b = base_name(p); int l = (int)(b - p);
    if (l >= n) l = n - 1;
    memcpy(out, p, (size_t)l); out[l] = 0;
    if (l > 0 && (out[l - 1] == '/' || out[l - 1] == '\\') && !(l == 3 && out[1] == ':') && l > 1) out[l - 1] = 0;
}

static int installed(int cls, int type) {   /* CCNCMachine::IsGroupInstalled(class, type): IsClassAndType over the groups */
    for (int i = 0; i < V.nnode; i++) if (V.node[i].kind == MDV_GROUP && V.node[i].grp_class == cls && V.node[i].grp_type == type) return 1;
    return 0;
}
static void build_unused(void) {   /* FUN_18010ae90 over machGUIParams +0x58 (InitGroupInfo @0x1800ff100) */
    static const int classes[6] = { 0, 1, 2, 3, 100, 101 };
    nugrp = 0;
    int t = V.machine_type;
    for (int mt = 0; mt < 7; mt++) for (int c = 0; c < 6; c++) {
        int cls = classes[c], a, b; first_last(mt, cls, &a, &b);
        for (int g = a; g <= b; g++) {
            if (t != 0 && mt != t) continue;
            if (installed(cls, g)) continue;
            /* AddAvailableGroup: machine type 5 / 0 or group type < 3000, not class 3 type 0; no duplicate (LVM_FINDITEM) */
            if (!(t == 5 || t == 0 || g < 3000) || (cls == 3 && g == 0)) continue;
            int dup = 0; for (int k = 0; k < nugrp; k++) dup |= ugrp_cls[k] == cls && ugrp_type[k] == g;
            if (dup || nugrp >= 64) continue;
            if (grp_mapped(cls) && !V.display_mapped) continue;
            const char *nm = (t == 1 || t == 3) && cls == 0 ? "Tool Changer Group" : grp_default_name(cls, g, t, V.vtl);
            snprintf(ugrp_txt[nugrp], sizeof ugrp_txt[0], "%s%s", nm, grp_mapped(cls) ? " (Mapped)" : "");
            ugrp_cls[nugrp] = cls; ugrp_type[nugrp] = g; ugrp_item[nugrp] = ugrp_txt[nugrp]; nugrp++;
        }
    }
}
static void build_posts(void) {   /* FUN_18010a690 */
    npost_item = 0; post_sel = -1; folder_[0] = 0;
    if (V.machine_type == 0) return;
    if (!V.posts_known) { dir_of(V.post_file, folder_, sizeof folder_); return; }   /* the list is the control's: not read (MDU-5) */
    for (int i = 0; i < V.nposts && npost_item < 64; i++) {
        if (V.post_none && V.post_none[i]) continue;
        char hp[2048];
        if (group_mode && access(host_path(V.posts[i], hp, sizeof hp), F_OK) != 0) continue;   /* file_exists: in the group mode only */
        snprintf(post_txt[npost_item], MDV_PATH, "%s", base_name(V.posts[i]));
        post_item[npost_item] = post_txt[npost_item]; post_idx[npost_item] = i; npost_item++;
    }
    if (npost_item == 0) { post_txt[0][0] = 0; post_item[0] = post_txt[0]; post_idx[0] = -1; npost_item = 1; post_sel = 0;
                           /* + PostProcFile = the product's default post folder + extension (dfltPostProc): NOT PORTED (read-only) */ }
    else {
        post_sel = 0;
        for (int k = 0; k < npost_item; k++) if (!strcasecmp(V.posts[post_idx[k]], V.post_file)) post_sel = k;
    }
    dir_of(post_sel >= 0 && post_idx[post_sel] >= 0 ? V.posts[post_idx[post_sel]] : V.post_file, folder_, sizeof folder_);
}
static void build_title(void) {   /* InitDlgTitle FUN_18010b420; truncateFileNameString(40) NOT DECODED: the path in full (MDU-3) */
    const char *cap = md_tmpl(1177)->title;
    if (V.group_name[0]) snprintf(title_, sizeof title_, "%s%s", cap, V.group_name);
    else if (V.saved) {
        const char *lock = V.locked ? "(Read-only)" : "";                                     /* 2276 */
        if (V.machine_type == 0) snprintf(title_, sizeof title_, "Component Library - %s %s", disp(V.file), lock);   /* 1887 */
        else snprintf(title_, sizeof title_, "%s%s %s", cap, disp(V.file), lock);
    } else if (V.machine_type == 0) snprintf(title_, sizeof title_, "Component Library - %s %s", "File not saved", "");   /* 1887, 1692 */
    else snprintf(title_, sizeof title_, "%s %s", cap, "File not saved");                       /* "%s %s", 1692 */
}
/* the tree (CMDMMachineTreeCtrl::Build, AddGroup @0x180150af0, CMachineTreeCtrl::AddComponents / AddComponentTreeItem) */
static int row_of_node[4096];
static void add_row(int node, int parent_row, const char *text, int state, int mapped) {
    if (nrows >= 4096) return;
    MdRow *r = &rows[nrows]; r->node = node; r->parent = parent_row; r->state = state; r->mapped = mapped;
    r->image = V.node[node].kind == MDV_GROUP ? V.node[node].image : md_type_image(V.node[node].type);   /* ImageIndex (vtable +0xf8) */
    snprintf(r->text, sizeof r->text, "%s", text);
    row_of_node[node] = nrows++;
}
static void add_comps(int parent_node) {
    for (int i = 0; i < V.nnode; i++) {
        const MdvNode *n = &V.node[i];
        if (n->kind != MDV_COMP || n->parent != parent_node || row_of_node[parent_node] < 0) continue;
        if (n->type == 307) continue;                     /* AddMtTurretTreeItem / RenderMtTurretChildrenToTree: NOT DECODED */
        char t[200];
        if (n->type == 201) {                             /* "T%1!d! - %2" (106), in a tool locator "Station %1!d!: %2!s!" (137) */
            char u[160]; snprintf(u, sizeof u, "T%d - %s", n->tool_number, n->name);
            if (n->station >= 0 && V.node[parent_node].kind == MDV_COMP && V.node[parent_node].type == 207) snprintf(t, sizeof t, "Station %d: %s", n->station, u);
            else snprintf(t, sizeof t, "%s", u);
        } else snprintf(t, sizeof t, "%s", n->name);
        add_row(i, row_of_node[parent_node], t, n->hidden ? 1 : 2, 0);
        add_comps(i);
    }
}
static void build_tree(void) {
    nrows = 0;
    for (int i = 0; i < V.nnode && i < 4096; i++) row_of_node[i] = -1;
    if (V.nnode == 0 || V.node[0].kind != MDV_BASE) return;   /* 1864 "The machine base is missing" (warning; tree disabled) */
    add_row(0, -1, V.node[0].name, V.node[0].hidden ? 1 : 2, 0);
    for (int i = 1; i < V.nnode; i++) {
        const MdvNode *g = &V.node[i];
        if (g->kind != MDV_GROUP) continue;
        int mapped = grp_mapped(g->grp_class);
        if (mapped && !V.display_mapped) continue;        /* IsMapped && !DisplayMappedParams: left out */
        char t[200];
        const char *nm = (V.machine_type == 1 || V.machine_type == 3) && g->grp_class == 0 ? "Tool Changer Group" : g->name;
        snprintf(t, sizeof t, "%s%s", nm, mapped ? " (Mapped)" : "");   /* Descriptor */
        add_row(i, 0, t, g->hidden ? 1 : 2, mapped);
        add_comps(i);                                     /* rows in display order (the item order under each parent is the same as Build's) */
    }
    add_comps(0);                                         /* components whose parent node is the base itself (none: they hang under groups) */
}
static void rebuild(void) {
    build_title(); build_unused(); build_posts(); build_tree();
    nlib_item = 0;
    for (int i = 0; i < V.nlib && nlib_item < 4096; i++) lib_item[nlib_item++] = V.lib[i].name;
}

/* ---- the dialog */
int md_start(MdefView *v, int group) {
    if (md_open) md_end(0);
    V = *v; memset(v, 0, sizeof *v);                      /* the view is the dialog's now */
    group_mode = group; md_open = 1; md_props_open = 0; sel_row = -1; props_row = -1;
    rebuild();
    if (nrows) sel_row = 0;                               /* Build: TVM_SELECTITEM the root */
    return 1;
}
void md_end(int ok) { (void)ok; md_open = md_props_open = 0; mdv_free(&V); nrows = 0; sel_row = props_row = -1; }   /* read-only: nothing written */
int md_group_mode(void) { return group_mode; }
const char *md_title(void) { return title_; }

/* FUN_18010a0d0: type 0 or Mastercam Extensions hides the control / post block and moves 2407 / 917 up */
int md_compact(void) { return V.from_extensions || V.machine_type == 0; }
int md_shown(unsigned id) {
    const MdTmpl *t = md_tmpl(1177);
    for (int i = 0; i < t->n; i++) if (t->ctl[i].id == id && (t->ctl[i].flags & 1)) return 0;   /* 2408: hidden in the template */
    if (id == 629 || id == 619) return 0;                 /* ShowWindow(0x275 / 0x26b, 0) always */
    if (id == 647 || id == 655 || id == 348 || id == 661 || id == 651 || id == 618 || id == 509) return !md_compact();
    return 1;
}
int md_enabled(unsigned id) {
    if (id == 917) return nrows > 0;                      /* Build: EnableWindow(0) without a machine base */
    if (id == 2 || id == 1) return 1;                     /* OK / Cancel close (read-only) */
    if (id == 123) return 1;                              /* the lists scroll / select; double click (AddGroup) is greyed */
    if (id == 124) return V.lib_file[0] != 0;             /* MapToDlg: enabled with a library path */
    if (id == 548 || id == 1000 || id == 348 || id == 381 || id == 509 || id == 619 || id == 629 || id == 9) return 0;   /* read-only, Help: MDU-2 */
    return 1;
}
int md_checked(unsigned id) {
    if (id == 1000) return V.from_extensions;
    if (id == 629) return 0;                              /* UseTbState: hidden, not modelled */
    return 0;
}
const char *md_text(unsigned id) {
    switch (id) {
    case 548: return V.comment;
    case 655: return disp(V.ctrl_file);
    case 618: return disp(folder_);
    case 378: return disp(V.lib_file);
    }
    const MdTmpl *t = md_tmpl(1177);
    for (int i = 0; i < t->n; i++) if (t->ctl[i].id == id) return t->ctl[i].text;
    return "";
}
int md_items(unsigned id, const char ***items) {
    if (id == 123) { *items = ugrp_item; return nugrp; }
    if (id == 124) { *items = lib_item; return nlib_item; }
    if (id == 509) { *items = post_item; return npost_item; }
    *items = 0; return 0;                                 /* 619: hidden */
}
const char *md_item_sub(unsigned id, int i) {             /* 124's Type column (vtable +0x100 TypeStrID) */
    if (id == 124 && i >= 0 && i < V.nlib) return md_type_str(V.lib[i].type, 0);
    return "";
}
int md_cursel(unsigned id) { return id == 509 ? post_sel : -1; }

/* ---- the toolbar (FUN_18010bb50) */
static const MdTb TB[] = {
    { 392, 0x5b1, "Initialize the database to start building a new CNC machine." }, { 394, 0x5b2, "Load a machine definition from a file." },
    { 396, 0x5b3, "Save the current machine definition file." }, { 398, 0x5ab, "Save machine definition file with a new name." },
    { 0, 0, "" }, { 518, 0x59f, "Manually move the machine axes." },
    { 407, 0x5b4, "View the entire machine in the graphics window." }, { 409, 0x5b5, "View the currently selected component group in the graphics window." },
    { 411, 0x5b6, "View the currently selected machine component in the graphics window." }, { 415, 0x5ba, "Change graphical user interface options." },
    { 0, 0, "" }, { 400, 0x5ac, "Edit general machine parameters." }, { 363, 0x5bb, "Edit the control definition." },
    { 418, 0x5ca, "Edit machine reference positions" }, { 455, 0x61c, "Edit axis combinations" },
    { 457, 0x9e8, "Convert Components with solid geometry to use MCO Meshes" }, { 481, 0x663, "Define names for data streams." },
    { 0, 0, "" }, { 456, 0x61f, "Set password protection" },
};
/* the group mode leaves out the first six (New .. Jog); 457 only with IsMTUserAn(0|1|2) - the mill-turn licence: not ours, left out */
const MdTb *md_tb(int i) {
    int k = 0;
    for (int j = 0; j < (int)(sizeof TB / sizeof TB[0]); j++) {
        if (group_mode && j < 6) continue;
        if (TB[j].cmd == 457) continue;
        if (k++ == i) return &TB[j];
    }
    return 0;
}
int md_tb_count(void) { int n = 0; while (md_tb(n)) n++; return n; }
int md_tb_enabled(int cmd) { (void)cmd; return 0; }      /* every command edits, draws on the machine or needs the database: MDU-2 */

/* ---- the tree */
int md_tree_n(void) { return nrows; }
const MdRow *md_tree_row(int i) { return i >= 0 && i < nrows ? &rows[i] : 0; }
int md_tree_sel(void) { return sel_row; }
void md_tree_select(int row) { if (row >= -1 && row < nrows) sel_row = row; }
/* the right-click menu of a row (OnContextMenu FUN_18010d030): 2341 the machine base, 2347 a group, 2340 a component; -1: 2345 */
int md_row_menu(int row) {
    if (row < 0 || row >= nrows) return 2345;
    const MdvNode *n = &V.node[rows[row].node];
    return n->kind == MDV_BASE ? 2341 : n->kind == MDV_GROUP ? 2347 : 2340;
}
int md_menu_enabled(int menu, int cmd, int row) {
    (void)menu;
    if (cmd == 32794 || cmd == 32802) return row >= 0 && row < nrows && V.node[rows[row].node].kind != MDV_GROUP;   /* Properties */
    if (cmd == 32861 || cmd == 32862) return nrows > 0;   /* Expand all / Collapse all */
    if (cmd == 32847 || cmd == 32848) return 1;           /* Large / Small icons: the tree's image size only */
    return 0;                                             /* the rest edits / draws: MDU-2 */
}


/* ---- the property sheet (dialog 1178) */
int md_props(int row) {   /* CMachineTreeCtrl::EditComponent: a component (or the machine base) row */
    if (row < 0 || row >= nrows || V.node[rows[row].node].kind == MDV_GROUP) return 0;
    props_row = row; md_props_open = 1; md_props_tab = 0;
    return 1;
}
void md_props_close(void) { md_props_open = 0; props_row = -1; }
static const MdvNode *md_props_node(void) { return props_row >= 0 ? &V.node[rows[props_row].node] : 0; }
const char *md_props_name(void) { const MdvNode *n = md_props_node(); return n ? n->name : ""; }
int md_props_tabs(const char **titles, int max) { const MdvNode *n = md_props_node(); return n ? md_type_tabs(n->kind == MDV_BASE ? 3 : n->type, titles, max) : 0; }
int md_props_tab_page(int k) {   /* tab K's page template (-1 NOT DECODED, 0 none) */
    const MdvNode *n = md_props_node();
    return n ? md_type_tab_page(n->kind == MDV_BASE ? 3 : n->type, n->geo_type, V.from_extensions, k) : 0;
}
int md_props_page(void) { return md_props_tab_page(md_props_tab); }
const MdvNode *md_cur_node(void) { return md_props_node(); }   /* for the page values (cui_mdef_pages.c) */
const MdefView *md_cur_view(void) { return &V; }

/* ---- tests */
void md_dump(void) {
    if (!md_open) { printf("    (no machine definition manager)\n"); return; }
    const char **it; int n;
    printf("    mdef title \"%s\" group_mode %d compact %d\n", title_, group_mode, md_compact());
    printf("    mdef 548 \"%s\" 1000 %d/%s 655 \"%s\" shown %d 618 \"%s\" 378 \"%s\"\n", V.comment, V.from_extensions, md_enabled(1000) ? "on" : "off",
           md_text(655), md_shown(655), md_text(618), md_text(378));
    n = md_items(509, &it); printf("    mdef 509%s sel %d:", V.posts_known || V.machine_type == 0 ? "" : " (posts not read)", post_sel); for (int i = 0; i < n; i++) printf(" \"%s\"", it[i]); printf("\n");
    n = md_items(123, &it); printf("    mdef 123 unused groups %d:", n); for (int i = 0; i < n; i++) printf(" [%s]", it[i]); printf("\n");
    n = md_items(124, &it); printf("    mdef 124 library %d%s:", n, md_enabled(124) ? "" : " (off)"); for (int i = 0; i < n; i++) printf(" [%s|%s]", it[i], md_item_sub(124, i)); printf("\n");
    printf("    mdef toolbar:"); for (int i = 0; md_tb(i); i++) printf(" %d", md_tb(i)->cmd); printf("\n");
    for (int i = 0; i < nrows; i++) {
        int d = 0; for (int p = rows[i].parent; p >= 0; p = rows[p].parent) d++;
        const MdvNode *nd = &V.node[rows[i].node];
        printf("    mdef tree %*s%s%s [%s] state %d img %d%s\n", 2 * d, "", rows[i].text, i == sel_row ? " *" : "",
               nd->kind == MDV_BASE ? md_type_str(3, 0) : nd->kind == MDV_GROUP ? "group" : md_type_str(nd->type, nd->variant), rows[i].state, md_tree_bitmap(rows[i].image), rows[i].mapped ? " mapped" : "");
    }
    if (md_props_open) {
        const MdvNode *p = md_props_node(); const char *tt[8]; int nt = md_props_tabs(tt, 8); int pg[16]; int np = md_type_pages(p->kind == MDV_BASE ? 3 : p->type, pg, 16);
        printf("    mdef props \"%s\" name \"%s\" class %s tab %d:", md_tmpl(1178)->title, p->name, md_type_class(p->kind == MDV_BASE ? 3 : p->type), md_props_tab);
        for (int i = 0; i < nt; i++) printf(" [%s]", tt[i]);
        printf(" pages"); for (int i = 0; i < np; i++) printf(" %d", pg[i]); printf(" geo %d page %d\n", p->geo_type, md_props_page());
    }
}
int md_load_stub(const char *path, MdefView *v);         /* cui_mdef_stub.c: TEST STUB, fixtures only */
/* script steps (ours): mdefstub:FIXTURE[,group] (the test stub's view -> the dialog), mdef (dump), mdefsel:ROW, mdefprops[:ROW],
   mdeftab:I, mdefpropsclose, mdefok, mdefcancel; mdefopen:PATH[,group] (a definition file) */
int cui_md_script(const char *st, const char *arg) {
    if (!strcmp(st, "mdefstub")) {
        char p[MDV_PATH]; snprintf(p, sizeof p, "%s", arg ? arg : ""); int g = 0;
        char *c = strrchr(p, ','); if (c && !strcmp(c, ",group")) { *c = 0; g = 1; }
        MdefView v; memset(&v, 0, sizeof v);
        if (!md_load_stub(p, &v)) { printf("    (mdefstub %s: cannot read)\n", p); return 1; }
        md_start(&v, g); return 1;
    }
    if (!strcmp(st, "mdefrun")) {                         /* Machine > Machine Definition (mode 1): the active group's definition file */
        char m[600]; if (!md_run_ribbon(m, sizeof m)) printf("    (mdefrun: %s)\n", m); return 1;
    }
    if (!strcmp(st, "mdefgroup")) {                       /* Group Properties > Edit 467 (mode 0): the part's machine records */
        char e[256]; MdefView v;
        if (!F.grp_rec || !F.path[0] || !mdv_from_part(F.path, F.grp_mach, F.grp_name, &v, e, sizeof e)) { printf("    (mdefgroup: %s)\n", F.grp_rec ? e : "no machine group"); return 1; }
        md_start(&v, 1); return 1;
    }
    if (!strcmp(st, "mdefopen")) {                        /* a definition file through mdef-read's reader (cui_mdef_file.c) */
        char p[MDV_PATH], e[256]; snprintf(p, sizeof p, "%s", arg ? arg : ""); int g = 0;
        char *c = strrchr(p, ','); if (c && !strcmp(c, ",group")) { *c = 0; g = 1; }
        MdefView v;
        if (!mdv_from_file(p, &v, e, sizeof e)) { printf("    (mdefopen: %s)\n", e); mdv_free(&v); return 1; }
        md_start(&v, g); return 1;
    }
    if (!strcmp(st, "mdef")) { md_dump(); return 1; }
    if (!strcmp(st, "mdefsel")) { md_tree_select(arg ? atoi(arg) : -1); return 1; }
    if (!strcmp(st, "mdefprops")) { if (!md_props(arg && *arg ? atoi(arg) : sel_row)) printf("    (mdefprops: no component)\n"); return 1; }
    if (!strcmp(st, "mdeftab")) { const char *tt[8]; int n = md_props_tabs(tt, 8), k = arg ? atoi(arg) : 0; if (md_props_open && k >= 0 && k < n) md_props_tab = k; return 1; }
    if (!strcmp(st, "mdefpropsclose")) { md_props_close(); return 1; }
    if (!strcmp(st, "mdefok") || !strcmp(st, "mdefcancel")) { md_end(!strcmp(st, "mdefok")); return 1; }
    return 0;
}
