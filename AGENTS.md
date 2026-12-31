# AGENTS.md — Hairloss Engine

Rules for all persons (AI or human) who change this repo. **Read all of this file before you change code.**
Then read the doc of each module that you use or change (§1.1).
If you are not sure, copy the patterns in `src/window/` and `src/memory/cpuHeap/`.
For the details of a module, read its design in `docs/architecture/` (§1.1).
All comments and documents use ASD-STE100 Simplified Technical English (§4.5).

---

## 1. Project

| | |
|---|---|
| Goal | Cross-platform, cross-framework, modular C++ game engine |
| Language | C++23, no compiler extensions |
| Build | CMake ≥ 3.28 (≥ 4.2 for VS2026), presets in `CMakePresets.json`, output in `project/<preset>/` |
| Targets | Now: Windows 64-bit (`win64`) through SDL3. Planned: Linux, Xbox One, Xbox Series X\|S |
| Graphics API (planned) | Vulkan on Windows/Linux, DX12 on Xbox |
| Vendored | `vendor/SDL` (static), `vendor/Catch2` (submodules). **Do not edit `vendor/`** |
| Tests | Catch2 v3 in `tests/`, target `HairlossTest`, run with `ctest` |
| Module designs | `docs/architecture/<design>/`, start at `index.html` (§1.1) |

### 1.1 Modules and their docs
This file has the rules for all modules. The design, the usage and the caveats of each module are in its doc.
**Before you use or change a module, read its doc.**

| Module | Contents | Doc |
|---|---|---|
| `src/platformConfig/` | Platform macros, primitive typedefs, global include hub | [platformConfig doc](docs/architecture/platformConfig/index.html) |
| `src/app/` | Entry point (SDL main callbacks), `AppState`, root heap, start and stop order | [app doc](docs/architecture/app/index.html) |
| `src/window/` | `Window` and its platform impl | [window doc](docs/architecture/window/index.html) |
| `src/logging/` | `Log` / `DebugLog` family | [logging doc](docs/architecture/logging/index.html) |
| `src/memory/` | `CpuHeap`, allocators, pmr resources, size helpers | [memory doc](docs/architecture/memory/index.html) |
| `src/sync/` | `AdaptiveLock` | [sync doc](docs/architecture/sync/index.html) |
| `src/dataStruct/` | `MpmcQueue` | [dataStruct doc](docs/architecture/dataStruct/index.html) |
| `src/jobSystem/` | `JobSystem` (fiber-based), `JobMutex`, `Fiber`, `WorkerThread` | [fiberJobSystem doc](docs/architecture/fiberJobSystem/index.html) |

### 1.2 Keep the docs correct
- If you change the behavior, the files or the API of a module, update its doc in the same change.
- For a new module, create the folder `docs/architecture/<module>/` with an `index.html`, and add it to the table in §1.1.
  Sub-modules go in the doc of their parent.
- Write module docs as HTML pages, with the same structure and style as `docs/architecture/fiberJobSystem/`.
  Divide a large doc into `chapter<NN><Name>.html` pages.
- Each doc folder has its own copy of `planStyle.css` and `planScript.js`, because some previews load files only from the
  folder of the page. If you change one copy, change all copies.
- Put a rule in this file only if it applies to more than one module. Put all other data in the module doc.
- Do not write the same data in two docs. Write it in one doc and link to it.
- If a doc and the code are different, tell the user. Do not guess which one is correct.

### 1.1 Architecture documents
`docs/architecture/` has one folder for each module design. Each folder starts at `index.html`.
- This file has the rules for all modules. A design folder has the details of one module: its design, data, behavior and tests.
- Before you plan or change a module, read its design folder. For example, read `docs/architecture/fiberJobSystem/` for `src/jobSystem/`.
- If a module has no design folder, use this file and the code.
- A design can describe planned code that is not in `src/` yet.
- If a design and this file do not agree, obey this file. Tell the user about the difference.
- If you change the design of a module, update its design folder in the same change.

---

## 2. Cross-platform architecture

### 2.1 Compile-time macros only
Do not use runtime dispatch, factories or virtual interfaces for platforms. All macros are in
`src/platformConfig/platformConfigDefines.h`. The prefixes are `HW_` (hardware), `OS_`, `FW_` (framework),
`GAPI_` (graphics API) and `BUILD_`. For the full list, see the [platformConfig doc](docs/architecture/platformConfig/index.html#macros).

- Define each macro as `1`. Test it only with `#if defined(X)`. Do not use `#ifdef`, and do not test the value.
- Raw compiler macros (`_WIN64`, `__linux__`, `_DEBUG`, ...) are **only** in `platformConfigDefines.h`.
- Select frameworks and graphics APIs only in `platformConfigDefines.h`.
- **Platform tag:** a short name for an `OS_`/`HW_` combination. Folder and file names use it.
  `win64` = `defined(OS_WINDOWS) && defined(HW_64BITS)`. A new platform adds a tag and its condition.

### 2.2 Abstraction + platform impl (compile-time pimpl)
Each platform-dependent subsystem has two classes.

**Abstraction** (`Window` in `<module>.h/.cpp`). The engine and the tests use this class.
- It is platform-agnostic: it has no `OS_`/`HW_`/`FW_` checks.
- It holds a `CpuHeapAllocator* m_pAllocator` that it does not own (the constructor gets it), and a raw `WindowImpl* m_pWindowImpl`.
- The constructor calls `m_pWindowImpl = m_pAllocator->NewObject<WindowImpl>();`.
  `Release()` calls `m_pAllocator->DeleteObject(m_pWindowImpl);`.
- Public methods send the call to the impl. If the impl is `nullptr`, they log and return `false` / `nullptr`.

**Impl** (`WindowImpl` in `platform/<tag>/<tag><Module>Impl.h/.cpp`)
- **Use the same class name on all platforms.** Only the file and the folder have the tag.
- Use the same method names and signatures as the abstraction.
- Put the full `.cpp` body inside the platform guard:
  `#if defined(OS_WINDOWS) && defined(HW_64BITS)` ... `#endif	// OS_WINDOWS && HW_64BITS`.
- Put framework code and framework-typed members inside `#if defined(FW_SDL3)`. Put platform-common
  members outside it.

**Selection** occurs in `<module>Includes.h`. It includes the impl header before the abstraction:
```cpp
#if defined(OS_WINDOWS) && defined(HW_64BITS)
	#include "platform/win64/win64WindowImpl.h"
#endif

#include "window.h"
```
A new platform needs one `platform/<tag>/` folder and one `#elif` in each module. The callers do not change.

### 2.3 Where framework (`FW_`) code can go
| Location | Permitted |
|---|---|
| `platform/<tag>/` impls, `platformConfig/platform/<tag>/` | ✅ |
| `jobSystem/**/platform/<tag>/` | ✅ direct OS calls and OS types, because SDL3 has no fibers and no core lock |
| `<module>Types.h` / `<module>Defines.h` | ✅ only guarded framework-typed desc fields / constants |
| `app/` entry point, `AppState` | ✅ (SDL callbacks, temporary `SDL_Renderer`) |
| Tests | ✅ only to fill framework desc fields |
| Abstraction `.h/.cpp` | ❌ |
| `logging/`, `memory/` | ❌ (included before OS/framework headers, §3.3). Exception: OS calls (not OS types in headers) in `memory/**/platform/<tag>/*.cpp`, for example `VirtualAlloc` |

- Do not go through an abstraction into its impl (`m_pWindow->m_pWindowImpl->...`). Add a method to the abstraction.
- Give framework objects as a type-erased `void* GetNative<Thing>Handle() const`. It returns `nullptr`
  without the framework. The caller casts it back inside its own `FW_` block:
  `static_cast<SDL_Window*>(pWindow->GetNativeWindowHandle())`.

---

## 3. Files and includes

### 3.1 Module file set
A module (`src/<module>/`) or sub-module (`src/<module>/<sub>/`) creates only the files that it needs:

| File | Contents |
|---|---|
| `<module>Includes.h` | **The only header that other files include for the module.** It sets the include order |
| `<module>Defines.h` | Macros and `constexpr` constants only, **no functions** |
| `<module>Types.h` | `enum class`es, plain structs, creation descs |
| `<module>Utils.h` | Free helpers defined in the header (`template` / `constexpr` / `inline`), for example `KB()` |
| `<module>.h/.cpp` | Abstraction class |
| `platform/<tag>/<tag><Module>Impl.h/.cpp` | Platform impl |

If you call it like a function, put it in Utils. If it names a value or a switch, put it in Defines.

### 3.2 Include rules
- Start each header with `#pragma once`.
- **Leaf headers** (`<module>.h`, Defines, Types, Utils, impl headers) have **no `#include`s**.
- **Each `.cpp` includes exactly one header: the `Includes.h` of its module.** Use a relative path
  (`#include "../../windowIncludes.h"` from `platform/win64/`). The only exception is `SDL_main.h` (§3.3).
- Engine includes use relative paths in quotes. External headers use `<...>`.
- Include order in `<module>Includes.h`:
  1. `../platformConfig/platformConfigIncludes.h`, or the Includes of the parent for a sub-module
  2. The Includes of other modules that it needs
  3. Module-specific framework headers (inside `FW_` guards)
  4. Defines → Types → Utils
  5. Platform impl headers (inside platform guards, indented `#include`)
  6. `<module>.h`
  7. Sub-module Includes
- **Exception:** an Includes header can include a sub-module leaf early, if one of its own leaves holds
  that type by value. `memoryIncludes.h` does the same with the leaves of `sync`, because `sync` includes the hub first.
  For the reasons, see the [memory doc](docs/architecture/memory/index.html#includes).

### 3.3 Global include hub: `platformConfigIncludes.h`
All modules include this hub. It includes the defines, the typedefs, the std headers, the utils, logging, memory, and then the
OS/framework headers. For the full order and its results, see
the [platformConfig doc](docs/architecture/platformConfig/index.html#hub).

- Do not change the order. Circular includes are normal, and `#pragma once` solves them.
- Add new std headers to the hub. Do not expect them to come through other headers.
- Headers in `logging/` and `memory/` cannot use OS/framework types, because the hub reads them first.
- OS/framework headers come **only** through `platformConfig/platform/<tag>/`. **One exception:** the platform
  entry `.cpp` includes `SDL_main.h`. See the [app doc](docs/architecture/app/index.html#sdlmain).

---

## 4. Format and comments

### 4.1 Layout
- Use **tabs** for indentation. Use spaces only for alignment after code.
- Use **LF** line endings (`.gitattributes`). Use CRLF only for `.bat`, `.cmd`, `.ps1`, `.sln`, `.vcxproj`.
- `.editorconfig` sets the indentation, UTF-8 without BOM, the final newline and the trailing whitespace.
  Do not override it. JSON/YAML files use 2 spaces.
- Use **Allman braces** in all code.
- Early returns with a single statement can omit braces (as in `win64App.cpp`). In class methods, use braces where possible.
- Put a blank line before `return` and between logical steps.
- Put `case` labels at the same indentation as `switch`.
- **Align `=` with tabs** in consecutive member assignments (`Clear()`):
  ```cpp
  m_pBase			= nullptr;
  m_capacity		= 0;
  m_isAllocated	= false;
  ```

### 4.2 Log calls and descs
- **Log calls:** put one argument on each line:
  ```cpp
  DebugLogError(
  	"{}: SDL_CreateWindow failed: {}",
  	__FUNCTION__,
  	SDL_GetError()
  );
  ```
- **Desc aggregate init:** put the braces on their own lines. Put related values together on one line:
  ```cpp
  WindowCreationDesc windowDesc
  {
  	defaultWindowWidth, defaultWindowHeight,
  	pDefaultWindowTitle,
  	defaultWindowFlags
  };
  ```

### 4.3 Preprocessor
- Indent directives inside `#if` blocks with a tab. In function bodies, put `#if`/`#endif` at column 0.
- Each `#endif` that is not trivial names its condition: `#endif	// FW_SDL3`, `#endif	// OS_WINDOWS && HW_64BITS`.
- Regions: `#pragma region UPPER_SNAKE_CASE` ... `#pragma endregion	// UPPER_SNAKE_CASE`.

### 4.4 Comments
**General**
- Use `//` only. Keep comments **short, simple and clear:** one line, a few words (`// Window creation`, `// Heap allocation`).
- Tell *what* the code does. Tell *why* only if it is not clear, in a few words.
- Do not write explanations on many lines. Header and function comments (below) are the exceptions.
- **Do not refer to AGENTS.md, docs or section numbers in code.** The rules are in this file and in the module docs only.
- **TODOs:** write `// TODO : <description>` (with a space before the colon). Keep each TODO until the work is complete.

**Trailing comments** (next to member variables, enum values, declarations, parameters)
- Only tell what the item is, in a few words: `// whole block`, `// block start to returned pointer`.
- Do not write ownership, lifetime, usage, behavior, defaults, conditions or caveats
  (not `// not owned`, `// CRT allocated`, `// nullptr until AllocateHeap succeeds`). Put them in a header comment.

**Header comments** (immediately above a class / struct / enum declaration, or at the top of a file after `#pragma once`)
- They hold memory ownership, lifetimes, usage, behavior, defaults, conditions and caveats.
- First line: a one-line description. Then write one short line for each note. Start the note with the
  member, method or value that it is about.
- Keep each line short and factual. Write only the data that the names and types do not show.
```cpp
// Best-fit free list over a CpuHeap. DeleteObject frees memory for reuse.
// m_pCpuHeap: not owned
// Reset(): makes all allocations invalid. This also applies to pmr containers on GetMemoryResource().
class CpuHeapFreeListAllocator final : public CpuHeapAllocator
```

**Function comments** (in the `.cpp`, immediately above the definition of a function, with no blank line before the signature)
- **Each function has one.** This includes constructors, destructors, `Clear()`, getters and test helpers.
  One short line is sufficient for a simple function. A `TEST_CASE` does not need one, because its name is the description.
- **The first line tells what the function does.** Start it with a verb. If the purpose is not clear, also tell the purpose.
- Do not start with the logs, the failures, the callers or the implementation. If they are important, put them after the first line.
  This rule also applies to the function notes in a header comment.
  - Incorrect: `// CheckNoSubheaps(): logs if the heap has live subheaps`
  - Correct: `// CheckNoSubheaps(): tells if a reset is safe. A reset gives the memory of live subheaps to other objects.`
- After the first line, write the usage, the caveats and other important details.
- Use `//` lines that are short and factual. Do not add words that give no data.
- Do not put comments on header declarations. Put notes about the full class in its header comment.
  If a function has no definition in a `.cpp` (templates, pure virtual functions), put its comment in the header.
```cpp
// Allocates from the smallest free block that holds the header, the padding and the data (best fit). Cost: O(free blocks).
// If the part that is left can hold a free node, it becomes a new free block. If not, the function gives the full block.
// If no block fits, it logs the free bytes and the block count. Then the upstream aborts.
void* FreeListMemoryResource::do_allocate(size_t sizeInBytes, size_t alignmentInBytes)
```

**Helpers and templates** get a one-line description and `// Example use: ...`.

### 4.5 Language: ASD-STE100 Simplified Technical English
**All comments and all documents must follow ASD-STE100 Simplified Technical English (STE).**
This includes this file, README files, design notes and all other documents that you write or generate.
The approved dictionary is in the ASD-STE100 specification. You can request it from ASD.

**Words**
- Use only approved STE words, and use them only with their approved meaning.
- Use one word for one meaning. Use the same term for the same item in all text.
- Technical names are permitted: code identifiers, types, file names, API names and engine terms
  (`CpuHeap`, `pmr`, "free list", "impl").
- Programming technical verbs are permitted: allocate, deallocate, free, initialize, construct, destroy,
  align, merge, split, log, abort, compile.
- Do not use contractions: write `do not`, not `don't`; write `cannot`, not `can't`.
- Do not use slang or phrasal verbs: write `prepare`, not `set up`; write `give`, not `hand out`.

**Verbs**
- Use only these verb forms: present tense, simple past tense, future tense, imperative, infinitive,
  and the past participle as an adjective.
- Do not use the "-ing" form of a verb, except in a technical name.
- Use the active voice. In descriptive text, use the passive voice only if it is necessary.

**Sentences and paragraphs**
- An instruction has 20 words or fewer. A description has 25 words or fewer.
- Write instructions as commands. Put one instruction in each sentence.
- Do not omit articles (`the`, `a`) or other words to make a sentence shorter.
- A paragraph has one topic and 6 sentences or fewer.
- Use the same structure for all items in a list.

**Project exceptions**
- Labels, headings, table cells and trailing comments can be noun phrases without articles
  (`// not owned`, `// App heap creation`).
- A function comment line can start with a present tense verb. The function is the subject
  (`// Creates the SDL window.`).
- Code, identifiers, example code and quoted log text keep their own words.
- Header comment notes use the format `<member>: <note>`.

---

## 5. Names

### 5.1 Primitive types
Use the `platformConfigTypes.h` typedefs, not raw keywords:
`s8 s16 s32 s64` (signed, **do not use `i`**), `u8 u16 u32 u64`, `b8` (bool), `f32 f64`, `c8` (char).
- Use `size_t`, `std::byte` and `const char*` as they are.
- External API signatures keep their types (`int, char**` in `SDL_AppInit`, the standard `std::pmr` overrides).
- Put platform typedefs in `platformConfig/platform/<tag>/<tag>PlatformTypes.h`.

### 5.2 Identifiers
| Kind | Style | Examples |
|---|---|---|
| Classes / structs | `PascalCase` | `Window`, `CpuHeap`, `AppState` |
| Platform impl | `<Name>Impl`, no tag | `WindowImpl` |
| Creation structs | `<Thing>CreationDesc` | `WindowCreationDesc` |
| Functions / methods | `PascalCase`, verb first | `CreateAppWindow`, `GetBasePointer` |
| Members | `m_` + `camelCase` | `m_width`, `m_capacity` |
| Pointers (all kinds) | `p` prefix, `pp` for pointer-to-pointer | `m_pWindowImpl`, `pState`, `ppAppState` |
| Booleans | `is` prefix | `m_isAllocated`, `isSuccess` |
| `static` variables | **No `s_` / `g_` prefix**, same names as other variables | `static AppState appState;` |
| Locals / params | `camelCase`, units in names | `capacityInBytes`, `windowDesc` |
| `constexpr` constants | `camelCase`, defaults start with `default` | `defaultWindowWidth` |
| `enum class` | `PascalCase` type, `UPPER_SNAKE_CASE` values, **`UNDEFINED` last** | `AllocatorType::MONOTONIC` |
| Macros | `UPPER_SNAKE_CASE` with an axis prefix | `OS_WINDOWS`, `FW_SDL3` |
| Acronyms | Upper case in functions; `Cpu`/`Gpu` in type and file names | `GetNativeWindowHandle`, `CpuHeap`, `cpuHeap.h` |
| Files / folders | `camelCase`; platform files start with the tag | `windowIncludes.h`, `win64WindowImpl.cpp`, `memory/cpuHeap/` |

- **A function name tells what the function does.** Use a verb and its object: `DeleteSubheap`, `CheckArrayCount`.
  Do not use names that do not tell the action, for example `Process`, `Handle` or `DoWork`.
- Always use `enum class`.
- Use American spelling in identifiers and logs: `Initialize`, `initialized`.
- Do not use names that are the same as OS macros: `CreateAppWindow`, not `CreateWindow`. Do not use
  the lowercase macros of `<Windows.h>` (`small`, `near`, `far`, `min`, `max`) as variable names.

---

## 6. Classes and functions

### 6.1 Class shape
```cpp
class WindowImpl
{
public:
	// 1. Public data members: platform-common, then framework (guarded)
	u32 m_width;
	u32 m_height;
#if defined(FW_SDL3)
	SDL_Window* m_pWindow;
	SDL_WindowFlags m_flags;
#endif	// FW_SDL3

	// 2. Lifecycle
	WindowImpl();
	~WindowImpl();
	b8 Clear();
	b8 Release();

	// 3. Public API
	b8 CreateAppWindow(const WindowCreationDesc& desc);
	void* GetNativeWindowHandle() const;
};
```
- Do not use in-class initializers. `Clear()` sets the members. Plain data structs (`AppState`) can use `= nullptr`.
- Put private helpers last, under `private:`. Put protected helpers under `protected:`.
- **Do not use virtuals or inheritance for platforms.** The only exception is runtime strategy hierarchies,
  for example the [allocators](docs/architecture/memory/chapter02Allocators.html#classes).
  - Mark overrides with `override`.
  - Constructors, destructors and `Release()` call the `Clear()` of their own class explicitly
    (`CpuHeapBumpAllocator::Clear()`). In these functions, virtual dispatch does not go to the child class.
- Classes that own a raw pointer or a resource (`Window`, `CpuHeap`, allocators) `= delete` their copy
  constructor and copy assignment.
- Headers only declare. The exceptions are templates (`logging.h`, `CpuHeapAllocator::NewObject` /
  `DeleteObject` / `NewArray` / `DeleteArray`, `MpmcQueue`) and Utils helpers.
- Define the methods in the `.cpp` in the same order as the header.

### 6.2 Lifecycle: Clear / Release
| Method | Does |
|---|---|
| Constructor | `Clear()`, then creates owned objects (`m_pAllocator->NewObject<...>()`) |
| Destructor | `Release()` |
| `Clear()` | Resets **all** members (`nullptr`, `0`, `false`, `::UNDEFINED`). Frees nothing |
| `Release()` | Frees owned resources (`DeleteObject(...)`, `SDL_DestroyWindow`, ...), **then** calls `Clear()` |

`Clear()` and `Release()` return `b8` (`true` if successful).

### 6.3 Functions
- Functions that can fail **return `b8`** (`true` = success). The caller checks the result and gives it to its own caller.
- Put guard clauses first: validate, log and `return false`. Then do the work and `return true`.
- If a delete, free or release function gets a `nullptr`, it has nothing to do. Call `DebugLogWarning` and `return true`.
  If the pointer can correctly be `nullptr`, for example after an incomplete start, check it before the call.
  If a function needs the pointer to do its work, a `nullptr` is a failure: log an error and `return false`.
- **Do not use exceptions.** Report failures with a `b8` return and a log line.
- Pass structs **by `const&`**. Put creation parameters together in a `<Thing>CreationDesc` in `<module>Types.h`.
- **Always brace-initialize descs** (`Desc desc{ ... }` or `Desc desc{}`). Then the compiler sets the members
  that you do not list to zero. Do not leave descs uninitialized (`Desc desc;`), and do not `memset` them.
  Keep descs as plain aggregates: public members, no constructors, no virtuals.
- Put units in parameter names (`sizeInBytes`). Do not name unused parameters.
- The abstraction and the impl use the same method names.
- **Generic helpers use one constrained template, not overloads or SFINAE.** Put the `requires`
  clause on its own line, indented with a tab. Use `if constexpr` for branches (see `memoryUtils.h`):
  ```cpp
  template<typename T>
  	requires std::integral<T> || std::floating_point<T>
  constexpr u64 KB(T kb)
  {
  	if constexpr (std::floating_point<T>)
  	{
  		return static_cast<u64>(kb * 1024);
  	}
  	else
  	{
  		return static_cast<u64>(kb) << 10;
  	}
  }
  ```

### 6.4 Memory and ownership

**Engine objects are on the engine CPU heap.**
- Do not use `new`, `delete`, `make_shared`, `shared_ptr` or `unique_ptr` for engine objects.
- Use raw pointers. The owner frees them in `Release()`:
  ```cpp
  m_pWindowImpl = m_pAllocator->NewObject<WindowImpl>();	// constructor
  m_pAllocator->DeleteObject(m_pWindowImpl);				// Release()
  ```
- For an array with a fixed size, use `NewArray<T>(count)` and `DeleteArray(pArray, count)` with the same count.
- **Give the allocator to the class.** There is no global memory system. A class that allocates gets a
  `CpuHeapAllocator*` (in the constructor or the desc). It keeps it as `m_pAllocator`, which it does not own.
  The allocator must stay alive longer than its allocations.
- For STL containers, use `std::pmr` containers on `GetMemoryResource()`.

**Exceptions** (the only places that can skip the engine heap)
- `CpuHeap` allocates its `CpuHeapImpl` and its allocator with `new` / `delete`, because the heap
  cannot allocate itself.
- The root `AppState` is static (`GetAppState()` in `app/app.cpp`, platform agnostic) and owns the
  root `CpuHeap` by value. Entry points get it from `GetAppState()`. They do not declare a different `AppState`.

**The framework owns framework memory.** Create and destroy framework objects through their API
(`SDL_CreateWindow` / `SDL_DestroyWindow`). Keep raw pointers to them, and destroy them in `Release()`.
Do not send framework allocations through the engine heap.

**Sizes:** use `KB()/MB()/GB()`. Do not write `1024 * 1024`.

### 6.5 CpuHeap and allocators
**Read the [memory doc](docs/architecture/memory/index.html) before you create a heap, select an allocator or write a `Release()`.**
These rules apply to all modules:

- Allocate through `heap.GetAllocator()->NewObject<T>()`. If the heap is full, the engine logs and aborts.
- Use `MONOTONIC` for data that you free all at the same time. Use `FREE_LIST` for objects that you create and
  destroy in any order.
- Give `DeleteObject` and `DeleteArray` the exact type of the created object. Polymorphic classes that they delete must be `final`.
- Use `DeleteObject` or `DeleteArray` on engine objects before `CpuHeap::Release()` or `Reset()`. These functions do not run destructors.
  You can skip this only if all that the objects own is in that heap.
- To divide a heap, call `CreateSubheap()` on it. Call `DeleteSubheap()` on each subheap before `Release()` or `Reset()` of its parent.
- Many threads can allocate from one heap and free to it at the same time. Call `Reset()` and `Release()` only when no
  other thread uses the heap.
- Nothing removes dangling pointers. Before you use a stored pointer, make sure that its heap and its allocator are still alive.

---

## 7. Logging
All files can use the `Log` and `DebugLog` families. For the functions and their tags, see
the [logging doc](docs/architecture/logging/index.html).

- The first placeholder is always the caller: `"{}: ..."` with `__FUNCTION__`.
- Log each failure path before you return `false`. Also log lifecycle events (created, released).
- Do not use `printf` or `std::cout`.

---

## 8. Application entry point
The app uses the SDL3 callback entry in `app/platform/<tag>/<tag>App.cpp`. For the callbacks, `AppState` and the
start and stop order, see the [app doc](docs/architecture/app/index.html).

- Create new systems in `SDL_AppInit`. Destroy them in `SDL_AppQuit`, in the reverse order.
- Get the state from `GetAppState()`. Do not declare a different `AppState`.

---

## 9. Build (CMake)
- **List source files explicitly.** Do not use globs:
  - `.cpp` → `add_executable(${PROJECT_NAME} ...)` in `src/CMakeLists.txt`
  - `.h` → `target_sources(...)` in the same file, in groups by module
  - The tests compile engine source files directly. If a test uses a `.cpp`, also add it to `tests/CMakeLists.txt`.
- Put vendored libraries in `vendor/CMakeLists.txt`. The `vendor` INTERFACE target gives access to them
  (`tests` for libraries that only the tests use).
- List platform `.cpp` files without conditions. On other platforms, their bodies compile to nothing.
  When a second platform is added, put each file in a platform condition (`if(WIN32)`).
- MSVC gets `/utf-8` (root `CMakeLists.txt`). Put engine-wide flags after `add_subdirectory(vendor)`.
- The job system uses OS TLS keys. Its TLS access does not need `/GT`. See the job system doc.
- To configure and build, run `cmake --preset vs2026-x64`, then `cmake --build --preset vs2026-x64-debug`.
  Configure again after you add or move files. Do not commit `project/`.

---

## 10. Tests
- Write one `<module>Test.cpp` for each module. Start each file with `#include "testIncludes.h"`.
- `testIncludes.h` includes Catch2 and the engine Includes. It gives `TestCpuHeap`, a heap that the test owns:
  - `TestCpuHeap(capacityInBytes, allocatorType = MONOTONIC)`, which does a `REQUIRE` on its own setup
  - `GetAllocator()`, which calls the same function on the heap (`nullptr` after `Release()`)
  - `IsInHeap()`
- Use `TEST_CASE("Readable Name", "[module]")`, Allman braces and `REQUIRE` on `b8` results.
- Use abstraction classes, not impls. Fill framework desc fields inside `FW_` guards.

---

## 11. Checklist
- [ ] Engine typedefs (`s32`, `u64`, `b8`, ...), not raw primitives
- [ ] Tabs, LF, Allman, aligned `Clear()`, multi-line logs, named `#endif`s, closed regions
- [ ] `m_` / `p` / `is` prefixes, no `s_` / `g_`, PascalCase methods, `UNDEFINED` last, American spelling
- [ ] `.cpp` includes only its Includes header, and leaf headers include nothing
- [ ] Raw compiler macros only in `platformConfigDefines.h`, `#if defined(...)` in all code
- [ ] No `OS_`/`HW_`/`FW_` in abstractions
- [ ] Constructor → `Clear()`, destructor → `Release()`, `Release()` → `Clear()`
- [ ] Descs brace-initialized
- [ ] Engine objects through `CpuHeapAllocator::NewObject` / `DeleteObject` with raw pointers (only the §6.4 exceptions)
- [ ] Engine objects deleted before their `CpuHeap` is released, unless all that they own is in that heap (§6.5)
- [ ] Functions that can fail return `b8` and log failures with `"{}: ..."` + `__FUNCTION__`
- [ ] Each function has a comment, and its first line tells what the function does, not what it logs (§4.4)
- [ ] Short comments, no AGENTS.md references in code
- [ ] Trailing comments only describe; ownership, usage and caveats go in header or function comments
- [ ] Comments and documents follow ASD-STE100 Simplified Technical English (§4.5)
- [ ] Module doc in `docs/architecture/` updated in the same change (§1.2)
- [ ] New files registered in CMake (and in the tests if necessary)
- [ ] No edits to `vendor/` or `project/`, `// TODO :` markers in the code kept
- [ ] Module design in `docs/architecture/` read before the change, and updated if the design changed (§1.1)

---

## 12. Git
- Do not run git commands without approval from the user. This includes read-only commands, for example `git status` and `git diff`.
- The user does all git work, unless the user approves a specific action.

---

## 13. Known issues
If you find a bug or a deviation from this guide and do not fix it, list it here.
Then other persons do not copy it.

- The `*-x86` presets do not compile. No module has a platform impl for `OS_WINDOWS` + `HW_X86`, and thus types such as
  `WindowImpl` and `CpuHeapImpl` are not declared. `README.md` still lists these presets.
