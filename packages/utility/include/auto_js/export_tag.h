// `EXPORT`: Backend API. Exported by the backend, imported by addons.
// `EXPORT_TYPE`: A type whose RTTI is shared between the backend and addons when both are loaded, so
// that `catch` compares typeinfo by address. Platform dependent.
// `ADDON_EXPORT`: Exported by an addon library, looked up by the backend after `dlopen`.
#if EXPORT_IS_EXPORT

#if _WIN64
#define EXPORT __declspec(dllexport)
#else
#define EXPORT __attribute__((visibility("default")))
#endif
#define EXPORT_TYPE EXPORT

#else

#if _WIN64
#define EXPORT __declspec(dllimport)
#define EXPORT_TYPE
#else
#define EXPORT
#define EXPORT_TYPE __attribute__((visibility("default")))
#endif

#endif

#if _WIN64
#define ADDON_EXPORT __declspec(dllexport)
#else
#define ADDON_EXPORT __attribute__((visibility("default")))
#endif
