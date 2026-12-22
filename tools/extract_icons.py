#!/usr/bin/env python3
"""Build apprenticeCAM's icon pack from YOUR OWN Mastercam 2017 installation.

The repository ships no Mastercam artwork. This script reads the resource DLLs of an installed (licensed) Mastercam,
cuts out the images the program uses and writes them all into ONE pack file. the program (viewer-qt icons.cpp) loads that file at start-up;
without it every command shows a generated letter tile instead.

Usage:  extract_icons.py MASTERCAM_DIR [OUT.pack]
  MASTERCAM_DIR  folder holding ribbonuires.dll, opmanres.dll, mccoreres.dll, mccadutilres.dll (the Mastercam
                 program folder, e.g. "C:\\Program Files\\mcam2017" mounted under Linux)
  OUT.pack       default <config dir>/icons.pack - Linux ~/.config/mcamui, Windows %APPDATA%\\apprenticeCAM (where
                 the program looks; MCAMUI_ICON_PACK overrides)

Images produced (names = what viewer-qt/src/icons.cpp (formerly viewer/mcamui.c) and viewer/ui/icon_map.tsv ask for):
  ribbonuires  BCGP ribbon strips cut per image index (tools/ribbon_extract.py: IDR_BCGP_IMAGE_<strip>_<i>.png,
               gallery IDR_BCGP_IMAGE_PALETTE_*), plus every PNG resource whole as <NAME>.png
  opmanres     Toolpaths-tree image list OPMANRES_TREE_<i>.png (COpMgrTree::LoadImageList: 65 bitmaps, white = clear),
               toolbars opmanres_tb<ID>_<k>.png (TOOLBAR resource cell size; PNG strip, else BITMAP with 192,192,192
               and 255,0,255 = clear), toolbar PNG strips OPMANRES_PNG_<ID>.png
  backplotres  VCR bar toolbar backplotres_tb30000_<k>.png
  mccoreres / mccadutilres / opmanres / backplotres / mcmillres / mcmsurfres / uictrls   every BITMAP as <dll>_BMP_<ID>.png (Analyze
               dialog images, the toolpath parameter dialog's page pictures and the like); for the bitmaps Mastercam draws
               with transparency colour 192,192,192 (UIBitmap::SetTransparencyColor 0xc0c0c0, ImageList_AddMasked
               0xc0c0c0) also <dll>_BMPK_<ID>.png with that colour clear
  mcmachinedefres  every BITMAP; the Machine Definition Manager's toolbar / button images also as _BMPK_ (192,192,192 clear)
               and its tree images as mcmachinedefres_BMPW_<ID>.png (255,255,255 clear)
  mcmillres    every PNG resource as mcmillres_PNG_<ID>.png (UIPNGImage pictures, e.g. the Lead In/Out page)
  opmanres     PNG 25057-25066 as opmanres_PNG_<ID>.png (the Mill Toolpath Type page's 2D HST style icons 25057-25061, the point
               ops' Toolpath Type page 2800 type icons 25062-25066)
  uictrls      GROUP_ICON 7021 / 7022 as uictrls_ICO_<ID>.png (UIVertDialog title-bar expand / contract icon)
  uxsharedresources.dll  the Define Tool wizard's WPF icons (UXSharedResources.g.resources "icons/bitmaps.toolmanager/*.png": the
               Define Tool Geometry page's GAF toolbar, the shank-style buttons, LinkedFields; the resource keys the wizard's baml uses,
               e.g. ImageLinkProfileFromLevel16, map to these files in icons/icons.toolmanager.baml) as uxshared_<lower-case file name>.png
  gafcontrolres.dll  the Define Tool wizard preview's backdrop (GAFControlWindow::SetBackdropPosition: GrBitmap::Load(140, or 141 for
               position 1)): PNG 140 / 141 as gafcontrolres_PNG_<ID>.png
  ubvs.dll     the Simulator's WPF icons (UBVS.g.resources "resources/icons/*", tools/dotnet_resources.py) as
               ubvs_<lower-case file name>.png (.ico: the largest frame)

Pack format (little endian): b"MCUIICN1", u32 count, then per image: u16 name length, name (utf-8),
u32 data length, PNG bytes. Needs Pillow (python3 -m pip install pillow).
"""
import io, os, struct, subprocess, sys, tempfile
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from apppaths import config_dir
from PIL import Image

HERE = os.path.dirname(os.path.abspath(__file__))
TREE_IDS = [0x76, 0x78, 0x61da, 0x7e, 0x6e, 0x61c8, 0x71, 0x61d5, 0xc6, 0x92, 0x61b3, 0xc9, 0x73, 0x7f, 0x106, 0x108,
            0x61b4, 0x138a, 0x7a, 0x209, 0x106, 0x61db, 0x61dd, 0x6401, 0x205, 0x207, 0x61dc, 0x61de, 0x6402, 0x221,
            0x226, 0x61c6, 0x61bc, 0x7d9, 0x7da, 0x7db, 0x24b, 0x7dd, 0x7dc, 0x255, 0x309, 0x30a, 0x30f, 0x310, 0x41c,
            0x311, 0x312, 0x313, 0x314, 0x30e, 0x315, 0x31c, 0xd27, 0xd28, 0x31d, 0xd29, 0x336, 0x61d1, 0x41b, 0x453,
            0x456, 0x6405, 0x6406, 0x640d, 0x6410]   # COpMgrTree::LoadImageList order (image index = position)

# bitmaps Mastercam draws with 192,192,192 transparent (-> <dll>_BMPK_<ID>.png; None = every bitmap of the DLL):
# mccoreres ToolpathDlg::OnInitDialog tree image list 1477 / 1509 / 1498 (ImageList_AddMasked 0xc0c0c0) and the
# InitToolBar / AddDefaultsButtons images; uictrls UIDialog::SetBitmapButtons (SetTransparencyColor 0xc0c0c0);
# mcmillres page pictures whose UIBitmap gets SetTransparent + 0xc0c0c0 (HSTDrillLinkPage / DepthCutsPageBase /
# HST2DCutParametersPageBase stock picture / HSTMultiPassPage / HSTTabPage / pocket rough + finish InitPage); the Plane Selection
# dialog's UIBitmapButtons (mccore CPlaneDlg FUN_180238ff0: SetTransparent + SetTransparencyColor(0xc0c0c0), formats/plane_selection.md)
KEYED = {'mccoreres': {'1477', '1509', '1498', '5699', '9430', '9431', '9433', '9435', '10320', '10501',
                       '5673', '5674', '5675', '5676', '1123', '1124', '1126', '1197', '1198', '1199', '1200'},   # + CPlaneDlg FUN_180238ff0 (Plane Selection 1085)
         'opmanres': {'3451'},   # CPlaneDlg's "Select point" buttons (GetMastercamResourceHandle = opmanres)
         'uictrls': None,
         'mcmillres': {str(i) for i in [25782, 25744, 25745, 25746, 25747, 25947, 25948, 25949] + list(range(25704, 25712))
                       + [25909, 25910, 25739, 25740, 25758, 25764, 25769, 25775, 25817, 25838, 25839]
                       + list(range(0x96f, 0x97f)) + [0x985, 0x10f, 0x112]   # 2D sort page buttons / picture (CPtSort FUN_1801f47a0)
                       + [0x6403, 0x6478, 0x6479, 0x647a, 0x6480, 0x6481, 0x6482, 0x6483]}}   # HSTCtourWallPage::InitPage 0x18015ced0 / HSTRoughTransitionPage SetControlBitmap FUN_18018af80 (SetTransparent, InitPage l.274223)

# mcmachinedefres (the Machine Definition Manager, formats/machine_def_ui.md 2.1 / 3): the toolbar images (FUN_18010bb50,
# ImageList_AddMasked 0xc0c0c0) and the bitmap buttons' 0x5c3 (SetTransparencyColor 0xc0c0c0)
KEYED['mcmachinedefres'] = {str(i) for i in [0x5b1, 0x5b2, 0x5b3, 0x5ab, 0x59f, 0x5b4, 0x5b5, 0x5b6, 0x5ba, 0x5ac, 0x5bb, 0x5ca,
                                             0x61c, 0x9e8, 0x663, 0x61f, 0x620, 0x5c3]}
# bitmaps drawn with white transparent (-> <dll>_BMPW_<ID>.png): the machine tree's image lists (CMachineTreeCtrl::BuildTVImageLists
# @18012b590: the 78 bitmaps of mcmachinedef.dll @0x1803195b0 (32 px) / @0x1803196f0 (16 px), ImageList_AddMasked 0xffffff) and its
# state images (CMDMMachineTreeCtrl::BuildStateImageLists @180151320: 0x5bf-0x5c1 32 x 16, 0x611-0x613 24 x 12, 0xffffff)
MDEF_TREE_32 = [1296, 1297, 1298, 1299, 1300, 1301, 1302, 1303, 1304, 1306, 1305, 1307, 1308, 1309, 1310, 1311, 1312, 1313, 1427, 1314,
                1420, 1421, 1422, 1424, 1423, 1425, 1426, 1379, 1380, 1381, 1382, 1383, 1384, 1385, 1386, 1388, 1387, 1389, 1390, 1391,
                1392, 1393, 1636, 1637, 1638, 1640, 1639, 1641, 1642, 1522, 1492, 1493, 1494, 1495, 1496, 1502, 1510, 1511, 1513, 1517,
                1519, 1514, 1515, 1516, 1516, 1498, 1520, 1521, 1503, 1518, 1523, 1524, 1505, 1499, 2512, 2514, 2527, 2539]
MDEF_TREE_16 = [1315, 1316, 1317, 1318, 1319, 1320, 1321, 1322, 1323, 1325, 1324, 1326, 1327, 1328, 1329, 1330, 1331, 1332, 1333, 1428,
                1429, 1430, 1432, 1431, 1433, 1434, 1435, 1394, 1395, 1396, 1397, 1398, 1399, 1400, 1401, 1403, 1402, 1404, 1405, 1406,
                1407, 1408, 1643, 1644, 1645, 1647, 1646, 1648, 1649, 1576, 1525, 1526, 1527, 1528, 1529, 1535, 1543, 1544, 1546, 1550,
                1552, 1547, 1548, 1549, 1549, 1531, 1569, 1570, 1536, 1551, 1582, 1583, 1538, 1532, 2513, 2515, 2531, 2538]
KEYED_WHITE = {'mcmachinedefres': {str(i) for i in MDEF_TREE_32 + MDEF_TREE_16 + [0x5bf, 0x5c0, 0x5c1, 0x611, 0x612, 0x613]}}


def find_dll(root, name):
    for d, _, files in os.walk(root):
        for f in files:
            if f.lower() == name.lower():
                return os.path.join(d, f)
    return None


def extract(dll, out):
    subprocess.run([sys.executable, os.path.join(HERE, 'pe_resources.py'), dll, '--extract', out],
                   check=True, stdout=subprocess.DEVNULL)


def dib_to_image(data):
    """a BITMAP resource (DIB without file header) -> PIL image"""
    hs = struct.unpack_from('<I', data, 0)[0]
    bpp = struct.unpack_from('<H', data, 14)[0]
    clr = struct.unpack_from('<I', data, 32)[0] if hs >= 36 else 0
    ncol = clr if clr else (1 << bpp if bpp <= 8 else 0)
    bmp = b'BM' + struct.pack('<IHHI', 14 + len(data), 0, 0, 14 + hs + ncol * 4) + data
    return Image.open(io.BytesIO(bmp)).convert('RGBA')


def dib32(data):
    """dib_to_image with the alpha byte of a 32-bit bitmap (the Probing images: an XP image list draws with it)"""
    im = dib_to_image(data)
    if struct.unpack_from('<H', data, 14)[0] != 32:
        return im
    hs, w, h = struct.unpack_from('<Iii', data, 0); a = data[hs + 3:hs + w * abs(h) * 4:4]
    al = Image.frombytes('L', (w, abs(h)), a)
    im.putalpha(al.transpose(Image.FLIP_TOP_BOTTOM) if h > 0 else al)
    return im


def find_pp_res(root):
    """PP_resResources_EN.dll (Renishaw Productivity+, side-by-side assembly Renishaw.ProdPlus.CoreRes): under ROOT or in the Windows
    folder of ROOT's drive"""
    p = find_dll(root, 'PP_resResources_EN.dll')
    d = os.path.abspath(root)
    while not p:
        sx = os.path.join(d, 'Windows', 'WinSxS')
        if os.path.isdir(sx):
            for a in sorted(os.listdir(sx)):
                f = os.path.join(sx, a, 'PP_resResources_EN.dll')
                if a.lower().startswith('amd64_renishaw.prodplus.coreres_') and os.path.exists(f):
                    p = f
            break
        if os.path.dirname(d) == d:
            break
        d = os.path.dirname(d)
    return p


def probing(root, tmp, images):
    """the Probing dialog's images (formats/probe_dialog.md 2): mcproberes' toolbar strips (3002 / 3003 ... 24x24 cells; the 16 colour ones with
    192,192,192 clear) and Renishaw's statement icons 104 + marks 3015 / 3017 (16x16 cells)"""
    for p, prefix in ((find_dll(root, 'mcproberes.dll'), 'mcproberes'), (find_pp_res(root), 'ppres')):
        if not p:
            print('not found: the Probing images of', prefix); continue
        d = os.path.join(tmp, 'prb_' + prefix); extract(p, d); b = os.path.join(d, 'BITMAP')
        for f in (os.listdir(b) if os.path.isdir(b) else []):
            if prefix == 'ppres' and f not in ('104', '3015', '3017'):
                continue
            try:
                data = open(os.path.join(b, f), 'rb').read(); im = dib32(data)
                images['%s_BMP_%s.png' % (prefix, f)] = png_bytes(im if struct.unpack_from('<H', data, 14)[0] == 32 else key_out(im, (192, 192, 192)))
            except Exception as e:
                print('skip', prefix, f, e)


def key_out(im, rgb):
    px = im.load()
    for y in range(im.size[1]):
        for x in range(im.size[0]):
            if px[x, y][:3] == rgb:
                px[x, y] = (0, 0, 0, 0)
    return im


def toolbars(o, prefix, images):
    """TOOLBAR resources cut into cells: <prefix>_tb<ID>_<k>.png (PNG strip, else BITMAP with 192,192,192 and 255,0,255 =
    clear); opmanres PNG strips also whole as OPMANRES_PNG_<ID>.png"""
    tbdir = os.path.join(o, 'TOOLBAR')
    for t in (os.listdir(tbdir) if os.path.isdir(tbdir) else []):
        tb = open(os.path.join(tbdir, t), 'rb').read()
        _, w, h, _ = struct.unpack_from('<4H', tb, 0)
        pp, bp = os.path.join(o, 'PNG', t), os.path.join(o, 'BITMAP', t)
        if os.path.exists(pp):
            strip = Image.open(pp).convert('RGBA'); images['%s_PNG_%s.png' % (prefix.upper(), t)] = open(pp, 'rb').read()
        elif os.path.exists(bp):
            strip = key_out(key_out(dib_to_image(open(bp, 'rb').read()), (192, 192, 192)), (255, 0, 255))
        else:
            continue
        for k in range(strip.size[0] // w):
            images['%s_tb%s_%d.png' % (prefix, t, k)] = png_bytes(strip.crop((k * w, 0, k * w + w, h)))


def png_bytes(im):
    b = io.BytesIO(); im.save(b, 'PNG'); return b.getvalue()


def group_icon(d, gid):
    """GROUP_ICON <gid> + its ICON entries -> .ico bytes (GRPICONDIRENTRY: 12 bytes + u16 icon id, ICONDIRENTRY: 12 + u32
    offset); None when missing"""
    gp = os.path.join(d, 'GROUP_ICON', str(gid))
    if not os.path.exists(gp):
        return None
    g = open(gp, 'rb').read()
    n = struct.unpack_from('<H', g, 4)[0]
    ents, datas = [], []
    for k in range(n):
        e = g[6 + 14 * k: 6 + 14 * k + 14]
        iid = struct.unpack_from('<H', e, 12)[0]
        ip = os.path.join(d, 'ICON', str(iid))
        if not os.path.exists(ip):
            continue
        ents.append(e[:12]); datas.append(open(ip, 'rb').read())
    out = struct.pack('<HHH', 0, 1, len(ents)); off = 6 + 16 * len(ents)
    for e, data in zip(ents, datas):
        out += e[:8] + struct.pack('<I', len(data)) + struct.pack('<I', off); off += len(data)
    return out + b''.join(datas)


def uxshared_icons(root, images):
    """the Define Tool wizard's icons (formats/toolmanager_ui.md 2.5 / 2.6.x: tooldefinepageview.baml GAF toolbar,
    noncuttinggeometryview.baml shank styles) from uxsharedresources.dll's WPF resources -> uxshared_<file>.png"""
    ux = find_dll(root, 'uxsharedresources.dll')
    if not ux:
        print('not found: uxsharedresources.dll (the Define Tool wizard icons are left out)'); return
    from dotnet_resources import read_resources
    for name, tc, val in read_resources(ux):
        low = name.lower()
        if low.startswith('icons/bitmaps.toolmanager/') and low.endswith('.png') and isinstance(val, bytes):
            images['uxshared_%s.png' % os.path.splitext(os.path.basename(low))[0]] = val


def main():
    if len(sys.argv) < 2:
        print(__doc__); sys.exit(1)
    root = sys.argv[1]
    out_pack = sys.argv[2] if len(sys.argv) > 2 else os.path.join(config_dir(), 'icons.pack')
    images = {}                                   # name -> PNG bytes
    with tempfile.TemporaryDirectory() as tmp:
        dlls = {}
        for n in ('ribbonuires.dll', 'opmanres.dll', 'mccoreres.dll', 'mccadutilres.dll', 'mccadres.dll', 'backplotres.dll', 'mcmillres.dll', 'mcmsurfres.dll',
                  'uictrls.dll', 'mcmachinedefres.dll'):
            p = find_dll(root, n)
            if not p:
                print('not found:', n, '(its images are left out)'); continue
            d = os.path.join(tmp, n.split('.')[0]); extract(p, d); dlls[n] = d

        if 'ribbonuires.dll' in dlls:             # ribbon strips cut by image index + whole PNGs
            r = dlls['ribbonuires.dll']; icon_dir = os.path.join(tmp, 'ribbon_icons')
            subprocess.run([sys.executable, os.path.join(HERE, 'ribbon_extract.py'), r, os.path.join(tmp, 'ribbon.json'), icon_dir],
                           check=True, stdout=subprocess.DEVNULL)
            for f in os.listdir(icon_dir):
                images[f] = open(os.path.join(icon_dir, f), 'rb').read()
            for f in os.listdir(os.path.join(r, 'PNG')):
                images.setdefault(f + '.png', open(os.path.join(r, 'PNG', f), 'rb').read())

        if 'opmanres.dll' in dlls:
            o = dlls['opmanres.dll']
            for i, bid in enumerate(TREE_IDS):        # Toolpaths tree image list, white = transparent
                p = os.path.join(o, 'BITMAP', str(bid))
                if os.path.exists(p):
                    images['OPMANRES_TREE_%d.png' % i] = png_bytes(key_out(dib_to_image(open(p, 'rb').read()), (255, 255, 255)))
            toolbars(o, 'opmanres', images)
        if 'backplotres.dll' in dlls:                 # Backplot VCR bar toolbar 30000
            toolbars(dlls['backplotres.dll'], 'backplotres', images)

        for n, prefix in (('mccoreres.dll', 'mccoreres'), ('mccadutilres.dll', 'mccadutilres'), ('mccadres.dll', 'mccadres'), ('opmanres.dll', 'opmanres'),
                          ('backplotres.dll', 'backplotres'), ('mcmillres.dll', 'mcmillres'), ('mcmsurfres.dll', 'mcmsurfres'), ('uictrls.dll', 'uictrls'),
                          ('mcmachinedefres.dll', 'mcmachinedefres')):
            if n not in dlls:
                continue
            bdir = os.path.join(dlls[n], 'BITMAP')
            keyed = KEYED.get(prefix, ())
            for f in (os.listdir(bdir) if os.path.isdir(bdir) else []):
                try:
                    im = dib_to_image(open(os.path.join(bdir, f), 'rb').read())
                    images['%s_BMP_%s.png' % (prefix, f)] = png_bytes(im)
                    if keyed is None or f in keyed:
                        images['%s_BMPK_%s.png' % (prefix, f)] = png_bytes(key_out(im.copy(), (192, 192, 192)))
                    if f in KEYED_WHITE.get(prefix, ()):
                        images['%s_BMPW_%s.png' % (prefix, f)] = png_bytes(key_out(im.copy(), (255, 255, 255)))
                except Exception as e:
                    print('skip', n, f, e)
        if 'uictrls.dll' in dlls:                     # UIVertDialog expand / contract title icons (LoadIconA 0x1b6d / 0x1b6e)
            for gid in (7021, 7022):
                ico = group_icon(dlls['uictrls.dll'], gid)
                if ico:
                    try:
                        images['uictrls_ICO_%d.png' % gid] = png_bytes(Image.open(io.BytesIO(ico)).convert('RGBA'))
                    except Exception as e:
                        print('skip uictrls icon', gid, e)
        if 'mcmillres.dll' in dlls:                   # UIPNGImage pictures
            pdir = os.path.join(dlls['mcmillres.dll'], 'PNG')
            for f in (os.listdir(pdir) if os.path.isdir(pdir) else []):
                images['mcmillres_PNG_%s.png' % f] = open(os.path.join(pdir, f), 'rb').read()
        if 'opmanres.dll' in dlls:                    # the Mill Toolpath Type page's style icons (FUN_1801a1a40: CBCGPPngImage 0x61e1-0x61e5
            pdir = os.path.join(dlls['opmanres.dll'], 'PNG')   # with GetMastercamResourceHandle = opmanres)
            for f in ('25057', '25058', '25059', '25060', '25061',
                      '25062', '25063', '25064', '25065', '25066'):   # + the point ops' type page 2800 (FUN_1801875c0: 0x61e6-0x61ea)
                if os.path.exists(os.path.join(pdir, f)):
                    images['opmanres_PNG_%s.png' % f] = open(os.path.join(pdir, f), 'rb').read()

        probing(root, tmp, images)
        uxshared_icons(root, images)
        gcr = find_dll(root, 'gafcontrolres.dll')     # the GAF preview's backdrop (formats/toolmanager_ui.md 2.5a): PNG 140 / 141
        if gcr:
            d = os.path.join(tmp, 'gafcontrolres'); extract(gcr, d)
            for f in ('140', '141'):
                p = os.path.join(d, 'PNG', f)
                if os.path.exists(p):
                    images['gafcontrolres_PNG_%s.png' % f] = open(p, 'rb').read()
        else:
            print('not found: gafcontrolres.dll (the tool preview backdrop is left out)')
        ubvs = find_dll(root, 'ubvs.dll')               # the Simulator (WPF, formats/simulator.md): its icons as ubvs_<file>.png
        if ubvs:
            from dotnet_resources import read_resources
            for name, tc, val in read_resources(ubvs):
                low = name.lower()
                if not low.startswith('resources/icons/') or not isinstance(val, bytes):
                    continue
                base = os.path.splitext(os.path.basename(low))[0]
                if low.endswith('.png'):
                    images['ubvs_%s.png' % base] = val
                elif low.endswith('.ico'):              # MachineSimulation.ico / UBVSIcon.ico: the largest frame
                    im = Image.open(io.BytesIO(val)); im.size = max(im.info.get('sizes', [im.size]))
                    images['ubvs_%s.png' % base] = png_bytes(im.convert('RGBA'))
        else:
            print('not found: ubvs.dll (the Simulator icons are left out)')

    os.makedirs(os.path.dirname(os.path.abspath(out_pack)), exist_ok=True)
    with open(out_pack, 'wb') as fo:
        fo.write(b'MCUIICN1'); fo.write(struct.pack('<I', len(images)))
        for name in sorted(images):
            nb = name.encode('utf-8'); data = images[name]
            fo.write(struct.pack('<H', len(nb))); fo.write(nb); fo.write(struct.pack('<I', len(data))); fo.write(data)
    print('%d images -> %s (%.1f MB)' % (len(images), out_pack, os.path.getsize(out_pack) / 1e6))


if __name__ == '__main__':
    main()
