add_executable(${PROJECT_NAME}
	app/app.cpp
	app/platform/win64/win64App.cpp
	window/window.cpp
	window/platform/win64/win64WindowImpl.cpp
	logging/logging.cpp
	memory/cpuHeap/cpuHeap.cpp
	memory/cpuHeap/platform/win64/win64CpuHeapImpl.cpp
	memory/allocator/cpuHeapAllocator.cpp
	memory/allocator/cpuHeapBumpAllocator.cpp
	memory/allocator/cpuHeapFreeListAllocator.cpp
	memory/allocator/memoryResource/noGrowthMemoryResource.cpp
	memory/allocator/memoryResource/freeListMemoryResource.cpp
	memory/allocator/memoryResource/lockedMemoryResource.cpp
	sync/adaptiveLock.cpp
	jobSystem/jobSystem.cpp
	jobSystem/jobSystemThreadLocal.cpp
	jobSystem/platform/win64/win64JobSystemThreadLocalImpl.cpp
	jobSystem/platform/linux64/linux64JobSystemThreadLocalImpl.cpp
	jobSystem/jobCounter.cpp
	jobSystem/jobMutex.cpp
	jobSystem/fiber/fiber.cpp
	jobSystem/fiber/platform/win64/win64FiberImpl.cpp
	jobSystem/workerThread/workerThread.cpp
	jobSystem/workerThread/platform/win64/win64WorkerThreadImpl.cpp
)

target_sources(${PROJECT_NAME} PRIVATE
	${CMAKE_SOURCE_DIR}/CMakeLists.txt
	${CMAKE_SOURCE_DIR}/CMakePresets.json
	${CMAKE_CURRENT_SOURCE_DIR}/CMakeLists.txt
	platformConfig/platformConfigDefines.h
	platformConfig/platformConfigIncludes.h
	platformConfig/platformConfigTypes.h
	platformConfig/platformConfigUtils.h
	platformConfig/platform/win64/win64PlatformIncludes.h
	platformConfig/platform/win64/win64PlatformDefines.h
	platformConfig/platform/win64/win64PlatformTypes.h
	platformConfig/platform/linux64/linux64PlatformIncludes.h
	app/appIncludes.h
	app/appDefines.h
	app/appTypes.h
	app/app.h
	app/platform/win64/win64App.h
	window/windowIncludes.h
	window/windowDefines.h
	window/windowTypes.h
	window/platform/win64/win64WindowImpl.h
	window/window.h
	logging/logging.h
	logging/loggingIncludes.h
	memory/memoryTypes.h
	memory/memoryIncludes.h
	memory/memoryUtils.h
	memory/cpuHeap/cpuHeapIncludes.h
	memory/cpuHeap/cpuHeapDefines.h
	memory/cpuHeap/cpuHeapTypes.h
	memory/cpuHeap/cpuHeap.h
	memory/cpuHeap/platform/win64/win64CpuHeapImpl.h
	memory/allocator/allocatorIncludes.h
	memory/allocator/cpuHeapAllocator.h
	memory/allocator/cpuHeapBumpAllocator.h
	memory/allocator/cpuHeapFreeListAllocator.h
	memory/allocator/memoryResource/memoryResourceIncludes.h
	memory/allocator/memoryResource/memoryResourceTypes.h
	memory/allocator/memoryResource/noGrowthMemoryResource.h
	memory/allocator/memoryResource/freeListMemoryResource.h
	memory/allocator/memoryResource/lockedMemoryResource.h
	sync/syncIncludes.h
	sync/syncDefines.h
	sync/adaptiveLock.h
	dataStruct/dataStructIncludes.h
	dataStruct/mpmcQueue.h
	jobSystem/jobSystemIncludes.h
	jobSystem/jobSystemDefines.h
	jobSystem/jobSystemTypes.h
	jobSystem/jobCounter.h
	jobSystem/jobMutex.h
	jobSystem/jobSystem.h
	jobSystem/jobSystemThreadLocal.h
	jobSystem/platform/win64/win64JobSystemThreadLocalImpl.h
	jobSystem/platform/linux64/linux64JobSystemThreadLocalImpl.h
	jobSystem/fiber/fiberIncludes.h
	jobSystem/fiber/fiberDefines.h
	jobSystem/fiber/fiberTypes.h
	jobSystem/fiber/fiber.h
	jobSystem/fiber/platform/win64/win64FiberImpl.h
	jobSystem/workerThread/workerThreadIncludes.h
	jobSystem/workerThread/workerThreadDefines.h
	jobSystem/workerThread/workerThreadTypes.h
	jobSystem/workerThread/workerThread.h
	jobSystem/workerThread/platform/win64/win64WorkerThreadImpl.h
)

if(CMAKE_SYSTEM_NAME STREQUAL "Linux")
	find_package(Threads REQUIRED)
	target_link_libraries(${PROJECT_NAME} PRIVATE Threads::Threads)
endif()

target_link_libraries(${PROJECT_NAME} PRIVATE vendor)

get_target_property(_srcs ${PROJECT_NAME} SOURCES)
source_group(TREE ${CMAKE_SOURCE_DIR} FILES ${_srcs})
