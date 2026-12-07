// Link stand-ins for the few IL2CPP runtime symbols the metadata parsers reference. The real ones
// live in Unity's generated runtime (not public). None of them changes parsing behavior.
#include <stdexcept>
#include <stdlib.h>

#include "hybridclr/CommonDef.h"
#include "os/Memory.h"
#include "vm/Exception.h"
#include "vm/MetadataLock.h"
#include "vm/String.h"

namespace hybridclr
{
namespace metadata
{
// From metadata/MetadataUtil.cpp, which cannot be linked without the runtime (Class, MetadataCache...).
uint32_t GetNotZeroBitCount(uint64_t x)
{
    uint32_t count = 0;
    for (int i = 0; i < 64; i++)
    {
        if (x & ((uint64_t)1 << i))
            ++count;
    }
    return count;
}
} // namespace metadata
} // namespace hybridclr

namespace il2cpp
{
namespace os
{
void* Memory::AlignedAlloc(size_t size, size_t alignment)
{
    void* p = nullptr;
    return posix_memalign(&p, alignment < sizeof(void*) ? sizeof(void*) : alignment, size) == 0 ? p : nullptr;
}
void* Memory::AlignedReAlloc(void* memory, size_t newSize, size_t alignment)
{
    return realloc(memory, newSize);
}
void Memory::AlignedFree(void* memory)
{
    free(memory);
}
} // namespace os
namespace vm
{
baselib::ReentrantLock g_MetadataLock;
Il2CppString* String::Empty()
{
    return nullptr;
}
Il2CppString* String::NewUtf16(const Il2CppChar* text, int32_t len)
{
    return nullptr;
}
Il2CppException* Exception::GetExecutionEngineException(const char* msg)
{
    return nullptr;
}
// The runtime raises a managed ExecutionEngineException; a parser that raises one rejected the input.
void Exception::Raise(Il2CppException* ex, MethodInfo* lastManagedFrame)
{
    throw std::runtime_error("ExecutionEngineException");
}
} // namespace vm
} // namespace il2cpp
