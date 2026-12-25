// Interface do ChatServer: mesmo visual plano Win32/GDI do IGC.GameServer_R (GsPanel).
// A rede roda em outra thread (ChatServer.cpp) e conversa via ChatCore.h.
#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#define UNICODE
#define PSAPI_VERSION 2
#include <windows.h>
#include <windowsx.h>
#include <psapi.h>
#include <shellapi.h>
#include <algorithm>
#include <cstdio>
#include <cwchar>
#include <deque>
#include <string>
#include <thread>
#include <vector>
#include "ChatCore.h"
#include "resource.h"

#pragma comment(lib, "shell32.lib")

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

	HFONT F = NULL, FB = NULL, FSMALL = NULL, FMONO = NULL, FBIG = NULL, FTITLE = NULL;
	HDC DC = NULL;

	enum ActionId
	{
		ACT_NONE = 0,
		ACT_TAB,
		ACT_THEME,
		ACT_FILTER,
		ACT_LOGDIR,
		ACT_CONFIG,
		ACT_CLEAR,
		ACT_CLOSE_ROOM,
		ACT_SHOW_ERROR
	};

	struct Hot { RECT r; int action; int param; };
	std::vector<Hot> g_hot;

	enum LogCat { CAT_OTHER = 0, CAT_CHAT, CAT_SYSTEM, CAT_ERROR };

	struct PanelLog
	{
		std::wstring time;
		std::wstring text;
		LogLevel level;
		LogCat cat;
		unsigned key;
		int count;
	};

	struct ErrorGroup
	{
		unsigned key;
		std::wstring time;
		std::wstring text;
		int count;
	};

	ChatStatus g_status;
	std::deque<PanelLog> g_lines;
	std::vector<ErrorGroup> g_errors;
	int g_errTotal = 0;
	int g_tab = 0;
	int g_logScroll = 0;
	int g_roomScroll = 0;
	RECT g_roomRect = { 0, 0, 0, 0 };
	RECT g_logRect = { 0, 0, 0, 0 };
	int g_memMB = 0;

	HFONT MakeFont(int h, int w, const wchar_t* face)
	{
		return CreateFontW(-h, 0, 0, 0, w, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
			OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, CLEARTYPE_QUALITY, DEFAULT_PITCH, face);
	}

	void EnsureFonts()
	{
		if (F != NULL) return;
		F = MakeFont(12, FW_NORMAL, L"Segoe UI");
		FB = MakeFont(12, FW_SEMIBOLD, L"Segoe UI");
		FSMALL = MakeFont(11, FW_NORMAL, L"Segoe UI");
		FMONO = MakeFont(12, FW_NORMAL, L"Consolas");
		FBIG = MakeFont(21, FW_NORMAL, L"Consolas");
		FTITLE = MakeFont(21, FW_SEMIBOLD, L"Tahoma");
	}

	std::wstring Wide(const std::string& s)
	{
		if (s.empty()) return L"";
		int n = MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, s.c_str(), (int)s.size(), NULL, 0);
		UINT cp = CP_UTF8;
		DWORD flags = MB_ERR_INVALID_CHARS;
		if (n <= 0)
		{
			cp = 1252;
			flags = 0;
			n = MultiByteToWideChar(cp, flags, s.c_str(), (int)s.size(), NULL, 0);
		}
		if (n <= 0) return L"";
		std::wstring w((size_t)n, L'\0');
		MultiByteToWideChar(cp, flags, s.c_str(), (int)s.size(), &w[0], n);
		return w;
	}

	unsigned HashStr(const std::wstring& s, bool skipDigits)
	{
		unsigned h = 2166136261u;
		for (wchar_t ch : s)
		{
			if (skipDigits && ch >= L'0' && ch <= L'9') continue;
			h = (h ^ (unsigned)ch) * 16777619u;
		}
		return h;
	}

	LogCat Classify(const std::wstring& text, LogLevel level)
	{
		if (level == LOG_ERROR || text.find(L"ERRO") != std::wstring::npos || text.find(L"ERROR") != std::wstring::npos ||
			text.find(L"Falha") != std::wstring::npos || text.find(L"falha") != std::wstring::npos)
			return CAT_ERROR;
		if (text.find(L"sala") != std::wstring::npos || text.find(L"Sala") != std::wstring::npos ||
			text.find(L"msg") != std::wstring::npos || text.find(L"Chat") != std::wstring::npos ||
			text.find(L"filtro") != std::wstring::npos || text.find(L"Filtro") != std::wstring::npos)
			return CAT_CHAT;
		if (text.find(L"ExDB") != std::wstring::npos || text.find(L"DataServer") != std::wstring::npos ||
			text.find(L"porta") != std::wstring::npos || text.find(L"Porta") != std::wstring::npos ||
			text.find(L"config") != std::wstring::npos || text.find(L"Inici") != std::wstring::npos)
			return CAT_SYSTEM;
		return CAT_OTHER;
	}

	void Fill(int x, int y, int w, int h, COLORREF c)
	{
		if (w <= 0 || h <= 0) return;
		RECT r = { x, y, x + w, y + h };
		SetDCBrushColor(DC, c);
		FillRect(DC, &r, (HBRUSH)GetStockObject(DC_BRUSH));
	}

	void Frame(int x, int y, int w, int h, COLORREF c)
	{
		Fill(x, y, w, 1, c);
		Fill(x, y + h - 1, w, 1, c);
		Fill(x, y, 1, h, c);
		Fill(x + w - 1, y, 1, h, c);
	}

	void DrawTextBox(int x, int y, int w, int h, const wchar_t* s, COLORREF c, HFONT f, UINT align = DT_LEFT)
	{
		if (w <= 4 || s == NULL || s[0] == 0) return;
		RECT r = { x, y, x + w, y + h };
		SelectObject(DC, f);
		SetTextColor(DC, c);
		DrawTextW(DC, s, -1, &r, align | DT_SINGLELINE | DT_VCENTER | DT_NOPREFIX | DT_END_ELLIPSIS);
	}

	int TextWidth(const wchar_t* s, HFONT f)
	{
		SIZE sz = { 0, 0 };
		SelectObject(DC, f);
		GetTextExtentPoint32W(DC, s, (int)wcslen(s), &sz);
		return sz.cx;
	}

	void AddHot(int x, int y, int w, int h, int action, int param)
	{
		Hot hItem;
		SetRect(&hItem.r, x, y, x + w, y + h);
		hItem.action = action;
		hItem.param = param;
		g_hot.push_back(hItem);
	}

	int Button(int x, int y, const wchar_t* label, int action, int param, COLORREF ink = CLR_INVALID)
	{
		int w = TextWidth(label, F) + 18;
		Fill(x, y, w, 20, P.face);
		Frame(x, y, w, 20, P.line);
		DrawTextBox(x, y, w, 20, label, ink == CLR_INVALID ? P.ink : ink, F, DT_CENTER);
		AddHot(x, y, w, 20, action, param);
		return w + 4;
	}

	int Pane(int x, int y, int w, int h, const wchar_t* title, const wchar_t* note = L"")
	{
		Fill(x, y, w, h, P.grid);
		Fill(x, y, w, 21, P.head);
		Frame(x, y, w, h, P.line);
		DrawTextBox(x + 8, y, w - 16, 21, title, P.headink, FB);
		int used = TextWidth(title, FB) + 28;
		DrawTextBox(x + used, y, w - used - 8, 21, note, RGB(185,193,205), FSMALL, DT_RIGHT);
		return y + 21;
	}

	void HeadRow(int x, int y, int w, const wchar_t* a, int wa, const wchar_t* b, const wchar_t* c, int wc)
	{
		Fill(x + 1, y, w - 2, 19, P.face);
		Fill(x + 1, y + 19, w - 2, 1, P.line);
		DrawTextBox(x + 8, y, wa, 19, a, P.dim, F);
		DrawTextBox(x + 8 + wa, y, w - 16 - wa - wc, 19, b, P.dim, F);
		DrawTextBox(x + w - 8 - wc, y, wc, 19, c, P.dim, F, DT_RIGHT);
	}

	void DrawBand(int w)
	{
		Fill(0, 0, w, 58, BAND);
		Fill(0, 58, w, 3, GOLD);
		int x = w < 1200 ? 250 : 290;
		DrawTextBox(14, 7, x - 20, 26, L"IGC CHATSERVER", BRAND, FTITLE);

		wchar_t sub[96];
		swprintf_s(sub, L"Season 22 · porta %d · ExDB %d", g_status.port, g_status.exdbPort);
		DrawTextBox(14, 33, x - 20, 18, sub, RGB(170,176,185), F);
		Fill(x, 0, 1, 58, RGB(56,60,67));

		int right = w - 250;
		struct Item { const wchar_t* label; wchar_t value[48]; } items[6];
		int n = 0;
		auto push = [&](const wchar_t* label, const wchar_t* val)
		{
			items[n].label = label;
			wcscpy_s(items[n].value, val);
			n++;
		};

		wchar_t v[48];
		swprintf_s(v, L"%d", g_status.clients); push(L"Jogadores", v);
		swprintf_s(v, L"%zu", g_status.rooms.size()); push(L"Salas ativas", v);
		swprintf_s(v, L"%llu", g_status.messages); push(L"Mensagens", v);
		swprintf_s(v, L"%d", g_status.words); push(L"Filtro", v);

		unsigned long long s = g_status.startTick ? (GetTickCount64() - g_status.startTick) / 1000 : 0;
		swprintf_s(v, L"%llud %02llu:%02llu:%02llu", s / 86400, (s % 86400) / 3600, (s % 3600) / 60, s % 60);
		push(L"Tempo ligado", v);
		swprintf_s(v, L"%d MB", g_memMB); push(L"Memória", v);

		for (int i = 0; i < n; i++)
		{
			int cw = TextWidth(items[i].value, FBIG);
			int lw = TextWidth(items[i].label, FSMALL);
			if (lw > cw) cw = lw;
			cw += 26;
			if (x + cw > right) break;
			DrawTextBox(x + 13, 8, cw - 20, 16, items[i].label, RGB(154,161,171), FSMALL);
			DrawTextBox(x + 13, 26, cw - 16, 24, items[i].value, RGB(255,255,255), FBIG);
			x += cw;
			Fill(x, 0, 1, 58, RGB(56,60,67));
		}

		struct Led { const wchar_t* name; bool on; } leds[4] = {
			{ L"TCP Chat", g_status.listening && !g_status.listenFailed },
			{ L"DataServer", g_status.exdb },
			{ L"Filtro ativo", g_status.words > 0 },
			{ L"Gravando log", true }
		};
		for (int i = 0; i < 4; i++)
		{
			int lx = w - 238 + (i % 2) * 116;
			int ly = 9 + (i / 2) * 20;
			Fill(lx, ly + 5, 9, 9, leds[i].on ? RGB(67,209,106) : RGB(255,60,60));
			DrawTextBox(lx + 15, ly, 100, 19, leds[i].name, leds[i].on ? RGB(255,255,255) : RGB(255,122,122), F);
		}
	}

	void DrawToolbar(int w, int y)
	{
		Fill(0, y, w, 24, P.face);
		Fill(0, y + 23, w, 1, P.line);
		const wchar_t* themeLbl = g_bDark ? L"Tema claro" : L"Tema escuro";
		int bx = w - 8 - (TextWidth(themeLbl, F) + 18);
		Button(bx, y + 2, themeLbl, ACT_THEME, 0);
	}

	int DrawStatusStrip(int x, int y, int w)
	{
		int h = 68;
		int c = Pane(x, y, w, h, L"Status do ChatServer", L"serviço de chat privado e salas");

		const wchar_t* state = L"INICIANDO";
		COLORREF stateCol = P.warn;
		if (g_status.listenFailed) { state = L"PORTA OCUPADA"; stateCol = P.bad; }
		else if (g_status.listening && g_status.exdb) { state = L"ONLINE"; stateCol = P.ok; }
		else if (g_status.listening) { state = L"SEM DATASERVER"; stateCol = P.warn; }

		DrawTextBox(x + 10, c + 4, 210, 16, L"Estado", P.dim, F);
		DrawTextBox(x + 10, c + 20, 210, 24, state, stateCol, FBIG);

		wchar_t info[96];
		swprintf_s(info, L"Chat:%d · ExDB:%d · %d palavras no filtro", g_status.port, g_status.exdbPort, g_status.words);
		DrawTextBox(x + 225, c + 16, w - 235, 22, info, P.dim, F, DT_RIGHT);
		return y + h + 4;
	}

	void DrawRoomsPane(int x, int y, int w, int h)
	{
		SetRect(&g_roomRect, x, y, x + w, y + h);
		int c = Pane(x, y, w, h, L"Conversas ativas", L"role para ver mais");
		HeadRow(x, c, w, L"Sala / Participantes", w - 148, L"Online", L"", 64);

		int rowY = c + 20;
		int avail = y + h - 2 - rowY;
		int rowH = 26;
		int maxRows = std::max(0, avail / rowH);
		int maxScroll = std::max(0, (int)g_status.rooms.size() - maxRows);
		g_roomScroll = std::min(std::max(g_roomScroll, 0), maxScroll);

		if (g_status.rooms.empty())
		{
			DrawTextBox(x + 8, rowY + 4, w - 16, 20, L"Nenhuma conversa aberta agora.", P.dim, F);
			return;
		}

		for (int i = 0; i < maxRows && i + g_roomScroll < (int)g_status.rooms.size(); i++, rowY += rowH)
		{
			const ChatRoomInfo& room = g_status.rooms[(size_t)(i + g_roomScroll)];
			Fill(x + 1, rowY, w - 2, rowH, (i & 1) ? P.alt : P.grid);
			Fill(x + 1, rowY + rowH - 1, w - 2, 1, P.hair);

			Fill(x + 8, rowY + 9, 8, 8, room.online > 0 ? P.ok : P.dim);
			std::wstring members = L"#" + std::to_wstring(room.number) + L"  " + Wide(room.members);
			DrawTextBox(x + 22, rowY, w - 150, rowH, members.c_str(), P.ink, F);

			wchar_t onl[24];
			swprintf_s(onl, L"%d/%d", room.online, room.total);
			DrawTextBox(x + w - 126, rowY, 44, rowH, onl, room.online > 0 ? P.ok : P.dim, F, DT_RIGHT);

			Button(x + w - 76, rowY + 3, L"Encerrar", ACT_CLOSE_ROOM, room.number, P.bad);
		}
	}

	void DrawLogPane(int x, int y, int w, int h)
	{
		SetRect(&g_logRect, x, y, x + w, y + h);
		static const wchar_t* TABS[4] = { L"Tudo", L"Chat", L"Sistema", L"Erros" };
		Fill(x, y, w, h, P.face);
		int tx = x + 4;

		for (int i = 0; i < 4; i++)
		{
			wchar_t label[32];
			if (i == 3 && g_errTotal > 0) swprintf_s(label, L"Erros (%d)", g_errTotal);
			else wcscpy_s(label, TABS[i]);
			int tw = TextWidth(label, F) + 28;
			Fill(tx, y + 3, tw, 22, i == g_tab ? LOGBG : P.chrome);
			Frame(tx, y + 3, tw, 22, i == g_tab ? LOGBG : P.line);
			DrawTextBox(tx, y + 3, tw, 22, label, i == g_tab ? RGB(255,255,255) : P.ink, F, DT_CENTER);
			AddHot(tx, y + 3, tw, 22, ACT_TAB, i);
			tx += tw + 2;
		}

		if (g_logScroll > 0)
		{
			DrawTextBox(tx + 8, y + 3, x + w - tx - 16, 22, L"rolagem parada (role para baixo)", P.warn, FSMALL, DT_RIGHT);
		}

		int ly = y + 25;
		int lh = h - 25;
		Fill(x, ly, w, lh, LOGBG);
		Frame(x, y, w, h, P.line);

		const int lineH = 18;
		int rows = (lh - 6) / lineH;
		if (rows <= 0) return;

		std::vector<const PanelLog*> filtered;
		filtered.reserve(g_lines.size());
		for (const PanelLog& l : g_lines)
		{
			if ((g_tab == 1 && l.cat != CAT_CHAT) || (g_tab == 2 && l.cat != CAT_SYSTEM) || (g_tab == 3 && l.cat != CAT_ERROR))
				continue;
			filtered.push_back(&l);
		}

		int total = (int)filtered.size();
		g_logScroll = std::min(std::max(g_logScroll, 0), std::max(0, total - rows));
		int timeW = TextWidth(L"00:00:00", FMONO) + 10;
		int row = ly + lh - 3 - lineH;
		int lastIdx = total - 1 - g_logScroll;

		for (int i = lastIdx; i >= 0 && rows > 0; i--, row -= lineH, rows--)
		{
			const PanelLog& l = *filtered[(size_t)i];
			COLORREF col = l.level == LOG_OK ? RGB(111,224,143)
				: l.level == LOG_WARN ? RGB(224,168,74)
				: (l.level == LOG_ERROR || l.cat == CAT_ERROR) ? RGB(255,122,122)
				: LOGINK;

			int tag = 0;
			wchar_t rep[24] = L"";
			if (l.count > 1)
			{
				swprintf_s(rep, L"repetiu %d×", l.count);
				tag = TextWidth(rep, FMONO) + 12;
			}

			DrawTextBox(x + 8, row, timeW, lineH, l.time.c_str(), RGB(125,130,138), FMONO);
			int room = w - 16 - timeW - tag - 8;
			DrawTextBox(x + 8 + timeW, row, room, lineH, l.text.c_str(), col, FMONO);
			if (tag)
			{
				int txPos = TextWidth(l.text.c_str(), FMONO);
				if (txPos > room) txPos = room;
				txPos += x + 8 + timeW + 8;
				Fill(txPos, row + 1, tag, 16, RGB(42,45,85));
				DrawTextBox(txPos, row, tag, lineH, rep, RGB(207,210,255), FMONO, DT_CENTER);
			}
		}
	}

	void DrawErrorPane(int x, int y, int w, int h)
	{
		int c = Pane(x, y, w, h, L"Erros", L"clique para ler inteiro");
		HeadRow(x, c, w, L"Hora", 62, L"Mensagem", L"Vezes", 44);
		int row = c + 20;

		if (g_errors.empty())
		{
			DrawTextBox(x + 8, row + 2, w - 16, 20, L"Nenhum erro desde que ligou.", P.ok, F);
			return;
		}

		for (int i = (int)g_errors.size() - 1; i >= 0 && row + 20 <= y + h - 2; i--, row += 20)
		{
			const ErrorGroup& e = g_errors[(size_t)i];
			wchar_t n[16];
			swprintf_s(n, L"%d", e.count);
			Fill(x + 1, row, w - 2, 20, (((int)g_errors.size() - 1 - i) & 1) ? P.alt : P.grid);
			Fill(x + 1, row + 19, w - 2, 1, P.hair);
			DrawTextBox(x + 8, row, 58, 20, e.time.c_str(), P.dim, F);
			DrawTextBox(x + 70, row, w - 122, 20, e.text.c_str(), P.bad, F);
			AddHot(x, row, w, 20, ACT_SHOW_ERROR, i);
			DrawTextBox(x + w - 52, row, 44, 20, n, P.ink, F, DT_RIGHT);
		}
	}

	void DrawConfigPane(int x, int y, int w, int h)
	{
		int c = Pane(x, y, w, h, L"Configurações", L"abrir ou executar");
		struct Item { const wchar_t* label; const wchar_t* btn; int action; } rows[4] = {
			{ L"config.ini", L"Abrir", ACT_CONFIG },
			{ L"Filtro de palavras", L"Recarregar", ACT_FILTER },
			{ L"Pasta LOG", L"Abrir", ACT_LOGDIR },
			{ L"Histórico na tela", L"Limpar", ACT_CLEAR }
		};

		for (int i = 0; i < 4 && c + 24 <= y + h - 1; i++, c += 24)
		{
			Fill(x + 1, c, w - 2, 24, (i & 1) ? P.alt : P.grid);
			Fill(x + 1, c + 23, w - 2, 1, P.hair);
			int bw = TextWidth(rows[i].btn, F) + 18;
			DrawTextBox(x + 8, c, w - bw - 20, 24, rows[i].label, P.ink, F);
			Button(x + w - bw - 4, c + 2, rows[i].btn, rows[i].action, 0);
		}
	}

	void PaintAll(HDC hdc, int width, int height)
	{
		EnsureFonts();
		DC = hdc;
		g_hot.clear();
		SetBkMode(DC, TRANSPARENT);
		HGDIOBJ oldFont = SelectObject(DC, F);

		Fill(0, 0, width, height, P.chrome);
		DrawBand(width);
		DrawToolbar(width, 61);

		const int top = 89, gap = 4;
		int h = height - top - gap;
		if (h < 120) h = 120;

		int wl = width * 28 / 100; if (wl > 400) wl = 400; if (wl < 260) wl = 260;
		int wr = width * 25 / 100; if (wr > 380) wr = 380; if (wr < 260) wr = 260;
		if (width < 1100) wr = 0;
		int xc = gap + wl + gap;
		int wc = width - xc - gap - (wr ? wr + gap : 0);
		int xr = width - gap - wr;

		DrawRoomsPane(gap, top, wl, h);

		int y = DrawStatusStrip(xc, top, wc);
		int logH = top + h - y;
		if (logH < 80) logH = 80;
		DrawLogPane(xc, y, wc, logH);

		if (wr)
		{
			int cfgH = 21 + 4 * 24 + 2;
			int errH = h - cfgH - gap;
			if (errH < 90) errH = 90;
			DrawErrorPane(xr, top, wr, errH);
			if (top + h - (top + errH + gap) > 45)
				DrawConfigPane(xr, top + errH + gap, wr, top + h - (top + errH + gap));
		}

		SelectObject(DC, oldFont);
	}

	int HitTest(int x, int y, int& param)
	{
		POINT pt = { x, y };
		for (int i = (int)g_hot.size() - 1; i >= 0; i--)
		{
			if (PtInRect(&g_hot[(size_t)i].r, pt))
			{
				param = g_hot[(size_t)i].param;
				return g_hot[(size_t)i].action;
			}
		}
		return ACT_NONE;
	}

	void OnClick(HWND hWnd, int x, int y)
	{
		int param = 0;
		switch (HitTest(x, y, param))
		{
		case ACT_TAB:
			g_tab = param;
			g_logScroll = 0;
			break;
		case ACT_THEME:
			g_bDark = !g_bDark;
			P = g_bDark ? DARK : LIGHT;
			break;
		case ACT_FILTER:
			ChatCommandReloadWords();
			break;
		case ACT_LOGDIR:
			CreateDirectoryW(L"LOG", NULL);
			ShellExecuteW(hWnd, L"open", L"LOG", NULL, NULL, SW_SHOWNORMAL);
			break;
		case ACT_CONFIG:
			ShellExecuteW(hWnd, L"open", L"notepad.exe", L"config.ini", NULL, SW_SHOWNORMAL);
			break;
		case ACT_CLEAR:
			g_lines.clear();
			g_logScroll = 0;
			break;
		case ACT_SHOW_ERROR:
			if (param >= 0 && param < (int)g_errors.size())
			{
				const ErrorGroup& e = g_errors[(size_t)param];
				wchar_t msg[512];
				swprintf_s(msg, L"%s  (%d vez(es), a última às %s)", e.text.c_str(), e.count, e.time.c_str());
				MessageBoxW(hWnd, msg, L"Erro", MB_OK | MB_ICONWARNING);
			}
			break;
		case ACT_CLOSE_ROOM:
			{
				std::wstring question = L"Encerrar a sala " + std::to_wstring(param) + L"? Os jogadores saem da conversa.";
				if (MessageBoxW(hWnd, question.c_str(), L"ChatServer", MB_YESNO | MB_ICONQUESTION | MB_DEFBUTTON2) == IDYES)
					ChatCommandCloseRoom(param);
			}
			break;
		default:
			return;
		}
		InvalidateRect(hWnd, NULL, FALSE);
	}

	void Refresh()
	{
		g_status = ChatGetStatus();

		PROCESS_MEMORY_COUNTERS pmc = { sizeof(pmc) };
		if (GetProcessMemoryInfo(GetCurrentProcess(), &pmc, sizeof(pmc)))
			g_memMB = (int)(pmc.WorkingSetSize / (1024 * 1024));

		std::vector<LogLine> fresh;
		ChatTakeLog(fresh);
		for (LogLine& raw : fresh)
		{
			std::wstring w = Wide(raw.text);
			std::wstring timeStr;
			std::wstring body = w;
			if (w.size() > 11 && w[0] == L'[' && w[9] == L']')
			{
				timeStr = w.substr(1, 8);
				body = w.substr(11);
			}
			else
			{
				SYSTEMTIME st;
				GetLocalTime(&st);
				wchar_t tbuf[16];
				swprintf_s(tbuf, L"%02d:%02d:%02d", st.wHour, st.wMinute, st.wSecond);
				timeStr = tbuf;
			}

			unsigned key = HashStr(body, false);
			LogCat cat = Classify(body, raw.level);

			if (!g_lines.empty() && g_lines.back().key == key)
			{
				g_lines.back().count++;
				g_lines.back().time = timeStr;
			}
			else
			{
				PanelLog pl;
				pl.time = timeStr;
				pl.text = body;
				pl.level = raw.level;
				pl.cat = cat;
				pl.key = key;
				pl.count = 1;
				g_lines.push_back(pl);
				if (g_logScroll > 0) g_logScroll++;
			}

			if (cat == CAT_ERROR)
			{
				unsigned ek = HashStr(body, true);
				int found = -1;
				for (size_t i = 0; i < g_errors.size(); i++)
					if (g_errors[i].key == ek) { found = (int)i; break; }

				ErrorGroup eg;
				if (found >= 0)
				{
					eg = g_errors[(size_t)found];
					g_errors.erase(g_errors.begin() + found);
				}
				else
				{
					if (g_errors.size() >= 20) g_errors.erase(g_errors.begin());
					eg.key = ek;
					eg.count = 0;
				}
				eg.count++;
				eg.time = timeStr;
				eg.text = body.size() > 130 ? body.substr(0, 130) : body;
				g_errors.push_back(eg);
				g_errTotal++;
			}
		}

		while (g_lines.size() > 1000) g_lines.pop_front();
	}

	LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
	{
		switch (msg)
		{
		case WM_TIMER:
			Refresh();
			InvalidateRect(hWnd, NULL, FALSE);
			return 0;

		case WM_ERASEBKGND:
			return 1;

		case WM_PAINT:
			{
				PAINTSTRUCT ps;
				HDC dc = BeginPaint(hWnd, &ps);
				RECT rc;
				GetClientRect(hWnd, &rc);
				if (rc.right > 0 && rc.bottom > 0)
				{
					HDC memory = CreateCompatibleDC(dc);
					HBITMAP bitmap = CreateCompatibleBitmap(dc, rc.right, rc.bottom);
					HGDIOBJ old = SelectObject(memory, bitmap);
					PaintAll(memory, rc.right, rc.bottom);
					BitBlt(dc, 0, 0, rc.right, rc.bottom, memory, 0, 0, SRCCOPY);
					SelectObject(memory, old);
					DeleteObject(bitmap);
					DeleteDC(memory);
				}
				EndPaint(hWnd, &ps);
			}
			return 0;

		case WM_MOUSEMOVE:
			{
				int dummy = 0;
				int hit = HitTest(GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam), dummy);
				SetCursor(LoadCursorW(NULL, hit != ACT_NONE ? IDC_HAND : IDC_ARROW));
			}
			return 0;

		case WM_SETCURSOR:
			if (LOWORD(lParam) == HTCLIENT) return TRUE;
			break;

		case WM_LBUTTONDOWN:
			SetFocus(hWnd);
			OnClick(hWnd, GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam));
			return 0;

		case WM_MOUSEWHEEL:
			{
				POINT p = { GET_X_LPARAM(lParam), GET_Y_LPARAM(lParam) };
				ScreenToClient(hWnd, &p);
				int steps = GET_WHEEL_DELTA_WPARAM(wParam) / WHEEL_DELTA;
				if (PtInRect(&g_roomRect, p)) g_roomScroll -= steps;
				else g_logScroll = std::max(0, g_logScroll + steps * 3);
				InvalidateRect(hWnd, NULL, FALSE);
			}
			return 0;

		case WM_GETMINMAXINFO:
			((MINMAXINFO*)lParam)->ptMinTrackSize.x = 920;
			((MINMAXINFO*)lParam)->ptMinTrackSize.y = 580;
			return 0;

		case WM_CLOSE:
			if (ChatGetStatus().clients > 0 &&
				MessageBoxW(hWnd, L"Há jogadores conversando. Fechar o ChatServer mesmo assim?", L"ChatServer",
					MB_YESNO | MB_ICONWARNING | MB_DEFBUTTON2) != IDYES)
				return 0;
			DestroyWindow(hWnd);
			return 0;

		case WM_DESTROY:
			KillTimer(hWnd, 1);
			PostQuitMessage(0);
			return 0;
		}

		return DefWindowProcW(hWnd, msg, wParam, lParam);
	}
}

int WINAPI wWinMain(_In_ HINSTANCE instance, _In_opt_ HINSTANCE, _In_ PWSTR, _In_ int show)
{
	wchar_t path[MAX_PATH];
	GetModuleFileNameW(NULL, path, MAX_PATH);
	wchar_t* slash = wcsrchr(path, L'\\');
	if (slash) { *slash = 0; SetCurrentDirectoryW(path); }

	WNDCLASSEXW wc = { sizeof(wc) };
	wc.lpfnWndProc = WndProc;
	wc.hInstance = instance;
	wc.hIcon = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 48, 48, 0);
	wc.hIconSm = (HICON)LoadImageW(instance, MAKEINTRESOURCEW(IDI_APP), IMAGE_ICON, 16, 16, 0);
	wc.hCursor = LoadCursorW(NULL, IDC_ARROW);
	wc.lpszClassName = L"IGCChatServerWindow";
	RegisterClassExW(&wc);

	int initW = 1320, initH = 780;
	RECT rcWork;
	int initX = CW_USEDEFAULT, initY = CW_USEDEFAULT;
	if (SystemParametersInfoW(SPI_GETWORKAREA, 0, &rcWork, 0))
	{
		initW = std::min(1320, (int)(rcWork.right - rcWork.left));
		initH = std::min(780, (int)(rcWork.bottom - rcWork.top));
		initX = rcWork.left;
		initY = rcWork.top;
	}

	HWND hWnd = CreateWindowExW(0, wc.lpszClassName, L"IGC ChatServer", WS_OVERLAPPEDWINDOW,
		initX, initY, initW, initH, NULL, NULL, instance, NULL);
	if (!hWnd) return 1;

	ShowWindow(hWnd, show);

	std::thread server(ChatServerRun);
	SetTimer(hWnd, 1, 500, NULL);

	MSG msg;
	while (GetMessageW(&msg, NULL, 0, 0) > 0)
	{
		TranslateMessage(&msg);
		DispatchMessageW(&msg);
	}

	ChatServerStop();
	server.join();
	return 0;
}
