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
)

target_link_libraries(${PROJECT_NAME} PRIVATE vendor)

get_target_property(_srcs ${PROJECT_NAME} SOURCES)
source_group(TREE ${CMAKE_SOURCE_DIR} FILES ${_srcs})