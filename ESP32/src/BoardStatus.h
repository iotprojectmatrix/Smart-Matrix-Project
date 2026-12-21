// The board's health, for the web page and the Serial Monitor: why it last started (and what it was
// doing just before), memory, storage, and how the last upload went.
// After a crash it writes a report to flash: what crashed and where (the backtrace), and any memory
// request that failed. The page shows it, even after a power cut, until Clear is pressed.
#pragma once
#include <Arduino.h>

void boardStatusBegin();                       // first thing in setup()
void boardStatusUpdate();                      // in loop(): keeps track of the lowest memory
String boardStatusJson();                      // for GET /status
void boardStatusUploadStart();                 // an upload started: clears the last problem
void boardStatusUploadDone();                  // the board finished with an upload (saved, or a problem)
void boardStatusProblem(const String &text);   // shown on the web page, and printed
void boardStatusStep(const char *step);        // what the board is doing now: after a crash, the page says what it was
void boardStatusClearCrash();                  // forgets the saved crash report (the page's Clear button)
// Crashed again within a minute of the last restart: why ("NO MEMORY", "POWER DIP" or "ERROR"), else nullptr
const char *boardStatusCrashLoop();
void boardStatusForgetCrashes();               // BOOT was pressed on the stop screen: the next start is a normal one
