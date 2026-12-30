#pragma once

// State of the full application
// m_appHeap: owned. Its memory is divided into one subheap for each system.
// m_pJobSystemHeap, m_pWindowHeap: subheaps of m_appHeap. Free them with DeleteSubheap() of m_appHeap.
// m_pJobSystem: owned, allocated from m_pJobSystemHeap
// m_pWindow: owned, allocated from m_pWindowHeap
// All pointers: nullptr until SDL_AppInit creates the object
struct AppState
{
	// App memory
	CpuHeap m_appHeap;
	CpuHeap* m_pJobSystemHeap = nullptr;
	CpuHeap* m_pWindowHeap = nullptr;

	// App objects
	Window* m_pWindow = nullptr;

	// App main systems
	JobSystem* m_pJobSystem = nullptr;
#if defined(FW_SDL3)
	// TODO : Make own Graphic System
	SDL_Renderer* m_pRenderer = nullptr;
#endif	// FW_SDL3
};
