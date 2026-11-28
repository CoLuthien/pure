#pragma once

// PURE_API marks symbols exported from the pure-ui shared library.
//
//  - PURE_UI_EXPORTS : defined while building pure-ui and its internal modules
//  - PURE_UI_STATIC  : reserved for a future fully-static build

#if defined(PURE_UI_STATIC)
#define PURE_API
#elif defined(_WIN32)
#if defined(PURE_UI_EXPORTS)
#define PURE_API __declspec(dllexport)
#else
#define PURE_API __declspec(dllimport)
#endif
#else
#define PURE_API __attribute__((visibility("default")))
#endif

// Exported classes hold their state in a private std::unique_ptr<impl>.
// It never crosses the DLL boundary, so MSVC's C4251 ("needs dll-interface")
// is noise.
#if defined(_MSC_VER)
#pragma warning(disable : 4251)
#endif
