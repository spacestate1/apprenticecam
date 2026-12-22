// uifuzz - OURS (tests only; no Mastercam behaviour here): a seeded random UI fuzzer inside the app (tools/tests/ui_fuzz.sh,
// formats/ui_fuzz.md). Enabled only by MCAMUI_FUZZ=SEED (or MCAMUI_FUZZ_REPLAY=LOG); see uifuzz.cpp for the variables.
#pragma once
class MainWindow;
namespace UiFuzz {
bool maybeStart(MainWindow *w);
void beforeOpen();   /* answers the message boxes of the part's open / startup before maybeStart */
}
