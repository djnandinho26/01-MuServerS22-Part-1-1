//////////////////////////////////////////////////////////////////////
// CsPanelDraw.cpp - drawing only (no precompiled header, no server headers)
// Exact visual match to GameServer's GsPanelDraw.cpp.
#define _CRT_SECURE_NO_WARNINGS
#include "CsPanel.h"
#include <stdio.h>
#include <string.h>
#include <wchar.h>

namespace
{
	struct Palette
	{
		COLORREF chrome, face, grid, alt, line, hair, ink, dim, head, headink, sel, ok, warn, bad;
	};

	const Palette DARK = { RGB(42,45,50), RGB(33,36,41), RGB(23,25,28), RGB(28,31,35), RGB(65,70,78), RGB(43,47,53),
		RGB(228,230,233), RGB(154,161,171), RGB(51,55,62), RGB(241,242,243), RGB(44,68,102), RGB(92,203,122), RGB(224,168,74), RGB(255,107,107) };
	const Palette LIGHT = { RGB(214,217,222), RGB(236,238,241), RGB(255,255,255), RGB(243,245,248), RGB(169,176,186), RGB(221,225,230),
		RGB(21,24,29), RGB(90,98,112), RGB(31,49,73), RGB(255,255,255), RGB(207,224,247), RGB(20,112,47), RGB(138,83,0), RGB(179,22,27) };

	const COLORREF BAND = RGB(23,25,29), GOLD = RGB(227,178,60), LOGBG = RGB(12,13,15), LOGINK = RGB(217,217,214), BRAND = RGB(226,240,99);

	Palette P = DARK;
	bool g_bDark = true;

	HFONT F, FB, FMONO, FBIG, FTITLE, FSMALL;

	HFONT MakeFont(int h, int w, const wchar_t * face)
	{
		return CreateFontW(-h, 0, 0, 0, w, FALSE, FALSE, FALSE, DEFAULT_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
	}

	void Fonts()
	{
		if (F != NULL) return;
		F = MakeFont(12, FW_NORMAL, L"Segoe UI");
		FB = MakeFont(12, FW_SEMIBOLD, L"Segoe UI");
		FSMALL = MakeFont(11, FW_NORMAL, L"Segoe UI");
		FMONO = MakeFont(12, FW_NORMAL, L"Consolas");
		FBIG = MakeFont(21, FW_NORMAL, L"Consolas");
		FTITLE = MakeFont(21, FW_SEMIBOLD, L"Tahoma");
	}

	HDC DC;

	void Fill(int x, int y, int w, int h, COLORREF c)
	{
		if (w <= 0 || h <= 0) return;
		RECT r = { x, y, x + w, y + h };
		SetDCBrushColor(DC, c);
		FillRect(DC, &r, (HBRUSH)GetStockObject(DC_BRUSH));
	}

	void Frame(int x, int y, int w, int h, COLORREF c)
	{
		Fill(x, y, w, 1, c); Fill(x, y + h - 1, w, 1, c); Fill(x, y, 1, h, c); Fill(x + w - 1, y, 1, h, c);
	}

	void Text(int x, int y, int w, int h, const wchar_t * s, COLORREF c, HFONT f, UINT align = DT_LEFT)
	{
		if (w <= 4 || s[0] == 0) return;
		RECT r = { x, y, x + w, y + h };
		SelectObject(DC, f);
		SetTextColor(DC, c);
		DrawTextW(DC, s, -1, &r, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
	}

	int Width(const wchar_t * s, HFONT f)
	{
		SIZE sz = { 0, 0 };
		SelectObject(DC, f);
		GetTextExtentPoint32W(DC, s, (int)wcslen(s), &sz);
		return sz.cx;
	}

	COLORREF KindColor(int kind)
	{
		switch (kind)
		{
		case CSP_OK: return P.ok;
		case CSP_WARN: return P.warn;
		case CSP_BAD: return P.bad;
		case CSP_DIM: return P.dim;
		}
		return P.ink;
	}

	struct Hot { RECT r; int action; int param; };
	Hot g_Hot[128];
	int g_nHot;

	void AddHot(int x, int y, int w, int h, int action, int param)
	{
		if (g_nHot >= 128) return;
		Hot & a = g_Hot[g_nHot++];
		SetRect(&a.r, x, y, x + w, y + h);
		a.action = action;
		a.param = param;
	}

	int Button(int x, int y, const wchar_t * label, int action, int param, COLORREF ink = CLR_INVALID)
	{
		int w = Width(label, F) + 18;
		Fill(x, y, w, 20, P.face);
		Frame(x, y, w, 20, P.line);
		Text(x, y, w, 20, label, ink == CLR_INVALID ? P.ink : ink, F, DT_CENTER);
		AddHot(x, y, w, 20, action, param);
		return w + 4;
	}

	int Pane(int x, int y, int w, int h, const wchar_t * title, const wchar_t * note = L"")
	{
		Fill(x, y, w, h, P.grid);
		Fill(x, y, w, 21, P.head);
		Frame(x, y, w, h, P.line);
		Text(x + 8, y, w - 16, 21, title, P.headink, FB);
		int used = Width(title, FB) + 28;
		Text(x + used, y, w - used - 8, 21, note, RGB(185,193,205), FSMALL, DT_RIGHT);
		return y + 21;
	}

	// ---------------------------------------------------------------- log
	#define LOG_MAX 600
	#define LOG_LEN 240
	enum { CAT_OTHER = 0, CAT_CONN, CAT_SERVER, CAT_ERROR };

	struct LogLine { wchar_t time[10]; wchar_t text[LOG_LEN]; unsigned key; COLORREF color; int cat; int count; };
	struct ErrorGroup { unsigned key; wchar_t text[140]; wchar_t time[10]; int count; };

	SRWLOCK g_LogLock = SRWLOCK_INIT;
	LogLine g_Log[LOG_MAX];
	int g_nLog;
	ErrorGroup g_Err[20];
	int g_nErr;
	int g_nErrTotal;
	int g_iTab;

	unsigned Hash(const char * s, bool skipDigits)
	{
		unsigned h = 2166136261u;
		for (; *s; s++)
		{
			if (skipDigits && *s >= '0' && *s <= '9') continue;
			h = (h ^ (unsigned char)*s) * 16777619u;
		}
		return h;
	}

	bool Has(const char * s, const char * word) { return strstr(s, word) != NULL; }

	int Category(const char * s)
	{
		if (Has(s, "ERROR") || Has(s, "error") || Has(s, "Error") || Has(s, "failed") || Has(s, "Failed") ||
			Has(s, "cannot") || Has(s, "Cannot") || Has(s, "flood") || Has(s, "Flood") || Has(s, "limit reached")) return CAT_ERROR;
		if (Has(s, "Server") || Has(s, "UDP") || Has(s, "GameServer") || Has(s, "ServerList")) return CAT_SERVER;
		if (Has(s, "Connect") || Has(s, "Disconnect") || Has(s, "Accept") || Has(s, "User") || Has(s, "IP") || Has(s, "Client")) return CAT_CONN;
		return CAT_OTHER;
	}

	COLORREF LogColor(COLORREF c, int cat)
	{
		int r = GetRValue(c), g = GetGValue(c), b = GetBValue(c);
		if (cat == CAT_ERROR) return RGB(255,122,122);
		if (b > 150 && r < 100 && g < 100) return RGB(142,147,255);
		if (g > 90 && r < 100 && b < 100) return RGB(111,224,143);
		if (r > 200 && g < 80 && b < 80) return RGB(255,122,122);
		if (r * 3 + g * 6 + b < 700) return RGB(196,150,230);
		if (r > 225 && g > 225 && b > 225) return LOGINK;
		return c;
	}

	void DrawLog(int x, int y, int w, int h)
	{
		Fill(x, y, w, h, LOGBG);
		int rows = (h - 6) / 18;
		if (rows <= 0) return;

		AcquireSRWLockShared(&g_LogLock);
		int row = y + h - 3 - 18;
		int timeW = Width(L"00:00:00", FMONO) + 10;

		for (int i = g_nLog - 1; i >= 0 && rows > 0; i--)
		{
			const LogLine & l = g_Log[i];
			if ((g_iTab == 1 && l.cat != CAT_CONN) || (g_iTab == 2 && l.cat != CAT_SERVER) || (g_iTab == 3 && l.cat != CAT_ERROR)) continue;

			int tag = 0;
			wchar_t rep[24] = L"";
			if (l.count > 1)
			{
				swprintf_s(rep, L"repetiu %d×", l.count);
				tag = Width(rep, FMONO) + 12;
			}

			Text(x + 8, row, timeW, 18, l.time, RGB(125,130,138), FMONO);
			int room = w - 16 - timeW - tag - 8;
			Text(x + 8 + timeW, row, room, 18, l.text, LogColor(l.color, l.cat), FMONO);
			if (tag)
			{
				int tx = Width(l.text, FMONO);
				if (tx > room) tx = room;
				tx += x + 8 + timeW + 8;
				Fill(tx, row + 1, tag, 16, RGB(42,45,85));
				Text(tx, row, tag, 18, rep, RGB(207,210,255), FMONO, DT_CENTER);
			}
			row -= 18;
			rows--;
		}
		ReleaseSRWLockShared(&g_LogLock);
	}

	void HeadRow(int x, int y, int w, const wchar_t * a, int wa, const wchar_t * b, const wchar_t * c, int wc)
	{
		Fill(x + 1, y, w - 2, 19, P.face);
		Fill(x + 1, y + 19, w - 2, 1, P.line);
		Text(x + 8, y, wa, 19, a, P.dim, F);
		Text(x + 8 + wa, y, w - 16 - wa - wc, 19, b, P.dim, F);
		Text(x + w - 8 - wc, y, wc, 19, c, P.dim, F, DT_RIGHT);
	}

	int Rows(int x, int y, int w, int yMax, const CspTable & t, int wa, int wc)
	{
		for (int i = 0; i < t.n && y + 20 <= yMax; i++, y += 20)
		{
			const CspRow & r = t.r[i];
			Fill(x + 1, y, w - 2, 20, (i & 1) ? P.alt : P.grid);
			Fill(x + 1, y + 19, w - 2, 1, P.hair);
			Text(x + 8, y, wa - 6, 20, r.c1, r.kind == CSP_DIM ? P.dim : P.ink, F);

			if (r.value >= 0)
			{
				int bw = w - 16 - wa - wc - 6;
				if (bw > 10)
				{
					int pct = r.value > 100 ? 100 : r.value;
					COLORREF bc = pct >= 85 ? P.bad : pct >= 60 ? P.warn : P.ok;
					Fill(x + 8 + wa, y + 6, bw, 8, P.hair);
					Fill(x + 8 + wa, y + 6, bw * pct / 100, 8, bc);
					Frame(x + 8 + wa, y + 6, bw, 8, P.line);
				}
			}
			else
			{
				Text(x + 8 + wa, y, w - 16 - wa - wc, 20, r.c2, KindColor(r.kind), F);
			}

			Text(x + w - 8 - wc, y, wc, 20, r.c3, r.kind == CSP_DIM ? P.dim : P.ink, F, DT_RIGHT);
		}
		return y;
	}

	void Band(int w, const CspData & d)
	{
		Fill(0, 0, w, 58, BAND);
		Fill(0, 58, w, 3, GOLD);
		int x = w < 1300 ? 310 : 350;
		Text(14, 7, x - 20, 26, d.brand[0] ? d.brand : L"IGC CONNECTSERVER", BRAND, FTITLE);
		Text(14, 33, x - 20, 18, d.sub, RGB(170,176,185), F);
		Fill(x, 0, 1, 58, RGB(56,60,67));

		int right = w - 250;
		wchar_t v[64];

		struct Item { const wchar_t * label; wchar_t value[48]; } it[6];
		int n = 0;
		auto add = [&](const wchar_t * label, const wchar_t * value) { it[n].label = label; wcscpy_s(it[n].value, value); n++; };

		swprintf_s(v, L"%d / %d", d.users, d.maxUsers); add(L"Usuários", v);
		swprintf_s(v, L"%d / %d", d.serversOnline, d.serversTotal); add(L"GameServers", v);
		swprintf_s(v, L"%d", d.playersTotal); add(L"Jogadores", v);
		swprintf_s(v, L"%d / IP", d.maxPerIP); add(L"Limite IP", v);
		long long s = d.upSec;
		swprintf_s(v, L"%lldd %02lld:%02lld:%02lld", s / 86400, (s % 86400) / 3600, (s % 3600) / 60, s % 60); add(L"Tempo ligado", v);
		swprintf_s(v, L"%d MB", d.memMB); add(L"Memória", v);

		for (int i = 0; i < n; i++)
		{
			int cw = Width(it[i].value, FBIG);
			int lw = Width(it[i].label, FSMALL);
			if (lw > cw) cw = lw;
			cw += 26;
			if (x + cw > right) break;
			Text(x + 13, 8, cw - 20, 16, it[i].label, RGB(154,161,171), FSMALL);
			Text(x + 13, 26, cw - 16, 24, it[i].value, RGB(255,255,255), FBIG);
			x += cw;
			Fill(x, 0, 1, 58, RGB(56,60,67));
		}

		struct Led { const wchar_t * name; int on; } led[4] = {
			{ L"TCP Listen", d.tcpOn },
			{ L"UDP GS", d.udpOn },
			{ L"AutoUpdate", d.autoUpdate },
			{ L"Gravando log", d.logging }
		};
		for (int i = 0; i < 4; i++)
		{
			int lx = w - 238 + (i % 2) * 116;
			int ly = 9 + (i / 2) * 20;
			Fill(lx, ly + 5, 9, 9, led[i].on ? RGB(67,209,106) : RGB(255,60,60));
			Text(lx + 15, ly, 100, 19, led[i].name, led[i].on ? RGB(255,255,255) : RGB(255,122,122), F);
		}
	}

	void Toolbar(int w, int y)
	{
		Fill(0, y, w, 24, P.face);
		Fill(0, y + 23, w, 1, P.line);
		int x = w - 8 - (Width(L"Tela antiga (F2)", F) + 18);
		Button(x, y + 2, L"Tela antiga (F2)", CSPA_CLASSIC, 0);
		x -= Width(g_bDark ? L"Tema claro" : L"Tema escuro", F) + 22;
		Button(x, y + 2, g_bDark ? L"Tema claro" : L"Tema escuro", CSPA_THEME, 0);
	}

	int StatusStrip(int x, int y, int w, const CspData & d)
	{
		int h = 68;
		int c = Pane(x, y, w, h, L"Status do ConnectServer", L"lista de canais e proteção anti-flood");

		Text(x + 10, c + 4, 180, 16, L"GameServers online", P.dim, F);
		wchar_t v[64];
		swprintf_s(v, L"%d de %d ativos", d.serversOnline, d.serversTotal);
		Text(x + 10, c + 20, 180, 24, v, d.serversOnline > 0 ? P.ok : P.warn, FBIG);

		Text(x + 210, c + 4, 180, 16, L"Jogadores nos canais", P.dim, F);
		swprintf_s(v, L"%d online", d.playersTotal);
		Text(x + 210, c + 20, 180, 24, v, P.ink, FBIG);

		int bw = Width(L"Recarregar ServerList", F) + 18;
		Button(x + w - bw - 10, c + 14, L"Recarregar ServerList", CSPA_COMMAND, 32771 /* ID_RELOAD_SERVERS */);
		return y + h + 4;
	}

	void LogPane(int x, int y, int w, int h)
	{
		static const wchar_t * TABS[4] = { L"Tudo", L"Conexões", L"Servidores", L"Erros" };
		Fill(x, y, w, h, P.face);
		int tx = x + 4;

		for (int i = 0; i < 4; i++)
		{
			wchar_t label[32];
			if (i == 3 && g_nErrTotal > 0) swprintf_s(label, L"Erros (%d)", g_nErrTotal);
			else wcscpy_s(label, TABS[i]);
			int tw = Width(label, F) + 28;
			Fill(tx, y + 3, tw, 22, i == g_iTab ? LOGBG : P.chrome);
			Frame(tx, y + 3, tw, 22, i == g_iTab ? LOGBG : P.line);
			Text(tx, y + 3, tw, 22, label, i == g_iTab ? RGB(255,255,255) : P.ink, F, DT_CENTER);
			AddHot(tx, y + 3, tw, 22, CSPA_TAB, i);
			tx += tw + 2;
		}

		DrawLog(x, y + 25, w, h - 25);
		Frame(x, y, w, h, P.line);
	}

	void ErrorPane(int x, int y, int w, int h)
	{
		int c = Pane(x, y, w, h, L"Erros", L"clique para ler inteiro");
		HeadRow(x, c, w, L"Hora", 62, L"Mensagem", L"Vezes", 44);
		int row = c + 20;

		AcquireSRWLockShared(&g_LogLock);
		if (g_nErr == 0) Text(x + 8, row + 2, w - 16, 20, L"Nenhum erro desde que ligou.", P.ok, F);

		for (int i = g_nErr - 1; i >= 0 && row + 20 <= y + h - 2; i--, row += 20)
		{
			wchar_t n[16];
			swprintf_s(n, L"%d", g_Err[i].count);
			Fill(x + 1, row, w - 2, 20, ((g_nErr - 1 - i) & 1) ? P.alt : P.grid);
			Fill(x + 1, row + 19, w - 2, 1, P.hair);
			Text(x + 8, row, 58, 20, g_Err[i].time, P.dim, F);
			Text(x + 70, row, w - 122, 20, g_Err[i].text, P.bad, F);
			AddHot(x, row, w, 20, CSPA_SHOW_ERROR, i);
			Text(x + w - 52, row, 44, 20, n, P.ink, F, DT_RIGHT);
		}
		ReleaseSRWLockShared(&g_LogLock);
	}

	void ConfigPane(int x, int y, int w, int h, const CspData & d)
	{
		int c = Pane(x, y, w, h, L"Configurações", L"abrir o arquivo e recarregar");
		int openW = Width(L"Abrir", F) + 20;
		int reW = Width(L"Recarregar", F) + 20;

		for (int i = 0; i < d.config.n && c + 24 <= y + h - 1; i++, c += 24)
		{
			const CspRow & r = d.config.r[i];
			Fill(x + 1, c, w - 2, 24, (i & 1) ? P.alt : P.grid);
			Fill(x + 1, c + 23, w - 2, 1, P.hair);

			bool isFolder = wcscmp(r.c2, L"Log") == 0;
			bool hasCmd = r.cmd != 0;
			int reserve = openW + 8 + (hasCmd ? reW + 4 : 0);
			Text(x + 8, c, w - reserve - 6, 24, r.c1, P.ink, F);

			int bx = x + w - 4;
			if (hasCmd)
			{
				bx -= reW;
				Button(bx, c + 2, L"Recarregar", CSPA_COMMAND, r.cmd);
				bx -= 4;
			}
			bx -= openW;
			Button(bx, c + 2, L"Abrir", isFolder ? CSPA_OPEN_LOGDIR : CSPA_OPEN_FILE, i);
		}
	}
}

// ---------------------------------------------------------------------------- public

void CspDraw(HDC hDC, int width, int height, const CspData & d)
{
	Fonts();
	DC = hDC;
	g_nHot = 0;
	SetBkMode(DC, TRANSPARENT);
	HGDIOBJ oldFont = SelectObject(DC, F);

	Fill(0, 0, width, height, P.chrome);
	Band(width, d);
	Toolbar(width, 61);

	const int top = 89, gap = 4;
	int h = height - top - gap;
	if (h < 120) h = 120;

	int wl = width * 26 / 100; if (wl > 410) wl = 410; if (wl < 290) wl = 290;
	int wr = width * 26 / 100; if (wr > 410) wr = 410; if (wr < 290) wr = 290;
	if (width < 1100) wr = 0;
	int xc = gap + wl + gap;
	int wc = width - xc - gap - (wr ? wr + gap : 0);
	int xr = width - gap - wr;

	// ---- left column
	int y = top;
	int sh = 21 + 20 + (d.servers.n ? d.servers.n : 1) * 20 + 6;
	if (sh > h * 60 / 100) sh = h * 60 / 100;
	int c = Pane(gap, y, wl, sh, L"GameServers", L"ServerList.xml");
	HeadRow(gap, c, wl, L"Canal", 126, L"Carga", L"Jogadores", 72);
	if (d.servers.n == 0) Text(gap + 8, c + 22, wl - 16, 20, L"Nenhum servidor configurado.", P.dim, F);
	else Rows(gap, c + 20, wl, y + sh - 1, d.servers, 126, 72);
	y += sh + gap;

	if (top + h - y > 45)
	{
		c = Pane(gap, y, wl, top + h - y, L"Anti-Flood e AutoUpdate", L"Config.ini");
		Rows(gap, c, wl, top + h - 1, d.settings, 140, 10);
	}

	// ---- center
	y = StatusStrip(xc, top, wc, d);
	int logH = top + h - y;
	if (logH < 80) logH = 80;
	LogPane(xc, y, wc, logH);

	// ---- right column
	if (wr)
	{
		y = top;
		int cfgH = 21 + d.config.n * 24 + 2;
		int errH = h - cfgH - gap;
		if (errH < 90) errH = 90;
		ErrorPane(xr, y, wr, errH);
		y += errH + gap;
		if (top + h - y > 45) ConfigPane(xr, y, wr, top + h - y, d);
	}

	if (!d.ready)
	{
		Text(width - 700, 63, 420, 20, L"Iniciando ConnectServer...", P.warn, FB, DT_RIGHT);
	}

	SelectObject(DC, oldFont);
}

int CspHitTest(int x, int y, int & param)
{
	POINT pt = { x, y };
	for (int i = g_nHot - 1; i >= 0; i--)
	{
		if (PtInRect(&g_Hot[i].r, pt))
		{
			param = g_Hot[i].param;
			return g_Hot[i].action;
		}
	}
	return CSPA_NONE;
}

bool CspErrorText(int row, wchar_t * out, int cap)
{
	bool ok = false;
	out[0] = 0;
	AcquireSRWLockShared(&g_LogLock);
	if (row >= 0 && row < g_nErr)
	{
		_snwprintf_s(out, cap, _TRUNCATE, L"%s  (%d vez(es), a última às %s)", g_Err[row].text, g_Err[row].count, g_Err[row].time);
		ok = true;
	}
	ReleaseSRWLockShared(&g_LogLock);
	return ok;
}

void CspSetTab(int tab) { g_iTab = tab; }
void CspToggleTheme() { g_bDark = !g_bDark; P = g_bDark ? DARK : LIGHT; }

void CspLogAdd(COLORREF color, const char * line)
{
	if (line == NULL || line[0] == 0) return;

	const char * text = line;
	char time[10] = "";
	if (line[0] == '[' && strlen(line) > 11 && line[9] == ']')
	{
		memcpy(time, line + 1, 8);
		text = line + 11;
	}

	unsigned key = Hash(text, false);
	int cat = Category(text);

	LogLine l;
	memset(&l, 0, sizeof(l));
	MultiByteToWideChar(CP_ACP, 0, time, -1, l.time, 10);
	if (MultiByteToWideChar(CP_ACP, 0, text, -1, l.text, LOG_LEN) == 0) l.text[LOG_LEN - 1] = 0;
	l.key = key;
	l.color = color;
	l.cat = cat;
	l.count = 1;

	AcquireSRWLockExclusive(&g_LogLock);

	if (g_nLog > 0 && g_Log[g_nLog - 1].key == key)
	{
		l.count = g_Log[g_nLog - 1].count + 1;
		g_nLog--;
	}

	if (g_nLog == LOG_MAX)
	{
		memmove(&g_Log[0], &g_Log[50], (LOG_MAX - 50) * sizeof(LogLine));
		g_nLog -= 50;
	}
	g_Log[g_nLog++] = l;

	if (cat == CAT_ERROR)
	{
		unsigned ek = Hash(text, true);
		ErrorGroup g;
		memset(&g, 0, sizeof(g));
		int found = -1;
		for (int i = 0; i < g_nErr; i++) if (g_Err[i].key == ek) { found = i; break; }
		if (found >= 0) g = g_Err[found];
		else if (g_nErr == _countof(g_Err)) found = 0;

		g.key = ek;
		g.count++;
		wcsncpy_s(g.text, l.text, _TRUNCATE);
		wcsncpy_s(g.time, l.time, _TRUNCATE);
		if (found >= 0)
		{
			memmove(&g_Err[found], &g_Err[found + 1], (g_nErr - found - 1) * sizeof(ErrorGroup));
			g_nErr--;
		}
		g_Err[g_nErr++] = g;
		g_nErrTotal++;
	}

	ReleaseSRWLockExclusive(&g_LogLock);
}
