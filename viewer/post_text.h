/* post_text - the misc values of a post's text as Mastercam 2017 reads them (POST-LNCI, 1011 / 1012; formats/lathe_nci_records.md 2.5.2).
 *
 * CMiscInit::InitToPostText (mcmill 0x1801a29b0): page 0x26 when CPostText::PickLathePage(opcode) (mcpost 0x18002cf90: opcode 0x3c..0x48
 * or 0xc9..0xec), else 0x25; ints = GetMiscIntValueFromIndex(page, 1..10), reals = GetMiscReal{Inch,Metric}ValueFromIndex(page, 12..21)
 * by IsMetric(). The CPostText is the machine group's (PostTextGroupChange 0x18002cfb0): control key = the machine's CtrlDefFile, the
 * text = its PostProcFile (CParsePost::OpenPostFile), type = CCNCMachine::MachTypeToCtrlType (ctrl_mdef.c). ManageTextMisc 0x18002a520 /
 * ManageTextMisc_L 0x18002abb0 fill the pages: SetControlTypeKey 0x18002e920 ("[" type "|" KEY "]", KEY = the control file's name
 * upper-cased without its extension, "DEFAULT" when the file is NONE; and "[" type "|DEFAULT]"), ScanForMajorHeaderInFile 0x18002ddb0,
 * InitSetMiscTextArrayIx 0x18001e010 (merge default off: the key's header when found, else the DEFAULT one), ArrayIndexToColumnRow
 * (11 rows a column: index i = row i % 11 of "[misc integers]" (i < 11) / "[misc reals]"), ScanForTextInFile 0x18002e040 and
 * CPostStringUtil::ParseTextLine 0x18014d600 ("N. \"text\"//v", reals "//inch//metric"; no value = 0).
 * A machine FromMCExtensions (CCNCMachine +0x1c8): opening the part (mccore DbProcess FUN_1802d4c70 SuppressMTPostTextChange, then at
 * the read's end FUN_1802cd740 AllowMTPostTextChange + PostTextGroupChange for the active machine) sets CPostText +0x418, and with it
 * ScanForMajorHeaderInFile / ScanForTextInFile return before reading: every value 0 (the caller's case: cam_cli cli_post_misc).
 * Page 0x25 (ManageTextMisc) is not ported here (the mill side keeps cam_postvals.c pv_misc_value). */
#ifndef POST_TEXT_H
#define POST_TEXT_H
#include <stddef.h>
#include <stdint.h>

int pt_pick_lathe_page(int opcode);                  /* CPostText::PickLathePage */
/* CTRL_TYPE = MachTypeToCtrlType (0 mill, 1 router, 2 lathe, 3 wire, 4 mill-turn); CTRL_FILE = the machine's CtrlDefFile (Mastercam's text);
   PST = the post file on this host (NULL / not there: no text, every value 0, as OpenPostFile's failure leaves it). Page 0x26 only.
   Returns 1; 0 = refused (ERR) */
int pt_misc_values(int ctrl_type, const char *ctrl_file, const char *pst, int page, int metric, int32_t ints[10], double reals[10],
                   char *err, size_t errn);
#endif
