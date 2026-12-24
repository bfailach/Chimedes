#pragma once

// Counts this thread's allocations and frees, to check that the audio callback makes
// none. It works where the linker can wrap malloc (GNU and LLVM linkers on Linux, see
// CMakeLists.txt); elsewhere available() is false and the test is skipped.
namespace allocations
{

bool available();
long changesInThisThread();

struct Scope
{
    long changes() const { return changesInThisThread() - start; }
    long start = changesInThisThread();
};

} // namespace allocations
