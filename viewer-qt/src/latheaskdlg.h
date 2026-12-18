#pragma once
// latheaskdlg.h - the questions of a lathe toolpath's computation (viewer/lathe_rapid.h LatheAsk, core_ui cui_latheask.c): mclatheres dialogs 2450
// "Tool Collision" (FUN_18000b8e0) and 2449 "Tool Clearance Violation" (FUN_18000b3c0), and the point pick of "Select New Point".
struct LatheAsk;
int latheAskHook(LatheAsk *q);        // cui_hooks.ask_lathe: any thread
