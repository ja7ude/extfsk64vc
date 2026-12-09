//Copyright+LGPL

//-----------------------------------------------------------------------------------------------------------------------------------------------
// Copyright 2000-2017 Makoto Mori, Nobuyuki Oba
//-----------------------------------------------------------------------------------------------------------------------------------------------
// This file is part of EXTFSK64.

// EXTFSK64 is free software: you can redistribute it and/or modify it under the terms of the GNU Lesser General Public License
// as published by the Free Software Foundation, either version 3 of the License, or (at your option) any later version.

// EXTFSK64 is distributed in the hope that it will be useful, but WITHOUT ANY WARRANTY; without even the implied warranty of
// MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU Lesser General Public License for more details.

// You should have received a copy of the GNU Lesser General Public License along with EXTFSK64.  If not, see
// <http://www.gnu.org/licenses/>.
//---------------------------------------------------------------------------------------------------------------------------------------------

#include "Main.h"

SYS sys;

const char* const TExtFSK::s_ClassName = "EXTFSK64_Window";

//---------------------------------------------------------------------------
void CALLBACK TimeProc(UINT uID, UINT uMsg, DWORD_PTR dwUser, DWORD_PTR dw1, DWORD_PTR dw2)
{
	(void)uMsg;
	(void)dw1;
	(void)dw2;
	ASSERT(dwUser);

	TExtFSK* pMain = reinterpret_cast<TExtFSK*>(dwUser);
	if (pMain == NULL || uID != pMain->m_uTimerID) {
		return;
	}

	pMain->m_fsk.Timer();
}

void TExtFSK::TimeProc2(void)
{
	m_fsk.Timer();
}

//---------------------------------------------------------------------------
void SetDirName(LPSTR t, LPCSTR pName)
{
	char drive[_MAX_DRIVE];
	char dir[_MAX_DIR];
	char name[_MAX_FNAME];
	char ext[_MAX_EXT];

	_splitpath_s(pName, drive, _MAX_DRIVE, dir, _MAX_DIR, name, _MAX_FNAME, ext, _MAX_EXT);
	snprintf(t, MAX_PATH, "%s%s", drive, dir);
}

static std::string ReplaceExtension(const char* path, const char* newExt)
{
	std::string s(path ? path : "");
	size_t slash = s.find_last_of("\\/");
	size_t dot = s.rfind('.');
	if (dot != std::string::npos && (slash == std::string::npos || dot > slash)) {
		s.replace(dot + 1, std::string::npos, newExt);
	}
	else {
		s += '.';
		s += newExt;
	}
	return s;
}

static WORD htow(LPCSTR p)
{
	int d = 0;
	for (; *p; p++) {
		if ((*p != ' ') && (*p != '$')) {
			d = d << 4;
			d += *p & 0x0f;
			if (*p >= 'A') {
				d += 9;
			}
		}
	}
	return static_cast<WORD>(d);
}

//---------------------------------------------------------------------------
void _bOutport(WORD port, BYTE c)
{
	if (sys.m_pDLPort) {
		sys.m_pDLPort->bOutport(port, c);
	}
	else if (!sys.m_WinNT) {
		// Should not execute the following code on platforms of WinNT, 2000, XP+.
		__outbyte(port, c);
	}
}

BYTE _bInport(WORD port)
{
	if (sys.m_pDLPort) {
		return sys.m_pDLPort->bInport(port);
	}
	else if (!sys.m_WinNT) {
		// Should not execute the following code on platforms of WinNT, 2000, XP+.
		return __inbyte(port);
	}
	else {
		return 0xff;
	}
}

void InitDLPort(void)
{
	if (sys.m_WinNT && sys.m_pDLPort == NULL) {
		sys.m_pDLPort = new CDLPort(sys.m_BgnDir);
		ASSERT(sys.m_pDLPort);
		if (sys.m_pDLPort && !sys.m_pDLPort->IsOpen()) {
			delete sys.m_pDLPort;
			sys.m_pDLPort = NULL;
		}
	}
}

void CleanupDLPort(void)
{
	if (sys.m_pDLPort != NULL) {
		delete sys.m_pDLPort;
		sys.m_pDLPort = NULL;
	}
}

//***************************************************************************
// CDLPort class
CDLPort::CDLPort(LPCSTR pPath)
	: m_hDLib(NULL)
	, m_Path(pPath ? pPath : "")
	, ReadPort(NULL)
	, WritePort(NULL)
{
	while (!m_Path.empty() && (m_Path.back() == '\\' || m_Path.back() == '/')) {
		m_Path.pop_back();
	}

#ifdef _WIN64
	const char* dllName = "inpoutx64.dll";
#else
	const char* dllName = "inpout32.dll";
#endif

	std::string fullPath = m_Path.empty() ? std::string(dllName) : (m_Path + "\\" + dllName);
	if (!IsFile(fullPath.c_str())) {
		return;
	}

	m_hDLib = ::LoadLibraryA(fullPath.c_str());
	if (m_hDLib == NULL) {
		return;
	}

	ReadPort = reinterpret_cast<dlReadPort>(::GetProcAddress(m_hDLib, "Inp32"));
	if (ReadPort == NULL) {
		::FreeLibrary(m_hDLib);
		m_hDLib = NULL;
		return;
	}

	WritePort = reinterpret_cast<dlWritePort>(::GetProcAddress(m_hDLib, "Out32"));
	if (WritePort == NULL) {
		::FreeLibrary(m_hDLib);
		m_hDLib = NULL;
		return;
	}
}

CDLPort::~CDLPort()
{
	if (m_hDLib != NULL) {
		::FreeLibrary(m_hDLib);
		m_hDLib = NULL;
	}
}

BOOL CDLPort::IsFile(LPCSTR pName)
{
	HANDLE hFile = ::CreateFileA(
		pName,
		0,
		FILE_SHARE_READ,
		NULL,
		OPEN_EXISTING,
		0,
		NULL
	);
	if (hFile != INVALID_HANDLE_VALUE) {
		::CloseHandle(hFile);
	}
	return hFile != INVALID_HANDLE_VALUE;
}

BYTE CDLPort::bInport(WORD port)
{
	return static_cast<BYTE>(ReadPort(static_cast<short>(port)));
}

void CDLPort::bOutport(WORD port, BYTE c)
{
	WritePort(static_cast<short>(port), static_cast<short>(c));
}

//***************************************************************************
// CFSK class
CFSK::CFSK(void)
	: m_hPort(INVALID_HANDLE_VALUE)
	, m_wPortA(0)
	, m_bPortD(0)
	, m_BLen(5)
	, m_nFSK(0)
	, m_nPTT(2)
	, m_Sequence(0)
	, m_Count(0)
	, m_BCount(0)
	, m_NowD(0)
	, m_StgD(-1)
	, m_Idle(1)
	, m_invFSK(0)
	, m_oFSK(1)
	, m_aFSK(-1)
	, m_invPTT(0)
	, m_oPTT(0)
	, m_aPTT(-1)
	, m_ErrorAccess(0)
	, m_Baud(45)
{
	::InitializeCriticalSection(&m_cs);
	Init();
#if MeasureAccuracy
	::QueryPerformanceFrequency(&m_liFreq);
	m_liPOld.HighPart = -1;
	m_dlDiff = 0;
#endif
}

CFSK::~CFSK()
{
	::DeleteCriticalSection(&m_cs);
}

void CFSK::Init(void)
{
	m_hPort = INVALID_HANDLE_VALUE;
	m_StgD.store(-1, std::memory_order_relaxed);
	m_nFSK = 0;
	m_nPTT = 2;
	m_Sequence = 0;
	m_Count = 0;
	m_oFSK = 1;
	m_aFSK = -1;
	m_oPTT.store(0, std::memory_order_relaxed);
	m_aPTT = -1;
}

void CFSK::Disable(void)
{
	::EnterCriticalSection(&m_cs);
	m_hPort = INVALID_HANDLE_VALUE;
	::LeaveCriticalSection(&m_cs);
}

void CFSK::SetHandle(HANDLE hPort, int nFSK, int nPTT)
{
	::EnterCriticalSection(&m_cs);
	m_hPort = INVALID_HANDLE_VALUE;
	m_nFSK = nFSK;
	m_nPTT = nPTT;
	m_aFSK = -1;
	m_aPTT = -1;
	m_hPort = hPort;
	m_ErrorAccess = 0;
	::LeaveCriticalSection(&m_cs);
}

//	para:	Upper16bits	Speed(eg. 45)
//			Lower16bits	b1-b0	Stop (0-1, 1-1.5, 2-2)
//						b5-b2	Length
void CFSK::SetPara(LONG para)
{
	int len = (para >> 2) & 0x000f;
	m_BLen = (len > 0) ? len : 5;
}

void CFSK::SetPortLocked(int port, int sw)
{
	if (!m_wPortA) {
		switch (port) {
			case ptTXD:
				::EscapeCommFunction(m_hPort, sw ? SETBREAK : CLRBREAK);
				break;
			case ptRTS:
				::EscapeCommFunction(m_hPort, sw ? SETRTS : CLRRTS);
				break;
			case ptDTR:
				::EscapeCommFunction(m_hPort, sw ? SETDTR : CLRDTR);
				break;
		}
	}
	else {
		if (m_ErrorAccess) {
			return;
		}

		m_ErrorAccess++;
		switch (port) {
			case ptDL:
				if (sw) {
					m_bPortD |= static_cast<BYTE>(0x0f);
				}
				else {
					m_bPortD &= static_cast<BYTE>(~0x0f);
				}
				_bOutport(m_wPortA, m_bPortD);
				break;
			case ptDH:
				if (sw) {
					m_bPortD |= static_cast<BYTE>(0xf0);
				}
				else {
					m_bPortD &= static_cast<BYTE>(~0xf0);
				}
				_bOutport(m_wPortA, m_bPortD);
				break;
			case ptSTROBE:
				_bOutport(static_cast<WORD>(m_wPortA + 2), static_cast<BYTE>(sw ? 0x0d : 0x0c));
				break;
		}
		m_ErrorAccess--;
	}
}

void CFSK::SetPort(int port, int sw)
{
	::EnterCriticalSection(&m_cs);
	if (IsOpen()) {
		SetPortLocked(port, sw);
	}
	::LeaveCriticalSection(&m_cs);
}

void CFSK::Timer(void)
{
	if (!m_Count) {
		switch (m_Sequence) {
			case 1: // output data
				m_oFSK = (m_NowD & 1) ? 1 : 0;
				m_NowD = m_NowD >> 1;
				m_BCount--;
				if (!m_BCount) {
					m_Sequence++;
				}
				m_Count = 1;
				break;

			case 2: // output stop-bit
				m_oFSK = 1;
				m_Count = 2;
				m_Sequence = 0;
				break;

			default: {
				int nextByte = m_StgD.exchange(-1, std::memory_order_acq_rel);
				if (nextByte != -1) {
					m_NowD = nextByte;
					m_BCount = m_BLen;
					m_oFSK = 0; // output start-bit
					m_Sequence = 1;
					m_Count = 1;
					m_Idle = 0;
#if MeasureAccuracy
					if (::QueryPerformanceCounter(&m_liPCur)) {
						if (m_liPOld.HighPart != -1) {
							m_dlDiff = m_liPCur.QuadPart - m_liPOld.QuadPart;
						}
						m_liPOld = m_liPCur;
					}
#endif
				}
				else {
					m_oFSK = 1; // output mark signal.
					m_Idle = 1;
#if MeasureAccuracy
					m_liPOld.HighPart = -1;
#endif
				}
				break;
			}
		}
	}
	else {
		m_Count--;
	}

	::EnterCriticalSection(&m_cs);
	if (IsOpen()) {
		int invFSK = m_invFSK.load(std::memory_order_acquire);
		if (m_oFSK != m_aFSK) {
			m_aFSK = m_oFSK;
			SetPortLocked(m_nFSK, invFSK ? m_oFSK : !m_oFSK);
		}

		int oPTT = m_oPTT.load(std::memory_order_acquire);
		int invPTT = m_invPTT.load(std::memory_order_acquire);
		if (oPTT != m_aPTT) {
			if (oPTT || m_Idle) {
				m_aPTT = oPTT;
				SetPortLocked(m_nPTT, invPTT ? !oPTT : oPTT);
			}
		}
	}
	::LeaveCriticalSection(&m_cs);
}

void CFSK::SetPTT(int sw)
{
	int prev = m_oPTT.exchange(sw, std::memory_order_acq_rel);
	if (prev != sw && sw) {
		SetDelay(8);
	}
}

//***************************************************************************
// TExtFSK (MainWindow) class
//---------------------------------------------------------------------------
BOOL TExtFSK::RegisterWindowClass(HINSTANCE hInst)
{
	WNDCLASSEXA wc;
	if (::GetClassInfoExA(hInst, s_ClassName, &wc)) {
		return TRUE;
	}

	ZeroMemory(&wc, sizeof(wc));
	wc.cbSize = sizeof(wc);
	wc.style = CS_HREDRAW | CS_VREDRAW;
	wc.lpfnWndProc = TExtFSK::WndProc;
	wc.cbClsExtra = 0;
	wc.cbWndExtra = sizeof(LONG_PTR);
	wc.hInstance = hInst;
	wc.hIcon = ::LoadIconA(hInst, MAKEINTRESOURCEA(IDI_EXTFSK64));
	wc.hIconSm = static_cast<HICON>(::LoadImageA(hInst, MAKEINTRESOURCEA(IDI_EXTFSK64), IMAGE_ICON, 16, 16, LR_DEFAULTCOLOR));
	wc.hCursor = ::LoadCursorA(NULL, IDC_ARROW);
	wc.hbrBackground = reinterpret_cast<HBRUSH>(COLOR_BTNFACE + 1);
	wc.lpszMenuName = NULL;
	wc.lpszClassName = s_ClassName;

	return ::RegisterClassExA(&wc) != 0;
}

void TExtFSK::UnregisterWindowClass(HINSTANCE hInst)
{
	::UnregisterClassA(s_ClassName, hInst);
}

LRESULT CALLBACK TExtFSK::WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam)
{
	TExtFSK* self = NULL;
	if (msg == WM_NCCREATE) {
		CREATESTRUCTA* cs = reinterpret_cast<CREATESTRUCTA*>(lParam);
		self = static_cast<TExtFSK*>(cs->lpCreateParams);
		::SetWindowLongPtrA(hWnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
		self->m_hWnd = hWnd;
	}
	else {
		self = reinterpret_cast<TExtFSK*>(::GetWindowLongPtrA(hWnd, GWLP_USERDATA));
	}

	if (self != NULL) {
		return self->HandleMessage(msg, wParam, lParam);
	}
	return ::DefWindowProcA(hWnd, msg, wParam, lParam);
}

TExtFSK::TExtFSK(void)
	: m_hWnd(NULL)
	, m_hPortLabel(NULL)
	, m_hPortCombo(NULL)
	, m_hComStat(NULL)
	, m_hBtnMin(NULL)
	, m_hGrpFSK(NULL)
	, m_hGrpPTT(NULL)
	, m_hChkInvFSK(NULL)
	, m_hChkInvPTT(NULL)
	, m_hLabelBaud(NULL)
	, m_hMemo(NULL)
	, m_hTooltip(NULL)
	, m_hFontMain(NULL)
	, m_hFontMemo(NULL)
	, m_hBrComStat(NULL)
	, m_clrComStat(::GetSysColor(COLOR_BTNFACE))
	, m_clrBaud(RGB(0, 0, 0))
	, m_dwUiThreadId(::GetCurrentThreadId())
	, m_PendingClear(false)
	, m_Left(0)
	, m_Top(0)
	, m_WindowState(wsNormalVal)
	, m_DisEvent(1)
	, m_ptt(0)
	, m_X(0)
	, m_nFSKIndex(0)
	, m_nPTTIndex(2)
	, m_bInvFSK(FALSE)
	, m_bInvPTT(FALSE)
	, m_hPort(INVALID_HANDLE_VALUE)
	, m_uTimerID(0)
	, m_wPortA(0)
	, m_wLPTA(0)
	, highTimer(NULL)
	, dblRate(0.011)
{
	ZeroMemory(&m_hRadioFSK, sizeof(m_hRadioFSK));
	ZeroMemory(&m_hRadioPTT, sizeof(m_hRadioPTT));
	ZeroMemory(&m_TimeCaps, sizeof(m_TimeCaps));
	ZeroMemory(&m_dcb, sizeof(m_dcb));
	ZeroMemory(&m_wLPT, sizeof(m_wLPT));

	::InitializeCriticalSection(&m_csLog);
	m_IniName = ReplaceExtension(sys.m_ModuleName, "ini");
}

TExtFSK::~TExtFSK()
{
	killTimer();
	if (m_hWnd != NULL && ::IsWindow(m_hWnd)) {
		::DestroyWindow(m_hWnd);
		m_hWnd = NULL;
	}
	ClosePort();
	DestroyGdiResources();
	::DeleteCriticalSection(&m_csLog);
}

void TExtFSK::DestroyGdiResources(void)
{
	if (m_hFontMain != NULL) {
		::DeleteObject(m_hFontMain);
		m_hFontMain = NULL;
	}
	if (m_hFontMemo != NULL) {
		::DeleteObject(m_hFontMemo);
		m_hFontMemo = NULL;
	}
	if (m_hBrComStat != NULL) {
		::DeleteObject(m_hBrComStat);
		m_hBrComStat = NULL;
	}
}

BOOL TExtFSK::Create(void)
{
	if (!RegisterWindowClass(sys.m_hInst)) {
		return FALSE;
	}

	INITCOMMONCONTROLSEX icc;
	icc.dwSize = sizeof(icc);
	icc.dwICC = ICC_WIN95_CLASSES;
	::InitCommonControlsEx(&icc);

	m_dwUiThreadId = ::GetCurrentThreadId();

	const DWORD dwExStyle = WS_EX_TOPMOST;
	const DWORD dwStyle = WS_OVERLAPPED | WS_CAPTION | WS_MINIMIZEBOX;

	RECT rc = { 0, 0, 242, 265 };
	::AdjustWindowRectEx(&rc, dwStyle, FALSE, dwExStyle);
	int winW = rc.right - rc.left;
	int winH = rc.bottom - rc.top;

	std::string cap = "EXTFSK ";
	cap += VERSION;

	HWND hWnd = ::CreateWindowExA(
		dwExStyle,
		s_ClassName,
		cap.c_str(),
		dwStyle,
		0, 0, winW, winH,
		NULL,
		NULL,
		sys.m_hInst,
		this
	);
	if (hWnd == NULL) {
		return FALSE;
	}

	m_DisEvent = 1;
	CreateControls();

	for (int i = 1; i <= 20; ++i) {
		char comName[16];
		snprintf(comName, sizeof(comName), "COM%d", i);
		::SendMessageA(m_hPortCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(comName));
	}

	ListLPT();
	::SendMessageA(m_hPortCombo, CB_SETCURSEL, 0, 0);

	m_Left = 0;
	m_Top = 0;
	m_WindowState.store(wsNormalVal, std::memory_order_relaxed);
	ReadIniFile();

	::SetWindowPos(m_hWnd, HWND_TOPMOST, m_Left, m_Top, 0, 0, SWP_NOSIZE | SWP_NOACTIVATE);

	OpenPort();
	UpdatePort();
	m_DisEvent = 0;

	SetPTT(0, FALSE);
	return TRUE;
}

void TExtFSK::CreateControls(void)
{
	m_hFontMain = ::CreateFontA(
		-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
		ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
		DEFAULT_QUALITY, DEFAULT_PITCH | FF_SWISS, "Arial"
	);
	m_hFontMemo = ::CreateFontA(
		-15, 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE,
		ANSI_CHARSET, OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS,
		DEFAULT_QUALITY, FIXED_PITCH | FF_MODERN, "Courier"
	);
	m_hBrComStat = ::CreateSolidBrush(m_clrComStat);

	auto setMainFont = [this](HWND hCtrl) {
		if (hCtrl && m_hFontMain) {
			::SendMessageA(hCtrl, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontMain), FALSE);
		}
	};

	m_hPortLabel = ::CreateWindowExA(0, "STATIC", "Port",
		WS_CHILD | WS_VISIBLE | SS_LEFT,
		8, 8, 27, 17, m_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PORT_LABEL)), sys.m_hInst, NULL);
	setMainFont(m_hPortLabel);

	m_hPortCombo = ::CreateWindowExA(0, "COMBOBOX", "",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | WS_VSCROLL | CBS_DROPDOWNLIST,
		40, 5, 91, 200, m_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PORT_COMBO)), sys.m_hInst, NULL);
	setMainFont(m_hPortCombo);

	m_hComStat = ::CreateWindowExA(0, "STATIC", "LComStat",
		WS_CHILD | WS_VISIBLE | SS_LEFT,
		132, 8, 76, 17, m_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_COM_STAT)), sys.m_hInst, NULL);
	setMainFont(m_hComStat);

	m_hBtnMin = ::CreateWindowExA(0, "BUTTON", "_",
		WS_CHILD | WS_VISIBLE | BS_PUSHBUTTON,
		212, 4, 25, 25, m_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_BTN_MIN)), sys.m_hInst, NULL);
	setMainFont(m_hBtnMin);

	m_hTooltip = ::CreateWindowExA(WS_EX_TOPMOST, TOOLTIPS_CLASSA, NULL,
		WS_POPUP | TTS_NOPREFIX | TTS_ALWAYSTIP,
		CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT, CW_USEDEFAULT,
		m_hWnd, NULL, sys.m_hInst, NULL);
	if (m_hTooltip && m_hBtnMin) {
		TOOLINFOA ti;
		ZeroMemory(&ti, sizeof(ti));
		ti.cbSize = sizeof(ti);
		ti.uFlags = TTF_IDISHWND | TTF_SUBCLASS;
		ti.hwnd = m_hWnd;
		ti.uId = reinterpret_cast<UINT_PTR>(m_hBtnMin);
		ti.lpszText = const_cast<LPSTR>("Minimize");
		::SendMessageA(m_hTooltip, TTM_ADDTOOLA, 0, reinterpret_cast<LPARAM>(&ti));
	}

	m_hGrpFSK = ::CreateWindowExA(0, "BUTTON", "FSK output",
		WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
		8, 32, 105, 76, m_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_GRP_FSK)), sys.m_hInst, NULL);
	setMainFont(m_hGrpFSK);

	const char* defaultPinNames[3] = { "TXD", "RTS", "DTR" };
	for (int i = 0; i < 3; ++i) {
		DWORD extra = (i == 0) ? (WS_GROUP | WS_TABSTOP) : 0;
		m_hRadioFSK[i] = ::CreateWindowExA(0, "BUTTON", defaultPinNames[i],
			WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | extra,
			16, 50 + i * 18, 88, 17, m_hWnd,
			reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_FSK_0 + i)), sys.m_hInst, NULL);
		setMainFont(m_hRadioFSK[i]);
	}

	m_hGrpPTT = ::CreateWindowExA(0, "BUTTON", "PTT output",
		WS_CHILD | WS_VISIBLE | BS_GROUPBOX,
		128, 32, 105, 76, m_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_GRP_PTT)), sys.m_hInst, NULL);
	setMainFont(m_hGrpPTT);

	for (int i = 0; i < 3; ++i) {
		DWORD extra = (i == 0) ? (WS_GROUP | WS_TABSTOP) : 0;
		m_hRadioPTT[i] = ::CreateWindowExA(0, "BUTTON", defaultPinNames[i],
			WS_CHILD | WS_VISIBLE | BS_AUTORADIOBUTTON | extra,
			136, 50 + i * 18, 88, 17, m_hWnd,
			reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_PTT_0 + i)), sys.m_hInst, NULL);
		setMainFont(m_hRadioPTT[i]);
	}

	SetRadioIndex(m_hRadioFSK, m_nFSKIndex);
	SetRadioIndex(m_hRadioPTT, m_nPTTIndex);

	m_hChkInvFSK = ::CreateWindowExA(0, "BUTTON", "Inv. FSK",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
		8, 115, 76, 17, m_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CHK_INVFSK)), sys.m_hInst, NULL);
	setMainFont(m_hChkInvFSK);

	m_hChkInvPTT = ::CreateWindowExA(0, "BUTTON", "Inv. PTT",
		WS_CHILD | WS_VISIBLE | WS_TABSTOP | BS_AUTOCHECKBOX,
		88, 114, 81, 17, m_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_CHK_INVPTT)), sys.m_hInst, NULL);
	setMainFont(m_hChkInvPTT);

	m_hLabelBaud = ::CreateWindowExA(0, "STATIC", "Baud",
		WS_CHILD | WS_VISIBLE | SS_LEFT,
		176, 114, 62, 17, m_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_LABEL_BAUD)), sys.m_hInst, NULL);
	setMainFont(m_hLabelBaud);

	m_hMemo = ::CreateWindowExA(WS_EX_CLIENTEDGE, "EDIT", "",
		WS_CHILD | WS_VISIBLE | WS_VSCROLL | ES_MULTILINE | ES_AUTOVSCROLL | ES_READONLY,
		0, 136, 242, 129, m_hWnd, reinterpret_cast<HMENU>(static_cast<INT_PTR>(IDC_MEMO)), sys.m_hInst, NULL);
	if (m_hMemo && m_hFontMemo) {
		::SendMessageA(m_hMemo, WM_SETFONT, reinterpret_cast<WPARAM>(m_hFontMemo), FALSE);
	}
}

void TExtFSK::Show(void)
{
	if (m_hWnd == NULL) {
		return;
	}
	int state = m_WindowState.load(std::memory_order_acquire);
	int cmdShow = SW_SHOWNORMAL;
	if (state == wsMinimizedVal) {
		cmdShow = SW_SHOWMINIMIZED;
	}
	else if (state == wsMaximizedVal) {
		cmdShow = SW_SHOWMAXIMIZED;
	}
	::ShowWindow(m_hWnd, cmdShow);
	::UpdateWindow(m_hWnd);
}

void TExtFSK::Close(void)
{
	if (m_hWnd != NULL && ::IsWindow(m_hWnd)) {
		OnFormClose();
		::DestroyWindow(m_hWnd);
		m_hWnd = NULL;
	}
}

LRESULT TExtFSK::HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam)
{
	switch (msg) {
		case WM_COMMAND: {
			WORD id = LOWORD(wParam);
			WORD code = HIWORD(wParam);
			if (id == IDC_PORT_COMBO && code == CBN_SELCHANGE) {
				OnPortNameChange();
				return 0;
			}
			else if (id == IDC_BTN_MIN && code == BN_CLICKED) {
				OnSBMinClick();
				return 0;
			}
			else if (id >= IDC_FSK_0 && id <= IDC_FSK_2 && code == BN_CLICKED) {
				OnRGFSKClick(id - IDC_FSK_0);
				return 0;
			}
			else if (id >= IDC_PTT_0 && id <= IDC_PTT_2 && code == BN_CLICKED) {
				OnRGPTTClick(id - IDC_PTT_0);
				return 0;
			}
			else if (id == IDC_CHK_INVFSK && code == BN_CLICKED) {
				OnCBInvFSKClick();
				return 0;
			}
			else if (id == IDC_CHK_INVPTT && code == BN_CLICKED) {
				OnCBInvPTTClick();
				return 0;
			}
			break;
		}

		case WM_CTLCOLORSTATIC: {
			HDC hdc = reinterpret_cast<HDC>(wParam);
			HWND hCtrl = reinterpret_cast<HWND>(lParam);
			if (hCtrl == m_hComStat) {
				::SetTextColor(hdc, RGB(0, 0, 0));
				::SetBkColor(hdc, m_clrComStat);
				return reinterpret_cast<LRESULT>(m_hBrComStat);
			}
			if (hCtrl == m_hLabelBaud) {
				::SetTextColor(hdc, m_clrBaud);
				::SetBkMode(hdc, TRANSPARENT);
				return reinterpret_cast<LRESULT>(::GetSysColorBrush(COLOR_BTNFACE));
			}
			if (hCtrl == m_hMemo) {
				::SetTextColor(hdc, ::GetSysColor(COLOR_WINDOWTEXT));
				::SetBkColor(hdc, ::GetSysColor(COLOR_WINDOW));
				return reinterpret_cast<LRESULT>(::GetSysColorBrush(COLOR_WINDOW));
			}
			break;
		}

		case WM_SIZE:
			if (wParam == SIZE_MINIMIZED) {
				m_WindowState.store(wsMinimizedVal, std::memory_order_release);
			}
			else if (wParam == SIZE_MAXIMIZED) {
				m_WindowState.store(wsMaximizedVal, std::memory_order_release);
			}
			else if (wParam == SIZE_RESTORED) {
				m_WindowState.store(wsNormalVal, std::memory_order_release);
			}
			break;

		case WM_APP_FLUSH_LOG:
			FlushPendingLog();
			return 0;

		case WM_CLOSE:
			OnFormClose();
			::DestroyWindow(m_hWnd);
			m_hWnd = NULL;
			return 0;

		case WM_NCDESTROY:
			m_hWnd = NULL;
			break;
	}

	return ::DefWindowProcA(m_hWnd, msg, wParam, lParam);
}

//---------------------------------------------------------------------------
int TExtFSK::GetComboSelectionText(std::string& out) const
{
	out.clear();
	if (m_hPortCombo == NULL) {
		return CB_ERR;
	}
	int idx = static_cast<int>(::SendMessageA(m_hPortCombo, CB_GETCURSEL, 0, 0));
	if (idx == CB_ERR) {
		return CB_ERR;
	}
	int len = static_cast<int>(::SendMessageA(m_hPortCombo, CB_GETLBTEXTLEN, idx, 0));
	if (len <= 0) {
		return idx;
	}
	out.resize(static_cast<size_t>(len) + 1);
	::SendMessageA(m_hPortCombo, CB_GETLBTEXT, idx, reinterpret_cast<LPARAM>(&out[0]));
	out.resize(static_cast<size_t>(len));
	return idx;
}

void TExtFSK::SetRadioIndex(HWND radios[3], int index)
{
	if (index < 0 || index > 2) {
		index = 0;
	}
	for (int i = 0; i < 3; ++i) {
		if (radios[i] != NULL) {
			::SendMessageA(radios[i], BM_SETCHECK, (i == index) ? BST_CHECKED : BST_UNCHECKED, 0);
		}
	}
}

void TExtFSK::SetComStatStyle(COLORREF clr, LPCSTR text)
{
	if (m_clrComStat != clr) {
		m_clrComStat = clr;
		if (m_hBrComStat != NULL) {
			::DeleteObject(m_hBrComStat);
		}
		m_hBrComStat = ::CreateSolidBrush(m_clrComStat);
	}
	if (m_hComStat != NULL && ::IsWindow(m_hComStat)) {
		::SetWindowTextA(m_hComStat, text);
		::InvalidateRect(m_hComStat, NULL, TRUE);
	}
}

void TExtFSK::SetBaudLabel(LPCSTR text, COLORREF clr)
{
	m_clrBaud = clr;
	if (m_hLabelBaud != NULL && ::IsWindow(m_hLabelBaud)) {
		::SetWindowTextA(m_hLabelBaud, text);
		::InvalidateRect(m_hLabelBaud, NULL, TRUE);
	}
}

void TExtFSK::FlushPendingLog(void)
{
	if (m_hMemo == NULL) {
		return;
	}

	std::string text;
	bool doClear = false;
	::EnterCriticalSection(&m_csLog);
	doClear = m_PendingClear;
	m_PendingClear = false;
	text.swap(m_PendingLog);
	::LeaveCriticalSection(&m_csLog);

	if (doClear) {
		::SetWindowTextA(m_hMemo, "");
	}
	if (text.empty()) {
		return;
	}

	int curLen = ::GetWindowTextLengthA(m_hMemo);
	if (curLen > 24000) {
		::SendMessageA(m_hMemo, EM_SETSEL, 0, 12000);
		::SendMessageA(m_hMemo, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(""));
		curLen = ::GetWindowTextLengthA(m_hMemo);
	}

	if (curLen > 0 && text.rfind("PTT ", 0) == 0) {
		text.insert(0, "\r\n");
	}
	else if (curLen > 0 && text.rfind("\r\n", 0) != 0 && text[0] != ' ') {
		text.insert(0, "\r\n");
	}

	::SendMessageA(m_hMemo, EM_SETSEL, curLen, curLen);
	::SendMessageA(m_hMemo, EM_REPLACESEL, FALSE, reinterpret_cast<LPARAM>(text.c_str()));
	::SendMessageA(m_hMemo, EM_SCROLLCARET, 0, 0);
}

void TExtFSK::AppendMemoText(LPCSTR text)
{
	if (text == NULL || *text == '\0') {
		return;
	}
	::EnterCriticalSection(&m_csLog);
	if (!m_PendingLog.empty()) {
		m_PendingLog += "\r\n";
	}
	m_PendingLog += text;
	::LeaveCriticalSection(&m_csLog);

	if (::GetCurrentThreadId() == m_dwUiThreadId) {
		FlushPendingLog();
	}
	else if (m_hWnd != NULL) {
		::PostMessageA(m_hWnd, WM_APP_FLUSH_LOG, 0, 0);
	}
}

//---------------------------------------------------------------------------
void TExtFSK::killTimer(void)
{
	if (m_uTimerID) {
		::timeKillEvent(m_uTimerID);
		m_uTimerID = 0;
		::timeEndPeriod(m_TimeCaps.wPeriodMin);
	}
	if (highTimer != NULL) {
		highTimer->StopAndWait();
		delete highTimer;
		highTimer = NULL;
	}
}

void TExtFSK::OnFormClose(void)
{
	killTimer();
	if (IsOpen()) {
		m_fsk.SetPort(m_nPTTIndex, m_bInvPTT);
	}
	ClosePort();
	WriteIniFile();
}

//---------------------------------------------------------------------------
void TExtFSK::ReadIniFile(void)
{
	const char* ini = m_IniName.c_str();
	char buf[128];

	if (!sys.m_WinNT || sys.m_pDLPort) {
		::GetPrivateProfileStringA("DirectAccess", "LPTADR", "0", buf, sizeof(buf), ini);
		m_wLPTA = htow(buf);
		if (m_wLPTA) {
			char bf[32];
			snprintf(bf, sizeof(bf), "LPT$%X", m_wLPTA);
			::SendMessageA(m_hPortCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(bf));
		}
	}

	m_Top = static_cast<int>(::GetPrivateProfileIntA("Window", "Top", m_Top, ini));
	m_Left = static_cast<int>(::GetPrivateProfileIntA("Window", "Left", m_Left, ini));
	int state = static_cast<int>(::GetPrivateProfileIntA("Window", "State", wsNormalVal, ini));
	m_WindowState.store(state, std::memory_order_relaxed);

	::GetPrivateProfileStringA("Settings", "Port", "COM1", buf, sizeof(buf), ini);
	int n = static_cast<int>(::SendMessageA(m_hPortCombo, CB_FINDSTRINGEXACT, static_cast<WPARAM>(-1), reinterpret_cast<LPARAM>(buf)));
	if (n == CB_ERR) {
		n = atoi(buf);
		if (n < 0) {
			n = 0;
		}
	}
	::SendMessageA(m_hPortCombo, CB_SETCURSEL, n, 0);

	m_nFSKIndex = static_cast<int>(::GetPrivateProfileIntA("Settings", "FSK", m_nFSKIndex, ini));
	if (m_nFSKIndex < 0 || m_nFSKIndex > 2) m_nFSKIndex = 0;
	m_nPTTIndex = static_cast<int>(::GetPrivateProfileIntA("Settings", "PTT", m_nPTTIndex, ini));
	if (m_nPTTIndex < 0 || m_nPTTIndex > 2) m_nPTTIndex = 2;

	m_bInvFSK = (::GetPrivateProfileIntA("Settings", "InvFSK", m_bInvFSK, ini) != 0) ? TRUE : FALSE;
	m_bInvPTT = (::GetPrivateProfileIntA("Settings", "InvPTT", m_bInvPTT, ini) != 0) ? TRUE : FALSE;

	SetRadioIndex(m_hRadioFSK, m_nFSKIndex);
	SetRadioIndex(m_hRadioPTT, m_nPTTIndex);
	::SendMessageA(m_hChkInvFSK, BM_SETCHECK, m_bInvFSK ? BST_CHECKED : BST_UNCHECKED, 0);
	::SendMessageA(m_hChkInvPTT, BM_SETCHECK, m_bInvPTT ? BST_CHECKED : BST_UNCHECKED, 0);
}

void TExtFSK::WriteIniFile(void)
{
	const char* ini = m_IniName.c_str();
	char buf[64];

	int top = m_Top;
	int left = m_Left;
	if (m_hWnd != NULL && ::IsWindow(m_hWnd)) {
		WINDOWPLACEMENT wp;
		wp.length = sizeof(wp);
		if (::GetWindowPlacement(m_hWnd, &wp)) {
			left = wp.rcNormalPosition.left;
			top = wp.rcNormalPosition.top;
		}
	}

	snprintf(buf, sizeof(buf), "%d", top);
	::WritePrivateProfileStringA("Window", "Top", buf, ini);
	snprintf(buf, sizeof(buf), "%d", left);
	::WritePrivateProfileStringA("Window", "Left", buf, ini);
	snprintf(buf, sizeof(buf), "%d", m_WindowState.load(std::memory_order_acquire));
	::WritePrivateProfileStringA("Window", "State", buf, ini);

	std::string port;
	GetComboSelectionText(port);
	::WritePrivateProfileStringA("Settings", "Port", port.c_str(), ini);

	snprintf(buf, sizeof(buf), "%d", m_nFSKIndex);
	::WritePrivateProfileStringA("Settings", "FSK", buf, ini);
	snprintf(buf, sizeof(buf), "%d", m_nPTTIndex);
	::WritePrivateProfileStringA("Settings", "PTT", buf, ini);
	snprintf(buf, sizeof(buf), "%d", m_bInvFSK ? 1 : 0);
	::WritePrivateProfileStringA("Settings", "InvFSK", buf, ini);
	snprintf(buf, sizeof(buf), "%d", m_bInvPTT ? 1 : 0);
	::WritePrivateProfileStringA("Settings", "InvPTT", buf, ini);

	if (!sys.m_WinNT || sys.m_pDLPort) {
		snprintf(buf, sizeof(buf), "%X", m_wLPTA);
		::WritePrivateProfileStringA("DirectAccess", "LPTADR", buf, ini);
	}
}

//---------------------------------------------------------------------------
void TExtFSK::ListLPT(void)
{
	ZeroMemory(&m_wLPT, sizeof(m_wLPT));

	char bf[64];
	int n = 0;
	const WORD _ta[] = { 0x378, 0x3bc, 0x278, 0 };
	for (const WORD* pw = _ta; *pw; pw++) {
		if ((_bInport(static_cast<WORD>((*pw) + 2)) & 0x14) == 0x04) {
			m_wLPT[n] = *pw;
			n++;
			snprintf(bf, sizeof(bf), "LPT%u", n);
			::SendMessageA(m_hPortCombo, CB_ADDSTRING, 0, reinterpret_cast<LPARAM>(bf));
		}
	}
}

void TExtFSK::UpdatePort(void)
{
	if (sys.m_WinNT && !sys.m_pDLPort) {
		return;
	}

	m_DisEvent++;
	const char* lptLabels[3] = { "D0-D3", "D4-D7", "STROBE" };
	const char* comLabels[3] = { "TXD", "RTS", "DTR" };
	const char** labels = m_wPortA ? lptLabels : comLabels;

	for (int i = 0; i < 3; ++i) {
		if (m_hRadioFSK[i]) ::SetWindowTextA(m_hRadioFSK[i], labels[i]);
		if (m_hRadioPTT[i]) ::SetWindowTextA(m_hRadioPTT[i], labels[i]);
	}
	m_DisEvent--;
}

void TExtFSK::UpdateComStat(void)
{
	char bf[128];
	if (m_wPortA) {
		snprintf(bf, sizeof(bf), "Addr:%X", m_wPortA);
		SetComStatStyle(RGB(255, 255, 0), bf);
	}
	else {
		BOOL ok = (m_hPort != INVALID_HANDLE_VALUE);
		snprintf(bf, sizeof(bf), "Status:%s", ok ? "OK" : "NG");
		SetComStatStyle(ok ? ::GetSysColor(COLOR_BTNFACE) : RGB(255, 0, 0), bf);
	}
}

void TExtFSK::OpenPort(void)
{
	ClosePort();
	OpenPort_();
	UpdateComStat();
	m_fsk.SetInvFSK(m_bInvFSK);
	m_fsk.SetInvPTT(m_bInvPTT);
	m_fsk.SetHandle(m_hPort, m_nFSKIndex, m_nPTTIndex);
}

BOOL TExtFSK::OpenPort_(void)
{
	std::string pname;
	if (GetComboSelectionText(pname) == CB_ERR || pname.empty()) {
		return FALSE;
	}

	m_wPortA = 0;
	m_fsk.SetLPT(m_wPortA);

	if (_strnicmp(pname.c_str(), "LPT", 3) == 0) {
		WORD n = htow(pname.c_str() + 3);
		if ((n >= 1) && (n <= 3)) {
			n--;
			m_wPortA = m_wLPT[n];
		}
		else {
			m_wPortA = m_wLPTA;
		}
		if (m_wPortA) {
			m_fsk.SetLPT(m_wPortA);
			m_hPort = reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(0));
			return TRUE;
		}
	}

	if (pname.compare(0, 3, "COM") == 0) {
		pname = "\\\\.\\" + pname;
	}

	m_hPort = ::CreateFileA(
		pname.c_str(),
		GENERIC_READ | GENERIC_WRITE,
		0, NULL,
		OPEN_EXISTING,
		FILE_ATTRIBUTE_NORMAL,
		NULL
	);
	if (m_hPort == INVALID_HANDLE_VALUE) {
		return FALSE;
	}

	if (::SetupComm(m_hPort, 256, 2) == FALSE) {
		::CloseHandle(m_hPort);
		m_hPort = INVALID_HANDLE_VALUE;
		return FALSE;
	}
	::PurgeComm(m_hPort, PURGE_TXABORT | PURGE_RXABORT | PURGE_TXCLEAR | PURGE_RXCLEAR);

	COMMTIMEOUTS TimeOut;
	TimeOut.ReadIntervalTimeout = 0xffffffff;
	TimeOut.ReadTotalTimeoutMultiplier = 0;
	TimeOut.ReadTotalTimeoutConstant = 0;
	TimeOut.WriteTotalTimeoutMultiplier = 0;
	TimeOut.WriteTotalTimeoutConstant = 20000;
	if (!::SetCommTimeouts(m_hPort, &TimeOut)) {
		::CloseHandle(m_hPort);
		m_hPort = INVALID_HANDLE_VALUE;
		return FALSE;
	}

	::GetCommState(m_hPort, &m_dcb);
	m_dcb.BaudRate = 9600;
	m_dcb.fBinary = TRUE;
	m_dcb.ByteSize = 8;
	m_dcb.Parity = NOPARITY;
	m_dcb.StopBits = ONESTOPBIT;
	m_dcb.XonChar = 0x11;
	m_dcb.XoffChar = 0x13;
	m_dcb.fParity = 0;
	m_dcb.fOutxCtsFlow = FALSE;
	m_dcb.fInX = m_dcb.fOutX = FALSE;
	m_dcb.fOutxDsrFlow = FALSE;
	m_dcb.EvtChar = 0x0d;
	m_dcb.fRtsControl = RTS_CONTROL_DISABLE;
	m_dcb.fDtrControl = DTR_CONTROL_DISABLE;
	m_dcb.fTXContinueOnXoff = FALSE;
	m_dcb.XonLim = static_cast<WORD>(256 / 4);
	m_dcb.XoffLim = static_cast<WORD>(256 * 3 / 4);
	m_dcb.DCBlength = sizeof(DCB);

	if (!::SetCommState(m_hPort, &m_dcb)) {
		::CloseHandle(m_hPort);
		m_hPort = INVALID_HANDLE_VALUE;
		return FALSE;
	}

	if (!::SetCommMask(m_hPort, EV_RXFLAG)) {
		::CloseHandle(m_hPort);
		m_hPort = INVALID_HANDLE_VALUE;
		return FALSE;
	}
	return TRUE;
}

void TExtFSK::ClosePort(void)
{
	if (m_wPortA) {
		m_fsk.Disable();
		m_wPortA = 0;
		m_hPort = INVALID_HANDLE_VALUE;
	}
	if (IsOpen()) {
		m_fsk.Disable();
		::CloseHandle(m_hPort);
		m_hPort = INVALID_HANDLE_VALUE;
	}
	UpdateComStat();
}

//---------------------------------------------------------------------------
//	para:	Upper16bits	Speed(eg. 45)
//			Lower16bits	b1-b0	Stop (0-1, 1-1.5, 2-2)
//						b5-b2	Length
void TExtFSK::SetPara(LONG para)
{
	m_fsk.SetPara(para);
	int baud = para >> 16;
	if (baud <= 0) {
		baud = 45;
	}

	char ss[32];
	snprintf(ss, sizeof(ss), "%d baud", baud);

	killTimer();

	LARGE_INTEGER tFreq;
	if (!::QueryPerformanceFrequency(&tFreq)) {
		dblRate.store(0.011, std::memory_order_release);
		SetBaudLabel("45 Baud", RGB(0, 0, 0));

		if (::timeGetDevCaps(&m_TimeCaps, sizeof(m_TimeCaps)) == TIMERR_NOERROR) {
			char bf[64];
			snprintf(bf, sizeof(bf), "TimeCapsMin = %ums", m_TimeCaps.wPeriodMin);
			AppendMemoText(bf);
			::timeBeginPeriod(m_TimeCaps.wPeriodMin);
			m_uTimerID = ::timeSetEvent(11, 0, TimeProc, reinterpret_cast<DWORD_PTR>(this), TIME_PERIODIC);
		}
		if (!m_uTimerID) {
			AppendMemoText("The multimedia timer is not supported.");
		}
		AppendMemoText("LOW TIMER");
	}
	else {
		double rate = (baud == 45)
			? (0.022 / 2.0)
			: (1.0 / static_cast<double>(baud) / 2.0);
		dblRate.store(rate, std::memory_order_release);
		SetBaudLabel(ss, RGB(128, 0, 128));
		highTimer = new THighTimer(this, false);
	}
}

void TExtFSK::SetPTT(int sw, int msg)
{
	m_ptt.store(sw, std::memory_order_release);
	m_fsk.SetPTT(sw);

	if (msg) {
		::EnterCriticalSection(&m_csLog);
		m_X = 0;
		if (m_WindowState.load(std::memory_order_acquire) != wsMinimizedVal) {
			if (!m_PendingLog.empty()) {
				m_PendingLog += "\r\n";
			}
			m_PendingLog += (sw ? "PTT ON" : "PTT OFF");
		}
		::LeaveCriticalSection(&m_csLog);

		if (m_WindowState.load(std::memory_order_acquire) != wsMinimizedVal) {
			if (::GetCurrentThreadId() == m_dwUiThreadId) {
				FlushPendingLog();
			}
			else if (m_hWnd != NULL) {
				::PostMessageA(m_hWnd, WM_APP_FLUSH_LOG, 0, 0);
			}
		}
	}
	else {
		::EnterCriticalSection(&m_csLog);
		m_X = 0;
		::LeaveCriticalSection(&m_csLog);
	}
}

void TExtFSK::PutChar(BYTE c)
{
	if (!m_ptt.load(std::memory_order_acquire)) {
		return;
	}

	m_fsk.PutByte(c);
	if (m_WindowState.load(std::memory_order_acquire) == wsMinimizedVal) {
		return;
	}

	::EnterCriticalSection(&m_csLog);
	if (m_ptt.load(std::memory_order_acquire)) {
		char bf[16];
		if (m_X) {
			snprintf(bf, sizeof(bf), " %02X", c);
		}
		else {
			snprintf(bf, sizeof(bf), "\r\n%02X", c);
		}
		m_PendingLog += bf;
		m_X++;
		if (m_X >= 8) {
			m_X = 0;
		}
	}
	::LeaveCriticalSection(&m_csLog);

	if (::GetCurrentThreadId() == m_dwUiThreadId) {
		FlushPendingLog();
	}
	else if (m_hWnd != NULL) {
		::PostMessageA(m_hWnd, WM_APP_FLUSH_LOG, 0, 0);
	}

#if MeasureAccuracy
	LONGLONG freq = m_fsk.GetPFreq();
	if (freq > 0) {
		int d = static_cast<int>(m_fsk.GetPDiff() * 100000 / freq);
		if (d && m_hWnd != NULL) {
			char cap[32];
			snprintf(cap, sizeof(cap), "%u.%02ums", d / 100, d % 100);
			::SetWindowTextA(m_hWnd, cap);
		}
	}
#endif
}

//---------------------------------------------------------------------------
void TExtFSK::OnPortNameChange(void)
{
	if (m_DisEvent) {
		return;
	}
	OpenPort();
	UpdatePort();
}

void TExtFSK::OnSBMinClick(void)
{
	if (m_DisEvent) {
		return;
	}

	::ShowWindow(m_hWnd, SW_MINIMIZE);
	m_WindowState.store(wsMinimizedVal, std::memory_order_release);

	::EnterCriticalSection(&m_csLog);
	m_PendingLog.clear();
	m_PendingClear = true;
	m_X = 0;
	::LeaveCriticalSection(&m_csLog);

	if (m_hMemo != NULL) {
		::SetWindowTextA(m_hMemo, "");
	}
}

void TExtFSK::OnRGFSKClick(int index)
{
	if (m_DisEvent) {
		return;
	}
	m_nFSKIndex = index;
	if (m_nFSKIndex == m_nPTTIndex) {
		m_DisEvent++;
		m_nPTTIndex = (m_nFSKIndex != ptRTS) ? ptRTS : ptDTR;
		SetRadioIndex(m_hRadioPTT, m_nPTTIndex);
		m_DisEvent--;
	}
	m_fsk.SetHandle(m_hPort, m_nFSKIndex, m_nPTTIndex);
}

void TExtFSK::OnRGPTTClick(int index)
{
	if (m_DisEvent) {
		return;
	}
	m_nPTTIndex = index;
	if (m_nFSKIndex == m_nPTTIndex) {
		m_DisEvent++;
		m_nFSKIndex = (m_nPTTIndex != ptTXD) ? ptTXD : ptRTS;
		SetRadioIndex(m_hRadioFSK, m_nFSKIndex);
		m_DisEvent--;
	}
	m_fsk.SetHandle(m_hPort, m_nFSKIndex, m_nPTTIndex);
}

void TExtFSK::OnCBInvFSKClick(void)
{
	if (m_DisEvent) {
		return;
	}
	m_bInvFSK = (::SendMessageA(m_hChkInvFSK, BM_GETCHECK, 0, 0) == BST_CHECKED) ? TRUE : FALSE;
	m_fsk.SetInvFSK(m_bInvFSK);
}

void TExtFSK::OnCBInvPTTClick(void)
{
	if (m_DisEvent) {
		return;
	}
	m_bInvPTT = (::SendMessageA(m_hChkInvPTT, BM_GETCHECK, 0, 0) == BST_CHECKED) ? TRUE : FALSE;
	m_fsk.SetInvPTT(m_bInvPTT);
}
