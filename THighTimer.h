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

#ifndef THighTimerH
#define THighTimerH

#include <windows.h>
#include <atomic>

class TExtFSK;

class THighTimer
{
private:
	TExtFSK*          m_pOwner;
	HANDLE            m_hThread;
	std::atomic<bool> m_bTerminated;

	static unsigned __stdcall ThreadProc(void* pParam);
	void Execute(void);

public:
	explicit THighTimer(TExtFSK* pOwner, bool createSuspended = false);
	~THighTimer();

	THighTimer(const THighTimer&) = delete;
	THighTimer& operator=(const THighTimer&) = delete;

	void Resume(void);
	void Terminate(void);
	void StopAndWait(void);
	bool IsRunning(void) const { return m_hThread != NULL; }
};

#endif // THighTimerH
