#pragma once
#include "bound.h"

// Opt-in R4 opaque capture. Implementation lives in the non-PCH freeze bridge.
namespace vkproof
{
// Sets the thread-local source path consumed by the next begin call.
void source(const char* path);
// Starts a thread-local stage record with name/entry/profile/flags and root source hash.
void begin(const char* name, const char* entry, const char* profile, unsigned flags, const void* bytes, size_t size);
// Appends a macro name/value to the current stage record, using <null> for a missing value.
void define(const char* name, const char* value);
// Appends an include/compile edge with parent index, resolved path, and data hash.
void includeFile(const char* requested, const char* resolved, const void* parent, const void* data, size_t size);
// Records the preprocessed hash and resets parent tracking for compilation.
void preprocessed(const void* data, size_t size);
// Stores the current text, cache hit/miss, hardware pointer, and DXBC hash under the wrapper key.
void compiled(const void* wrapper, const void* hardware, const void* bytes, size_t size, bool hit);
// Erases a wrapper’s compile record under the records mutex.
void forget(const void* wrapper);
}
