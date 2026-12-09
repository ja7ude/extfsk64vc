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

#include "THighTimer.h"
#include "Main.h"
#include <process.h>

THighTimer::THighTimer(TExtFSK* pOwner, bool createSuspended)
	: m_pOwner(pOwner)
	, m_hThread(NULL)
	, m_bTerminated(false)
{
	unsigned flags = createSuspended ? CREATE_SUSPENDED : 0;
	uintptr_t handle = _beginthreadex(NULL, 0, ThreadProc, this, flags, NULL);
	if (handle != 0) {
		m_hThread = reinterpret_cast<HANDLE>(handle);
		::SetThreadPriority(m_hThread, THREAD_PRIORITY_NORMAL);
	}
}

THighTimer::~THighTimer()
{
	StopAndWait();
}

unsigned __stdcall THighTimer::ThreadProc(void* pParam)
{
	THighTimer* self = static_cast<THighTimer*>(pParam);
	if (self != NULL) {
		self->Execute();
	}
	return 0;
}

void THighTimer::Resume(void)
{
	if (m_hThread != NULL) {
		::ResumeThread(m_hThread);
	}
}

void THighTimer::Terminate(void)
{
	m_bTerminated.store(true, std::memory_order_release);
}

void THighTimer::StopAndWait(void)
{
	if (m_hThread != NULL) {
		Terminate();
		::ResumeThread(m_hThread); // In case it was created suspended
		::WaitForSingleObject(m_hThread, INFINITE);
		::CloseHandle(m_hThread);
		m_hThread = NULL;
	}
}

void THighTimer::Execute(void)
{
	LARGE_INTEGER tFreq;
	LARGE_INTEGER tCounter;
	LARGE_INTEGER tCounterLast;

	if (!::QueryPerformanceFrequency(&tFreq)) {
		return;
	}
	::QueryPerformanceCounter(&tCounterLast);

	while (!m_bTerminated.load(std::memory_order_acquire)) {
		::QueryPerformanceCounter(&tCounter);
		double tInterval = static_cast<double>(tFreq.QuadPart) * m_pOwner->dblRate.load(std::memory_order_relaxed);
		if (static_cast<double>(tCounter.QuadPart - tCounterLast.QuadPart) > tInterval) {
			m_pOwner->TimeProc2();
			tCounterLast.QuadPart = tCounter.QuadPart;
		}
		YieldProcessor();
	}
}
