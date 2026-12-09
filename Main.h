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
//-----------------------------------------------------------------------------------------------------------------------------------------------

#ifndef MainH
#define MainH

#ifndef NOMINMAX
#define NOMINMAX
#endif

#include <windows.h>
#include <commctrl.h>
#include <mmsystem.h>
#include <intrin.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <string>
#include <atomic>
#include <assert.h>

#include "THighTimer.h"
#include "resource.h"

//---------------------------------------------------------------------------
#define VERSION "64vc"

#ifdef _DEBUG
#define ASSERT(c) assert(c)
#else
#define ASSERT(c) ((void)0)
#endif

#define MeasureAccuracy 0

//---------------------------------------------------------------------------
enum {
	ptTXD = 0,
	ptRTS = 1,
	ptDTR = 2,
};

enum {
	ptDL     = 0,
	ptDH     = 1,
	ptSTROBE = 2,
};

// Matches VCL TWindowState ordinal values for INI compatibility
enum {
	wsNormalVal    = 0,
	wsMinimizedVal = 1,
	wsMaximizedVal = 2,
};

void SetDirName(LPSTR t, LPCSTR pName);

//---------------------------------------------------------------------------
typedef short (__stdcall *dlReadPort)(short portaddr);
typedef void  (__stdcall *dlWritePort)(short portaddr, short datum);

class CDLPort {
private:
	HMODULE     m_hDLib;
	std::string m_Path;
	dlReadPort  ReadPort;
	dlWritePort WritePort;

	BOOL IsFile(LPCSTR pName);

public:
	explicit CDLPort(LPCSTR pPath);
	~CDLPort();

	CDLPort(const CDLPort&) = delete;
	CDLPort& operator=(const CDLPort&) = delete;

	BOOL IsOpen(void) const { return (m_hDLib != NULL); }
	BYTE bInport(WORD port);
	void bOutport(WORD port, BYTE c);
};

typedef struct {
	HINSTANCE m_hInst;
	DWORD     m_dwVersion;
	int       m_WinNT;
	char      m_BgnDir[MAX_PATH];
	char      m_ModuleName[MAX_PATH];
	CDLPort*  m_pDLPort;
} SYS;

extern SYS sys;

void InitDLPort(void);
void CleanupDLPort(void);

//---------------------------------------------------------------------------
class CFSK {
private:
	CRITICAL_SECTION m_cs;
	HANDLE           m_hPort;

	WORD             m_wPortA;
	BYTE             m_bPortD;

	int              m_BLen;

	int              m_nFSK;
	int              m_nPTT;

	int              m_Sequence;
	int              m_Count;
	int              m_BCount;
	int              m_NowD;
	std::atomic<int> m_StgD;

	int              m_Idle;

	std::atomic<int> m_invFSK;
	int              m_oFSK;
	int              m_aFSK;

	std::atomic<int> m_invPTT;
	std::atomic<int> m_oPTT;
	int              m_aPTT;

	int              m_ErrorAccess;

#if MeasureAccuracy
	LARGE_INTEGER    m_liFreq;
	LARGE_INTEGER    m_liPCur, m_liPOld;
	LONGLONG         m_dlDiff;
#endif

private:
	inline int IsOpen(void) const { return m_hPort != INVALID_HANDLE_VALUE; }
	void SetPortLocked(int port, int sw);

public:
	std::atomic<int> m_Baud;

	CFSK(void);
	~CFSK();

	CFSK(const CFSK&) = delete;
	CFSK& operator=(const CFSK&) = delete;

	void Init(void);
	void Timer(void);
	void SetPara(LONG para);
	void Disable(void);
	void SetHandle(HANDLE hPort, int nFSK, int nPTT);
	inline void PutByte(BYTE c) { m_StgD.store(static_cast<int>(c), std::memory_order_release); }
	void SetPort(int port, int sw);
	void SetPTT(int sw);
	inline int IsBusy(void) const {
		return (m_StgD.load(std::memory_order_acquire) != -1) ? TRUE : FALSE;
	}
	inline void SetInvFSK(int inv) {
		m_invFSK.store(inv, std::memory_order_release);
		m_aFSK = -1;
	}
	inline void SetInvPTT(int inv) {
		m_invPTT.store(inv, std::memory_order_release);
		m_aPTT = -1;
	}
	inline void SetDelay(int n) { m_Count = n; }
	inline void SetLPT(WORD adr) { m_wPortA = adr; }
#if MeasureAccuracy
	inline LONGLONG GetPDiff(void) const { return m_dlDiff; }
	inline LONGLONG GetPFreq(void) const { return m_liFreq.QuadPart; }
#endif
};

//---------------------------------------------------------------------------
class TExtFSK
{
private:
	static const UINT WM_APP_FLUSH_LOG = WM_APP + 1;

	HWND             m_hWnd;
	HWND             m_hPortLabel;
	HWND             m_hPortCombo;
	HWND             m_hComStat;
	HWND             m_hBtnMin;
	HWND             m_hGrpFSK;
	HWND             m_hRadioFSK[3];
	HWND             m_hGrpPTT;
	HWND             m_hRadioPTT[3];
	HWND             m_hChkInvFSK;
	HWND             m_hChkInvPTT;
	HWND             m_hLabelBaud;
	HWND             m_hMemo;
	HWND             m_hTooltip;

	HFONT            m_hFontMain;
	HFONT            m_hFontMemo;
	HBRUSH           m_hBrComStat;
	COLORREF         m_clrComStat;
	COLORREF         m_clrBaud;

	DWORD            m_dwUiThreadId;
	CRITICAL_SECTION m_csLog;
	std::string      m_PendingLog;
	bool             m_PendingClear;

	int              m_Left;
	int              m_Top;
	std::atomic<int> m_WindowState;
	int              m_DisEvent;
	std::atomic<int> m_ptt;
	int              m_X;
	std::string      m_IniName;

	int              m_nFSKIndex;
	int              m_nPTTIndex;
	BOOL             m_bInvFSK;
	BOOL             m_bInvPTT;

	TIMECAPS         m_TimeCaps;
	HANDLE           m_hPort;
	DCB              m_dcb;
	CFSK             m_fsk;
	UINT             m_uTimerID;

	WORD             m_wPortA;
	WORD             m_wLPTA;
	WORD             m_wLPT[3];

	THighTimer*      highTimer;

private:
	static LRESULT CALLBACK WndProc(HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
	LRESULT HandleMessage(UINT msg, WPARAM wParam, LPARAM lParam);

	void CreateControls(void);
	void DestroyGdiResources(void);

	void ReadIniFile(void);
	void WriteIniFile(void);

	inline int IsOpen(void) const { return m_hPort != INVALID_HANDLE_VALUE; }
	void UpdateComStat(void);
	void UpdatePort(void);
	void OpenPort(void);
	BOOL OpenPort_(void);
	void ClosePort(void);
	void ListLPT(void);
	void killTimer(void);

	int  GetComboSelectionText(std::string& out) const;
	void SetRadioIndex(HWND radios[3], int index);
	void SetComStatStyle(COLORREF clr, LPCSTR text);
	void SetBaudLabel(LPCSTR text, COLORREF clr);
	void AppendMemoText(LPCSTR text);
	void FlushPendingLog(void);

	void OnPortNameChange(void);
	void OnSBMinClick(void);
	void OnRGFSKClick(int index);
	void OnRGPTTClick(int index);
	void OnCBInvFSKClick(void);
	void OnCBInvPTTClick(void);
	void OnFormClose(void);

public:
	static const char* const s_ClassName;
	static BOOL RegisterWindowClass(HINSTANCE hInst);
	static void UnregisterWindowClass(HINSTANCE hInst);

	std::atomic<double> dblRate;

	TExtFSK(void);
	~TExtFSK();

	TExtFSK(const TExtFSK&) = delete;
	TExtFSK& operator=(const TExtFSK&) = delete;

	BOOL Create(void);
	void Show(void);
	void Close(void);

	void SetPara(LONG para);
	void SetPTT(int sw, int msg);
	void PutChar(BYTE c);
	inline int IsBusy(void) const { return m_fsk.IsBusy(); }

	friend void CALLBACK TimeProc(UINT uID, UINT uMsg, DWORD_PTR dwUser, DWORD_PTR dw1, DWORD_PTR dw2);
	void TimeProc2(void);
};

#endif // MainH
