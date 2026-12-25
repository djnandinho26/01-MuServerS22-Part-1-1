//////////////////////////////////////////////////////////////////////
// DsPanel.h - DataServer main window (same visual style as GameServer GsPanel)
//
// DsPanelDraw.cpp  only Win32 / GDI: layout, drawing, log view, mouse. No server headers.
// DsPanelData.cpp  reads the server state (read only) once per second and runs the buttons.
#ifndef DSPANEL_H
#define DSPANEL_H

#include <windows.h>

enum DspKind { DSP_NORMAL = 0, DSP_OK, DSP_WARN, DSP_BAD, DSP_DIM, DSP_NOW };

enum DspAction
{
	DSPA_NONE = 0,
	DSPA_COMMAND,		// param: menu command id (WM_COMMAND)
	DSPA_TAB,			// param: log filter
	DSPA_OPEN_FILE,		// param: config row
	DSPA_OPEN_LOGDIR,
	DSPA_SEND_NOTICE,
	DSPA_THEME,
	DSPA_SHOW_ERROR,	// param: error row
	DSPA_CLASSIC
};

#define DSP_ROWS 32

struct DspRow
{
	wchar_t c1[48];
	wchar_t c2[48];
	wchar_t c3[24];
	int kind;		// DspKind
	int cmd;		// menu command id used by the row, 0 = none
	int value;		// bar percent, -1 = no bar
};

struct DspTable
{
	int n;
	DspRow r[DSP_ROWS];
};

struct DspData
{
	int ready;			// 0 while still initializing
	int battleCore;		// 1 = BattleCore realm
	int active;			// 1 = SERVER_ACTIVE, 0 = SERVER_STANDBY
	int sqlError;		// 1 = SQLSTATE error flagged

	wchar_t brand[64];
	wchar_t sub[96];

	int users;			// JoinServer connected users
	int servers;		// Connected GameServers
	int queueTotal;		// Sum of all DS/JS/ExDS queues
	long long itemCount;
	long long upSec;
	int memMB;

	int jsOn, dsOn, exdsOn, sqlOk;

	DspTable connServers;	// c1 type/code, c2 IP, c3 state
	DspTable queues;		// c1 queue name, c3 count
	DspTable databases;		// c1 label, c2 value
	DspTable actions;		// c1 label, c2 file (empty if command-only), cmd WM_COMMAND (0 if open-only)
};

// ---- DsPanelDraw.cpp ----
void DspDraw(HDC hDC, int iWidth, int iHeight, const DspData & d);
int  DspHitTest(int x, int y, int & iParam);
bool DspGetNoticeRect(RECT & rc);
bool DspErrorText(int iRow, wchar_t * out, int cap);
void DspSetTab(int iTab);
void DspToggleTheme();
COLORREF DspEditBack();
COLORREF DspEditText();
void DspLogAdd(COLORREF color, const char * szLine);

// ---- DsPanelData.cpp ----
void DspServerStarted();
void DspPaint(HWND hWnd, HWND hStatusBar);
void DspRepaint(HWND hWnd, HWND hStatusBar);
void DspOnPaint(HWND hWnd);
void DspOnClick(HWND hWnd, HWND hStatusBar, int x, int y);
bool DspClassic();
void DspToggleClassic(HWND hWnd);
HBRUSH DspOnEditColor(HDC hDC);
void DspShutdown();

#endif
