#include "v8-version.h"

// NOLINTNEXTLINE(cppcoreguidelines-macro-usage)
#define V8_AT_LEAST(major, minor, patch) (                                                   \
	V8_MAJOR_VERSION > (major) ||                                                              \
	(V8_MAJOR_VERSION == (major) && V8_MINOR_VERSION > (minor)) ||                             \
	(V8_MAJOR_VERSION == (major) && V8_MINOR_VERSION == (minor) && V8_BUILD_NUMBER >= (patch)) \
)

// https://github.com/v8/v8/commit/4f8d4447533bc8d119048961c2f103d9875674e0
#define V8_HAS_NUMERIC V8_AT_LEAST(11, 7, 352)

// e1aadd4b3ec
#define V8_HAS_TAGGED_EXTERNAL V8_AT_LEAST(14, 3, 30)

// 7f7b4b9e4c8
#define V8_HAS_CONTEXT_FREE_FIXED_ARRAY V8_AT_LEAST(14, 4, 111)

// 05fcc0601a9
#define V8_HAS_OBJECT_WRAPPABLE V8_AT_LEAST(13, 9, 76)

// 3a30f46633c: `String::WriteV2(..)` & co. renamed to `String::Write(..)`
#define V8_HAS_STRING_WRITE V8_AT_LEAST(15, 0, 0)

// 5559402c3af
#define V8_HAS_CALLBACK_DATA_V2 V8_AT_LEAST(15, 6, 0)

// 1127e80fd48: `[Get|Set]ContinuationPreservedEmbedderDataV2` added, taking `Local<Data>`
#define V8_HAS_CONTINUATION_DATA_V2 V8_AT_LEAST(13, 8, 0)

// 66474ec568c: `[Get|Set]ContinuationPreservedEmbedderData` forwards to V2, taking `Local<Data>`
#define V8_HAS_CONTINUATION_DATA V8_AT_LEAST(15, 4, 0)

// `v8-external-memory-accounter.h` is not in the nodejs header list [nodejs `tools/install.py`]
#define V8_HAS_EXTERNAL_MEMORY_ACCOUNTER V8_EMBEDDED

// `v8::Locker::TryLock` & movable `v8::Locker` [patches/31.trylock.patch]
#define V8_HAS_LOCKER_TRY_LOCK V8_EMBEDDED
