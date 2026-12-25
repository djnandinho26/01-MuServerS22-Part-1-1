//////////////////////////////////////////////////////////////////////
// DsPanelData.cpp - reads DataServer state (read only) and runs panel buttons.
#include "stdafx.h"
#define PSAPI_VERSION 2
#include <psapi.h>
#include <shellapi.h>
#include "DsPanel.h"
#include "resource.h"
#include "DataServer.h"
#include "Config.h"
#include "giocp.h"
#include "ServerEngine.h"
#include "ItemSerial.h"
#include "Hooks.h"
#include "TServerInfoDisplayer.h"
#include "TLog.h"

namespace
{
	DspData g_Data;
	bool g_bReady = false;
	bool g_bClassic = false;
	time_t g_tStart = 0;

	HDC g_hMemDC = NULL;
	HBITMAP g_hBitmap = NULL;
	int g_iWidth = 0, g_iHeight = 0;

	HWND g_hEdit = NULL;
	HFONT g_hEditFont = NULL;
	HBRUSH g_hEditBrush = NULL;
	COLORREF g_EditBrushColor = 0;
	WNDPROC g_pEditProc = NULL;
	RECT g_rcEdit;

	void Wide(const char * s, wchar_t * out, int cap)
	{
		out[0] = 0;
		if (s != NULL && MultiByteToWideChar(CP_ACP, 0, s, -1, out, cap) == 0) out[cap - 1] = 0;
	}

	DspRow & Add(DspTable & t, const wchar_t * c1, const wchar_t * c2 = L"", int kind = DSP_NORMAL)
	{
		static DspRow dummy;
		DspRow & r = t.n < DSP_ROWS ? t.r[t.n++] : dummy;
		memset(&r, 0, sizeof(r));
		wcsncpy_s(r.c1, c1, _TRUNCATE);
		wcsncpy_s(r.c2, c2, _TRUNCATE);
		r.kind = kind;
		r.value = -1;
		return r;
	}

	void QueueRow(const wchar_t * name, int count)
	{
		DspRow & r = Add(g_Data.queues, name, L"", count > 25 ? DSP_WARN : DSP_NORMAL);
		swprintf_s(r.c3, L"%d", count);
	}

	void ActionRow(const wchar_t * label, const wchar_t * file, int cmd, const wchar_t * mode = L"")
	{
		DspRow & r = Add(g_Data.actions, label, file);
		r.cmd = cmd;
		wcsncpy_s(r.c3, mode, _TRUNCATE);
	}

	const wchar_t * ServerTypeName(int t)
	{
		switch (t)
		{
		case ST_JOINSERVER: return L"JS";
		case ST_DATASERVER: return L"DS";
		case ST_EXDATASERVER: return L"ExDS";
		default: return L"?";
		}
	}

	void Collect()
	{
		g_Data.battleCore = g_Config.IsBattleCoreServer ? 1 : 0;
		g_Data.active = g_ServerInfoDisplayer.IsActive() ? 1 : 0;
		g_Data.sqlError = g_ServerInfoDisplayer.HasSQLError() ? 1 : 0;
		g_Data.jsOn = g_Config.UseJoinServer ? 1 : 0;
		g_Data.dsOn = g_Config.UseDataServer ? 1 : 0;
		g_Data.exdsOn = g_Config.UseExDataServer ? 1 : 0;
		g_Data.sqlOk = g_Data.sqlError ? 0 : 1;

		swprintf_s(g_Data.brand, L"IGC DATASERVER%s %S", g_Data.battleCore ? L" BC" : L"", DATASERVER_VERSION);
		swprintf_s(g_Data.sub, L"%s · DS:%d · JS:%d · ExDS:%d",
			g_Data.battleCore ? L"BattleCore" : L"Normal",
			g_Config.DataServerPort, g_Config.JoinServerPort, g_Config.ExDataServerPort);

		g_Data.users = g_Config.UseJoinServer ? JSGetConnectedUserCount() : 0;
		g_Data.itemCount = (long long)g_ItemSerial.GetSerialCount();
		g_Data.upSec = g_tStart ? (long long)(time(NULL) - g_tStart) : 0;

		PROCESS_MEMORY_COUNTERS pmc = { sizeof(pmc) };
		if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) g_Data.memMB = (int)(pmc.WorkingSetSize / (1024 * 1024));

		int connected = 0;
		for (int i = 0; i < MAX_SERVER; i++)
		{
			const tagSERVER_ENGINE & s = g_ServerMng.m_Server[i];
			if (s.m_Index < 0 || s.m_State == SS_CLOSED) continue;
			connected++;
			if (g_Data.connServers.n < DSP_ROWS)
			{
				wchar_t col1[48], ip[48];
				if (s.m_ServerCode != 0xFFFF)
					swprintf_s(col1, L"%s · #%u", ServerTypeName(s.m_Type), (unsigned)s.m_ServerCode);
				else
					swprintf_s(col1, L"%s · idx %d", ServerTypeName(s.m_Type), s.m_Index);
				Wide(s.m_ServerIp, ip, 48);
				DspRow & r = Add(g_Data.connServers, col1, ip, s.m_State >= SS_LOGGED ? DSP_OK : DSP_WARN);
				wcscpy_s(r.c3, s.m_State >= SS_LOGGED ? L"Online" : L"Conect.");
			}
		}
		g_Data.servers = connected;

		int qDS1 = m_DSQueue1.GetCount_NoLock();
		int qDS2 = m_DSQueue2.GetCount_NoLock();
		int qDS3 = m_DSQueue3.GetCount_NoLock();
		int qDS4 = m_DSQueue4.GetCount_NoLock();
		int qDS5 = m_DSQueue5.GetCount_NoLock();
		int qJS = m_JSQueue.GetCount_NoLock();
		int qEx1 = m_EXDSQueue1.GetCount_NoLock();
		int qEx2 = m_EXDSQueue2.GetCount_NoLock();
		g_Data.queueTotal = qDS1 + qDS2 + qDS3 + qDS4 + qDS5 + qJS + qEx1 + qEx2;

		QueueRow(L"DS Queue (1)", qDS1);
		QueueRow(L"DS Queue (2)", qDS2);
		QueueRow(L"DS Queue (3)", qDS3);
		QueueRow(L"DS Queue (4)", qDS4);
		QueueRow(L"DS Queue (5)", qDS5);
		QueueRow(L"JS Queue", qJS);
		QueueRow(L"ExDS Queue (1)", qEx1);
		QueueRow(L"ExDS Queue (2)", qEx2);

		wchar_t w[64];
		Wide(g_Config.CharacterDB.c_str(), w, 64); Add(g_Data.databases, L"CharacterDB", w);
		Wide(g_Config.AccountDB.c_str(), w, 64); Add(g_Data.databases, L"AccountDB", w);
		Wide(g_Config.EventDB.c_str(), w, 64); Add(g_Data.databases, L"EventDB", w);
		Wide(g_Config.RankingDB.c_str(), w, 64); Add(g_Data.databases, L"RankingDB", w);
		Wide(g_Config.SQLServerName.c_str(), w, 64); Add(g_Data.databases, L"SQL Server", w);
		Wide(g_Config.GetPasswordEncryptName(), w, 64); Add(g_Data.databases, L"Cript. senha", w);
		Add(g_Data.databases, L"AutoCreate", g_Config.AutoCreateAccount ? L"Ativo" : L"Desligado",
			g_Config.AutoCreateAccount ? DSP_OK : DSP_DIM);

		ActionRow(L"config.ini", L"config.ini", 0);
		ActionRow(L"AllowedIPList.xml", L"AllowedIPList.xml", 0);
		ActionRow(L"Pasta LOG", L"LOG", 0);
		ActionRow(L"JoinServer", L"", ID_OPTIONS_JSRELOAD);
		ActionRow(L"DataServer", L"", ID_OPTIONS_DSRELOAD);
		ActionRow(L"ExDataServer", L"", ID_OPTIONS_EXDSRELOAD);
		ActionRow(L"Arquivos externos", L"", ID_OPTIONS_RELOADEXTERNAL);
		ActionRow(L"Desconectar conta JS", L"", ID_JSDC_MENU, L"exec");
		ActionRow(L"Gens Ranking", L"", ID_GENS_REFRESHRANKING, L"exec");
		ActionRow(L"Limpar erro SQL", L"", ID_OPTIONS_RESETERROR, L"exec");
	}

	void CollectGuarded()
	{
		__try
		{
			Collect();
		}
		__except (EXCEPTION_EXECUTE_HANDLER)
		{
			static bool bOnce = false;
			if (!bOnce)
			{
				bOnce = true;
				g_Log.Add(LOG_MAIN, "[DsPanel] error while reading server data (window only, server keeps running)");
			}
		}
	}

	void Update()
	{
		memset(&g_Data, 0, sizeof(g_Data));
		g_Data.ready = g_bReady ? 1 : 0;
		swprintf_s(g_Data.brand, L"IGC DATASERVER %S", DATASERVER_VERSION);
		g_Data.jsOn = g_Config.UseJoinServer ? 1 : 0;
		g_Data.dsOn = g_Config.UseDataServer ? 1 : 0;
		g_Data.exdsOn = g_Config.UseExDataServer ? 1 : 0;
		g_Data.sqlOk = g_ServerInfoDisplayer.HasSQLError() ? 0 : 1;

		if (g_bReady) CollectGuarded();
		else
		{
			swprintf_s(g_Data.sub, L"DS:%d · JS:%d · ExDS:%d",
				g_Config.DataServerPort, g_Config.JoinServerPort, g_Config.ExDataServerPort);
		}
	}

	void SendNotice()
	{
		if (g_hEdit == NULL || !g_bReady || !g_Config.UseJoinServer) return;

		wchar_t w[64];
		if (GetWindowTextW(g_hEdit, w, 63) <= 0) return;

		char text[64];
		memset(text, 0, sizeof(text));
		WideCharToMultiByte(CP_ACP, 0, w, -1, text, 62, NULL, NULL);
		if (text[0] == 0) return;

		if (JSSendNoticeAll(text) == 1)
			g_Log.AddC(LOG_MAIN, RGB(0xAD, 0xD8, 0xE6), "[JoinServer] Message sent: %s", text);
		else
			g_Log.AddC(LOG_MAIN, RGB(0xFF, 0x6B, 0x6B), "[JoinServer] Failed to send Message");

		SetWindowTextW(g_hEdit, L"");
	}

	LRESULT CALLBACK EditProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		if (msg == WM_KEYDOWN && wParam == VK_RETURN) { SendNotice(); return 0; }
		if (msg == WM_KEYDOWN && wParam == VK_F2) { DspToggleClassic(GetParent(hWnd)); return 0; }
		if (msg == WM_CHAR && wParam == VK_RETURN) return 0;
		return CallWindowProcW(g_pEditProc, hWnd, msg, wParam, lParam);
	}

	void PlaceEdit(HWND hWnd)
	{
		RECT rc;
		if (!DspGetNoticeRect(rc) || g_bClassic)
		{
			if (g_hEdit != NULL) ShowWindow(g_hEdit, SW_HIDE);
			SetRectEmpty(&g_rcEdit);
			return;
		}

		if (g_hEdit == NULL)
		{
			g_hEdit = CreateWindowExW(0, L"EDIT", L"", WS_CHILD | ES_AUTOHSCROLL, 0, 0, 10, 10, hWnd, NULL, GetModuleHandle(NULL), NULL);
			if (g_hEdit == NULL) return;
			g_hEditFont = CreateFontW(-12, 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI");
			SendMessageW(g_hEdit, WM_SETFONT, (WPARAM)g_hEditFont, TRUE);
			SendMessageW(g_hEdit, EM_SETLIMITTEXT, 62, 0);
			g_pEditProc = (WNDPROC)SetWindowLongPtrW(g_hEdit, GWLP_WNDPROC, (LONG_PTR)EditProc);
		}

		if (!EqualRect(&rc, &g_rcEdit))
		{
			g_rcEdit = rc;
			MoveWindow(g_hEdit, rc.left, rc.top + 1, rc.right - rc.left, rc.bottom - rc.top - 2, TRUE);
			ShowWindow(g_hEdit, SW_SHOWNA);
		}
	}

	bool Canvas(HWND hWnd, HWND hStatusBar, HDC hdc)
	{
		RECT rc, rs = { 0 };
		GetClientRect(hWnd, &rc);
		if (hStatusBar != NULL) GetWindowRect(hStatusBar, &rs);
		int w = rc.right, h = rc.bottom - (rs.bottom - rs.top);
		if (w <= 0 || h <= 0) return false;

		if (g_hMemDC == NULL || w != g_iWidth || h != g_iHeight)
		{
			if (g_hMemDC != NULL) { DeleteDC(g_hMemDC); DeleteObject(g_hBitmap); }
			g_hMemDC = CreateCompatibleDC(hdc);
			g_hBitmap = CreateCompatibleBitmap(hdc, w, h);
			if (g_hMemDC == NULL || g_hBitmap == NULL) return false;
			SelectObject(g_hMemDC, g_hBitmap);
			g_iWidth = w;
			g_iHeight = h;
		}
		return true;
	}

	void Present(HWND hWnd, HWND hStatusBar)
	{
		HDC hdc = GetDC(hWnd);
		if (Canvas(hWnd, hStatusBar, hdc))
		{
			DspDraw(g_hMemDC, g_iWidth, g_iHeight, g_Data);
			PlaceEdit(hWnd);
			BitBlt(hdc, 0, 0, g_iWidth, g_iHeight, g_hMemDC, 0, 0, SRCCOPY);
		}
		ReleaseDC(hWnd, hdc);
	}

	bool Confirm(HWND hWnd, const wchar_t * what, bool isExec)
	{
		wchar_t text[128];
		swprintf_s(text, isExec ? L"Executar %s agora?" : L"Recarregar %s agora?", what);
		return MessageBoxW(hWnd, text, L"DataServer", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
	}
}

void DspServerStarted()
{
	g_bReady = true;
	g_tStart = time(NULL);
}

void DspPaint(HWND hWnd, HWND hStatusBar)
{
	if (IsIconic(hWnd)) return;
	Update();
	Present(hWnd, hStatusBar);
}

void DspRepaint(HWND hWnd, HWND hStatusBar)
{
	if (!g_bClassic) Present(hWnd, hStatusBar);
}

void DspOnPaint(HWND hWnd)
{
	PAINTSTRUCT ps;
	HDC hdc = BeginPaint(hWnd, &ps);
	if (g_hMemDC != NULL && !g_bClassic) BitBlt(hdc, 0, 0, g_iWidth, g_iHeight, g_hMemDC, 0, 0, SRCCOPY);
	else FillRect(hdc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
	EndPaint(hWnd, &ps);
}

void DspOnClick(HWND hWnd, HWND hStatusBar, int x, int y)
{
	if (g_bClassic) return;

	int param = 0;
	switch (DspHitTest(x, y, param))
	{
	case DSPA_COMMAND:
		if (param != 0 && g_bReady)
		{
			if (param == ID_JSDC_MENU || param == ID_OPTIONS_RESETERROR)
			{
				SendMessage(hWnd, WM_COMMAND, param, 0);
			}
			else
			{
				const wchar_t * what = L"opção";
				bool isExec = false;
				for (int i = 0; i < g_Data.actions.n; i++)
				{
					if (g_Data.actions.r[i].cmd == param)
					{
						what = g_Data.actions.r[i].c1;
						isExec = wcscmp(g_Data.actions.r[i].c3, L"exec") == 0;
						break;
					}
				}
				if (Confirm(hWnd, what, isExec)) SendMessage(hWnd, WM_COMMAND, param, 0);
			}
		}
		break;
	case DSPA_TAB:
		DspSetTab(param);
		break;
	case DSPA_OPEN_FILE:
		if (param >= 0 && param < g_Data.actions.n)
		{
			char file[96], quoted[MAX_PATH + 4];
			memset(file, 0, sizeof(file));
			WideCharToMultiByte(CP_ACP, 0, g_Data.actions.r[param].c2, -1, file, sizeof(file) - 1, NULL, NULL);
			_snprintf_s(quoted, sizeof(quoted), _TRUNCATE, "\".\\%s\"", file);
			ShellExecuteA(hWnd, "open", "notepad.exe", quoted, NULL, SW_SHOWNORMAL);
		}
		break;
	case DSPA_OPEN_LOGDIR:
		CreateDirectoryA("LOG", NULL);
		ShellExecuteA(hWnd, "open", "LOG", NULL, NULL, SW_SHOWNORMAL);
		break;
	case DSPA_SHOW_ERROR:
		{
			wchar_t text[400];
			if (DspErrorText(param, text, 400)) MessageBoxW(hWnd, text, L"Erro", MB_OK | MB_ICONWARNING);
		}
		break;
	case DSPA_SEND_NOTICE:
		SendNotice();
		break;
	case DSPA_THEME:
		DspToggleTheme();
		if (g_hEdit != NULL) InvalidateRect(g_hEdit, NULL, TRUE);
		break;
	case DSPA_CLASSIC:
		DspToggleClassic(hWnd);
		return;
	default:
		return;
	}

	DspRepaint(hWnd, hStatusBar);
}

bool DspClassic()
{
	return g_bClassic;
}

void DspToggleClassic(HWND hWnd)
{
	g_bClassic = !g_bClassic;
	if (g_bClassic && g_hEdit != NULL) ShowWindow(g_hEdit, SW_HIDE);
	SetRectEmpty(&g_rcEdit);
	InvalidateRect(hWnd, NULL, TRUE);
}

HBRUSH DspOnEditColor(HDC hDC)
{
	if (g_hEditBrush == NULL || g_EditBrushColor != DspEditBack())
	{
		if (g_hEditBrush != NULL) DeleteObject(g_hEditBrush);
		g_EditBrushColor = DspEditBack();
		g_hEditBrush = CreateSolidBrush(g_EditBrushColor);
	}
	SetBkColor(hDC, g_EditBrushColor);
	SetTextColor(hDC, DspEditText());
	return g_hEditBrush;
}

void DspShutdown()
{
	g_bReady = false;
	if (g_hEditBrush != NULL) { DeleteObject(g_hEditBrush); g_hEditBrush = NULL; }
	if (g_hEditFont != NULL) { DeleteObject(g_hEditFont); g_hEditFont = NULL; }
	if (g_hMemDC != NULL) { DeleteDC(g_hMemDC); DeleteObject(g_hBitmap); g_hMemDC = NULL; g_hBitmap = NULL; }
}
