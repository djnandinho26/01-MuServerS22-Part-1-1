//////////////////////////////////////////////////////////////////////
// CsPanel.h - ConnectServer main window (same visual style as GameServer GsPanel)
//
// CsPanelDraw.cpp  only Win32 / GDI: layout, drawing, log view, mouse. No server headers.
// CsPanelData.cpp  reads the server state (read only) once per second and runs the buttons.
#ifndef CSPANEL_H
#define CSPANEL_H

#include <windows.h>

enum CspKind { CSP_NORMAL = 0, CSP_OK, CSP_WARN, CSP_BAD, CSP_DIM, CSP_NOW };

enum CspAction
{
	CSPA_NONE = 0,
	CSPA_COMMAND,		// param: menu command id (WM_COMMAND)
	CSPA_TAB,			// param: log filter
	CSPA_OPEN_FILE,		// param: config row
	CSPA_OPEN_LOGDIR,
	CSPA_THEME,
	CSPA_SHOW_ERROR,	// param: error row
	CSPA_CLASSIC
};

#define CSP_ROWS 32

struct CspRow
{
	wchar_t c1[48];
	wchar_t c2[48];
	wchar_t c3[24];
	int kind;		// CspKind
	int cmd;		// menu command id used by the row, 0 = none
	int value;		// load bar percent, -1 = no bar
};

struct CspTable
{
	int n;
	CspRow r[CSP_ROWS];
};

struct CspData
{
	int ready;			// 0 while still initializing

	wchar_t brand[64];
	wchar_t sub[96];

	int users;
	int maxUsers;
	int serversOnline;
	int serversTotal;
	int playersTotal;
	int maxPerIP;
	int maxPktSec;
	long long upSec;
	int memMB;

	int tcpOn, udpOn, autoUpdate, logging;

	CspTable servers;	// c1 code/name, value load % (-1 offline), c3 users/max
	CspTable settings;	// c1 label, c2 value
	CspTable config;	// c1 label, c2 file, cmd reload (0 if open-only)
};

// ---- CsPanelDraw.cpp ----
void CspDraw(HDC hDC, int iWidth, int iHeight, const CspData & d);
int  CspHitTest(int x, int y, int & iParam);
bool CspErrorText(int iRow, wchar_t * out, int cap);
void CspSetTab(int iTab);
void CspToggleTheme();
void CspLogAdd(COLORREF color, const char * szLine);

// ---- CsPanelData.cpp ----
void CspServerStarted(bool bUdpOk, bool bTcpOk);
void CspPaint(HWND hWnd, HWND hStatusBar);
void CspRepaint(HWND hWnd, HWND hStatusBar);
void CspOnPaint(HWND hWnd);
void CspOnClick(HWND hWnd, HWND hStatusBar, int x, int y);
bool CspClassic();
void CspToggleClassic(HWND hWnd);
void CspShutdown();

#endif
