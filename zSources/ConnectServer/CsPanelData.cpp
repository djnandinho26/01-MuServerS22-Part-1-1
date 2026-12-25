//////////////////////////////////////////////////////////////////////
// CsPanelData.cpp - reads ConnectServer state (read only) and runs panel buttons.
#include "stdafx.h"
#define PSAPI_VERSION 2
#include <psapi.h>
#include <shellapi.h>
#include "CsPanel.h"
#include "resource.h"
#include "ConnectServer.h"
#include "Config.h"
#include "ServerData.h"
#include "Engine.h"
#include "TLog.h"

namespace
{
	CspData g_Data;
	bool g_bReady = false;
	bool g_bUdpOk = false;
	bool g_bTcpOk = false;
	bool g_bClassic = false;
	time_t g_tStart = 0;

	HDC g_hMemDC = NULL;
	HBITMAP g_hBitmap = NULL;
	int g_iWidth = 0, g_iHeight = 0;

	void Wide(const char * s, wchar_t * out, int cap)
	{
		out[0] = 0;
		if (s != NULL && MultiByteToWideChar(CP_ACP, 0, s, -1, out, cap) == 0) out[cap - 1] = 0;
	}

	CspRow & Add(CspTable & t, const wchar_t * c1, const wchar_t * c2 = L"", int kind = CSP_NORMAL)
	{
		static CspRow dummy;
		CspRow & r = t.n < CSP_ROWS ? t.r[t.n++] : dummy;
		memset(&r, 0, sizeof(r));
		wcsncpy_s(r.c1, c1, _TRUNCATE);
		wcsncpy_s(r.c2, c2, _TRUNCATE);
		r.kind = kind;
		r.value = -1;
		return r;
	}

	void ConfigRow(const wchar_t * label, const wchar_t * file, int cmd)
	{
		CspRow & r = Add(g_Data.config, label, file);
		r.cmd = cmd;
	}

	void Collect()
	{
		swprintf_s(g_Data.brand, L"IGC CONNECTSERVER %S", CONNECTSERVER_VERSION);
		swprintf_s(g_Data.sub, L"TCP:%d · UDP:%d · AntiFlood: %lu/IP · %lu pkt/s",
			g_Config.ConnectServerPort, g_Config.GameServerPort,
			g_Config.MaxConnectionsPerIP, g_Config.MaxPacketsPerSecond);

		g_Data.users = g_UserMng.GetConnectedCount();
		g_Data.maxUsers = MAX_USER;
		g_Data.maxPerIP = (int)g_Config.MaxConnectionsPerIP;
		g_Data.maxPktSec = (int)g_Config.MaxPacketsPerSecond;
		g_Data.upSec = g_tStart ? (long long)(time(NULL) - g_tStart) : 0;

		g_Data.tcpOn = g_bTcpOk ? 1 : 0;
		g_Data.udpOn = g_bUdpOk ? 1 : 0;
		g_Data.autoUpdate = g_Config.UseAutoUpdate ? 1 : 0;
		g_Data.logging = 1;

		PROCESS_MEMORY_COUNTERS pmc = { sizeof(pmc) };
		if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc))) g_Data.memMB = (int)(pmc.WorkingSetSize / (1024 * 1024));

		int total = 0, online = 0, players = 0;
		for (int i = 0; i < MAX_SERVER; i++)
		{
			const SERVER_INFO & s = g_ServerMng.m_Servers[i];
			if (s.Code == 0xFFFF) continue;
			total++;
			bool isUp = s.TickCount != 0;
			if (isUp)
			{
				online++;
				players += s.UserCount;
			}

			if (g_Data.servers.n < CSP_ROWS)
			{
				wchar_t name[48], label[48];
				Wide(s.Name, name, 48);
				swprintf_s(label, L"#%u %s", (unsigned)s.Code, name[0] ? name : L"Server");
				CspRow & r = Add(g_Data.servers, label, isUp ? L"" : L"Offline", isUp ? CSP_OK : CSP_DIM);
				if (isUp)
				{
					r.value = s.Percent <= 100 ? (int)s.Percent : 0;
					swprintf_s(r.c3, L"%u/%u", (unsigned)s.UserCount, (unsigned)s.MaxUserCount);
				}
				else
				{
					wcscpy_s(r.c3, L"off");
				}
			}
		}
		g_Data.serversTotal = total;
		g_Data.serversOnline = online;
		g_Data.playersTotal = players;

		wchar_t w[64];
		swprintf_s(w, L"%lu", g_Config.MaxConnectionsPerIP); Add(g_Data.settings, L"Máx. conexões/IP", w);
		swprintf_s(w, L"%lu", g_Config.MaxPacketsPerSecond); Add(g_Data.settings, L"Máx. pacotes/seg", w);
		Wide(g_Config.LauncherProxyWhiteListIP, w, 64); Add(g_Data.settings, L"Whitelist proxy", w);
		Add(g_Data.settings, L"AutoUpdate", g_Config.UseAutoUpdate ? L"Ativo" : L"Desligado",
			g_Config.UseAutoUpdate ? CSP_OK : CSP_DIM);
		if (g_Config.UseAutoUpdate)
		{
			Wide(g_Config.Version, w, 64); Add(g_Data.settings, L"Versão", w);
			Wide(g_Config.VersionFile, w, 64); Add(g_Data.settings, L"Arquivo versão", w);
		}

		ConfigRow(L"ServerList.xml", L"ServerList.xml", ID_RELOAD_SERVERS);
		ConfigRow(L"Anti-Flood (Config.ini)", L"Config.ini", ID_RELOAD_ANTIFLOODOPTIONS);
		ConfigRow(L"AutoUpdate (Config.ini)", L"Config.ini", ID_RELOAD_AUTOUPDATE);
		ConfigRow(L"Pasta Log", L"Log", 0);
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
				g_Log.Add("[CsPanel] error while reading server data (window only, server keeps running)");
			}
		}
	}

	void Update()
	{
		memset(&g_Data, 0, sizeof(g_Data));
		g_Data.ready = g_bReady ? 1 : 0;
		swprintf_s(g_Data.brand, L"IGC CONNECTSERVER %S", CONNECTSERVER_VERSION);
		if (g_bReady) CollectGuarded();
		else
		{
			swprintf_s(g_Data.sub, L"TCP:%d · UDP:%d", g_Config.ConnectServerPort, g_Config.GameServerPort);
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
			CspDraw(g_hMemDC, g_iWidth, g_iHeight, g_Data);
			BitBlt(hdc, 0, 0, g_iWidth, g_iHeight, g_hMemDC, 0, 0, SRCCOPY);
		}
		ReleaseDC(hWnd, hdc);
	}

	bool Confirm(HWND hWnd, const wchar_t * what)
	{
		wchar_t text[128];
		swprintf_s(text, L"Recarregar %s agora?", what);
		return MessageBoxW(hWnd, text, L"ConnectServer", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES;
	}
}

void CspServerStarted(bool bUdpOk, bool bTcpOk)
{
	g_bReady = true;
	g_bUdpOk = bUdpOk;
	g_bTcpOk = bTcpOk;
	g_tStart = time(NULL);
}

void CspPaint(HWND hWnd, HWND hStatusBar)
{
	if (IsIconic(hWnd)) return;
	Update();
	Present(hWnd, hStatusBar);
}

void CspRepaint(HWND hWnd, HWND hStatusBar)
{
	if (!g_bClassic) Present(hWnd, hStatusBar);
}

void CspOnPaint(HWND hWnd)
{
	PAINTSTRUCT ps;
	HDC hdc = BeginPaint(hWnd, &ps);
	if (g_hMemDC != NULL && !g_bClassic) BitBlt(hdc, 0, 0, g_iWidth, g_iHeight, g_hMemDC, 0, 0, SRCCOPY);
	else FillRect(hdc, &ps.rcPaint, (HBRUSH)GetStockObject(BLACK_BRUSH));
	EndPaint(hWnd, &ps);
}

void CspOnClick(HWND hWnd, HWND hStatusBar, int x, int y)
{
	if (g_bClassic) return;

	int param = 0;
	switch (CspHitTest(x, y, param))
	{
	case CSPA_COMMAND:
		if (param != 0 && g_bReady)
		{
			const wchar_t * what = L"ServerList.xml";
			for (int i = 0; i < g_Data.config.n; i++)
			{
				if (g_Data.config.r[i].cmd == param) { what = g_Data.config.r[i].c1; break; }
			}
			if (Confirm(hWnd, what)) SendMessage(hWnd, WM_COMMAND, param, 0);
		}
		break;
	case CSPA_TAB:
		CspSetTab(param);
		break;
	case CSPA_OPEN_FILE:
		if (param >= 0 && param < g_Data.config.n)
		{
			char file[96], quoted[MAX_PATH + 4];
			memset(file, 0, sizeof(file));
			WideCharToMultiByte(CP_ACP, 0, g_Data.config.r[param].c2, -1, file, sizeof(file) - 1, NULL, NULL);
			_snprintf_s(quoted, sizeof(quoted), _TRUNCATE, "\".\\%s\"", file);
			ShellExecuteA(hWnd, "open", "notepad.exe", quoted, NULL, SW_SHOWNORMAL);
		}
		break;
	case CSPA_OPEN_LOGDIR:
		CreateDirectoryA("Log", NULL);
		ShellExecuteA(hWnd, "open", "Log", NULL, NULL, SW_SHOWNORMAL);
		break;
	case CSPA_SHOW_ERROR:
		{
			wchar_t text[400];
			if (CspErrorText(param, text, 400)) MessageBoxW(hWnd, text, L"Erro", MB_OK | MB_ICONWARNING);
		}
		break;
	case CSPA_THEME:
		CspToggleTheme();
		break;
	case CSPA_CLASSIC:
		CspToggleClassic(hWnd);
		return;
	default:
		return;
	}

	CspRepaint(hWnd, hStatusBar);
}

bool CspClassic()
{
	return g_bClassic;
}

void CspToggleClassic(HWND hWnd)
{
	g_bClassic = !g_bClassic;
	InvalidateRect(hWnd, NULL, TRUE);
}

void CspShutdown()
{
	g_bReady = false;
	if (g_hMemDC != NULL) { DeleteDC(g_hMemDC); DeleteObject(g_hBitmap); g_hMemDC = NULL; g_hBitmap = NULL; }
}
