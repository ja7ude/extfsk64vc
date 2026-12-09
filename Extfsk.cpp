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

#include "Main.h"

//---------------------------------------------------------------------------
TExtFSK* pMain = NULL;

//---------------------------------------------------------------------------
BOOL APIENTRY DllMain(HMODULE hModule, DWORD ul_reason_for_call, LPVOID lpReserved)
{
	(void)lpReserved;

	switch (ul_reason_for_call) {
		case DLL_PROCESS_ATTACH:
			pMain = NULL;
			memset(&sys, 0, sizeof(sys));
			sys.m_hInst = static_cast<HINSTANCE>(hModule);
			::GetModuleFileNameA(hModule, sys.m_ModuleName, MAX_PATH);
			SetDirName(sys.m_BgnDir, sys.m_ModuleName);
#pragma warning(push)
#pragma warning(disable: 4996)
			sys.m_dwVersion = ::GetVersion();
#pragma warning(pop)
			sys.m_WinNT = (sys.m_dwVersion < 0x80000000) ? TRUE : FALSE;
			sys.m_pDLPort = NULL;
			break;

		case DLL_PROCESS_DETACH:
			if (pMain != NULL) {
				pMain->Close();
				delete pMain;
				pMain = NULL;
			}
			if (sys.m_hInst != NULL) {
				TExtFSK::UnregisterWindowClass(sys.m_hInst);
			}
			break;
	}
	return TRUE;
}

//---------------------------------------------------------------------------
extern "C" LONG __stdcall extfskOpen(LONG para)
{
	if (pMain != NULL) {
		pMain->Close();
		delete pMain;
		pMain = NULL;
	}

	InitDLPort();

	pMain = new TExtFSK();
	ASSERT(pMain);
	if (pMain != NULL && pMain->Create()) {
		pMain->SetPara(para);
		pMain->Show();
		return TRUE;
	}

	if (pMain != NULL) {
		delete pMain;
		pMain = NULL;
	}
	CleanupDLPort();
	return FALSE;
}

//---------------------------------------------------------------------------
extern "C" void __stdcall extfskClose(void)
{
	if (pMain != NULL) {
		pMain->Close();
		delete pMain;
		pMain = NULL;
	}
	CleanupDLPort();
}

//---------------------------------------------------------------------------
extern "C" LONG __stdcall extfskIsTxBusy(void)
{
	if (pMain == NULL) {
		return FALSE;
	}
	return pMain->IsBusy();
}

//---------------------------------------------------------------------------
extern "C" void __stdcall extfskPutChar(BYTE c)
{
	if (pMain == NULL) {
		return;
	}
	pMain->PutChar(c);
}

//---------------------------------------------------------------------------
extern "C" void __stdcall extfskSetPTT(LONG tx)
{
	if (pMain == NULL) {
		return;
	}
	pMain->SetPTT(tx & 1, TRUE);
}
