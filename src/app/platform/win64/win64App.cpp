#include "../../appIncludes.h"

#if defined(OS_WINDOWS) && defined(HW_64BITS)
#if defined(FW_SDL3)

#include <SDL3/SDL_main.h>

// Starts the app: creates all systems and gives AppState to SDL through ppAppState. SDL calls it one time.
// Order: SDL video, app heap, job system heap, job system, window heap, window, renderer
// The job system locks this thread to the first available core.
// If a step fails, it returns SDL_APP_FAILURE. SDL then calls SDL_AppQuit, which releases all resources.
SDL_AppResult SDL_AppInit(void** ppAppState, int, char**)
{
	AppState* pState = GetAppState();
	*ppAppState = pState;

	if (!SDL_Init(SDL_INIT_VIDEO))
	{
		DebugLogError(
			"{}: SDL_Init failed: {}",
			__FUNCTION__,
			SDL_GetError()
		);

		return SDL_APP_FAILURE;
	}

	// App heap creation
	CpuHeap& appHeap = pState->m_appHeap;

	CpuHeapCreationDesc cpuHeapDesc
	{
		defaultAppHeapCapacityInBytes,
		0,
		AllocatorType::FREE_LIST,
		pDefaultAppHeapName
	};

	if (!appHeap.AllocateHeap(cpuHeapDesc))
		return SDL_APP_FAILURE;

	// Job system heap creation
	CpuHeapCreationDesc jobSystemHeapDesc
	{
		defaultJobSystemHeapCapacityInBytes,
		0,
		AllocatorType::MONOTONIC,
		pDefaultJobSystemHeapName
	};

	pState->m_pJobSystemHeap = appHeap.CreateSubheap(jobSystemHeapDesc);
	if (!pState->m_pJobSystemHeap)
		return SDL_APP_FAILURE;

	// Job system creation
	CpuHeapAllocator* pJobSystemAllocator = pState->m_pJobSystemHeap->GetAllocator();
	pState->m_pJobSystem = pJobSystemAllocator->NewObject<JobSystem>(pJobSystemAllocator);
	if (!pState->m_pJobSystem)
		return SDL_APP_FAILURE;

	const b8 isJobSystemInitialized = pState->m_pJobSystem->Initialize(JobSystemCreationDesc{});
	if (!isJobSystemInitialized)
		return SDL_APP_FAILURE;

	// Window heap creation
	CpuHeapCreationDesc windowHeapDesc
	{
		defaultWindowHeapCapacityInBytes,
		0,
		AllocatorType::FREE_LIST,
		pDefaultWindowHeapName
	};

	pState->m_pWindowHeap = appHeap.CreateSubheap(windowHeapDesc);
	if (!pState->m_pWindowHeap)
		return SDL_APP_FAILURE;

	// App Window creation
	CpuHeapAllocator* pWindowAllocator = pState->m_pWindowHeap->GetAllocator();
	Window*& pAppWindow = pState->m_pWindow;
	WindowCreationDesc windowDesc
	{
		defaultWindowWidth, defaultWindowHeight,
		pDefaultWindowTitle,
		defaultWindowFlags
	};

	pAppWindow = pWindowAllocator->NewObject<Window>(pWindowAllocator);
	if (!pAppWindow)
		return SDL_APP_FAILURE;

	const b8 isWindowCreated = pAppWindow->CreateAppWindow(windowDesc);
	if (!isWindowCreated)
		return SDL_APP_FAILURE;

	// Renderer creation
	SDL_Window* pSdlWindow = static_cast<SDL_Window*>(pAppWindow->GetNativeWindowHandle());
	pState->m_pRenderer = SDL_CreateRenderer(pSdlWindow, nullptr);
	if (!pState->m_pRenderer)
	{
		DebugLogError(
			"{}: SDL_CreateRenderer failed: {}",
			__FUNCTION__,
			SDL_GetError()
		);

		return SDL_APP_FAILURE;
	}

	DebugLog(
		"{}: App initialization is successful",
		__FUNCTION__
	);

	return SDL_APP_CONTINUE;
}

// Handles one SDL event. It stops the app on SDL_EVENT_QUIT. SDL calls it for each event.
SDL_AppResult SDL_AppEvent(void* pAppState, SDL_Event* pEvent)
{
	if (pEvent->type == SDL_EVENT_QUIT)
		return SDL_APP_SUCCESS;

	return SDL_APP_CONTINUE;
}

// Draws one frame: clears and presents it with the temporary renderer. SDL calls it one time for each frame.
SDL_AppResult SDL_AppIterate(void* pAppState)
{
	AppState* pState = static_cast<AppState*>(pAppState);

	auto* pRenderer = pState->m_pRenderer;

	SDL_SetRenderDrawColor(pRenderer, 30, 30, 30, 255);
	SDL_RenderClear(pRenderer);
	SDL_RenderPresent(pRenderer);

	return SDL_APP_CONTINUE;
}

// Stops the app and releases all its resources. SDL calls it one time, also after SDL_AppInit fails.
// Order: renderer, window, window heap, job system, job system heap, app heap. This is the reverse of SDL_AppInit.
// The app heap is last, because it cannot release its memory while a subheap is live.
// Each step checks for nullptr, because SDL_AppInit can stop before it completes all steps.
void SDL_AppQuit(void* pAppState, SDL_AppResult)
{
	DebugLog(
		"{}: Quitting app",
		__FUNCTION__
	);

	AppState* pState = static_cast<AppState*>(pAppState);
	if (pState)
	{
		// Renderer before window
		if (pState->m_pRenderer)
		{
			SDL_DestroyRenderer(pState->m_pRenderer);
			pState->m_pRenderer = nullptr;
		}

		// Window before its heap
		if (pState->m_pWindow)
		{
			pState->m_pWindowHeap->GetAllocator()->DeleteObject(pState->m_pWindow);
		}

		if (pState->m_pWindowHeap)
		{
			pState->m_appHeap.DeleteSubheap(pState->m_pWindowHeap);
		}

		// Job system before its heap
		if (pState->m_pJobSystem)
		{
			pState->m_pJobSystemHeap->GetAllocator()->DeleteObject(pState->m_pJobSystem);
		}

		if (pState->m_pJobSystemHeap)
		{
			pState->m_appHeap.DeleteSubheap(pState->m_pJobSystemHeap);
		}

		// Root memory last
		pState->m_appHeap.Release();
	}

	SDL_Quit();
}
#endif	// FW_SDL3
#endif	// OS_WINDOWS && HW_64BITS
