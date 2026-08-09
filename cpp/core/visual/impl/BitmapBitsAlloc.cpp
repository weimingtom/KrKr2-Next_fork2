#include "tjsCommHead.h"
//---------------------------------------------------------------------------
#include "tjsUtils.h"
#include "MsgIntf.h"
#include "BitmapBitsAlloc.h"
#include "SysInitIntf.h"
#include "EventIntf.h"
#include "DebugIntf.h"

#include "TVPMmapAlloc.h"
#if defined(__linux__)
#include <sys/mman.h>
#include <unistd.h>
#include <cstdlib>
#include <cstring>
#include <cstdio>

namespace {
struct GuardedBitmapHeader {
    void* Mapping;
    size_t MappingSize;
    size_t RequestedSize;
    size_t AlignedSize;
};

void* AllocateGuardedBitmap(size_t size) {
    const size_t page_size = static_cast<size_t>(sysconf(_SC_PAGESIZE));
    const size_t aligned_size = (size + 15u) & ~size_t(15u);
    const size_t payload_size =
        ((sizeof(GuardedBitmapHeader) + aligned_size + page_size - 1) /
         page_size) * page_size;
    const size_t mapping_size = payload_size + page_size * 2;
    char* mapping = static_cast<char*>(mmap(
        nullptr, mapping_size, PROT_READ | PROT_WRITE,
        MAP_PRIVATE | MAP_ANONYMOUS, -1, 0));
    if(mapping == MAP_FAILED) return nullptr;
    mprotect(mapping, page_size, PROT_NONE);
    mprotect(mapping + mapping_size - page_size, page_size, PROT_NONE);

    char* end = mapping + mapping_size - page_size;
    char* result = end - aligned_size;
    auto* header = reinterpret_cast<GuardedBitmapHeader*>(
        result - sizeof(GuardedBitmapHeader));
    *header = {mapping, mapping_size, size, aligned_size};
    if(aligned_size > size)
        std::memset(result + size, 0xA5, aligned_size - size);
    return result;
}

void FreeGuardedBitmap(void* ptr) {
    if(!ptr) return;
    auto* header = reinterpret_cast<GuardedBitmapHeader*>(
        static_cast<char*>(ptr) - sizeof(GuardedBitmapHeader));
    const auto* bytes = static_cast<const unsigned char*>(ptr);
    for(size_t i = header->RequestedSize; i < header->AlignedSize; ++i) {
        if(bytes[i] != 0xA5) {
            std::fprintf(stderr,
                         "Bitmap buffer overflow at padding byte %zu/%zu\n",
                         i, header->RequestedSize);
            std::abort();
        }
    }
    munmap(header->Mapping, header->MappingSize);
}
} // namespace
#endif

class BasicAllocator : public iTVPMemoryAllocator {
public:
    BasicAllocator() {
#if defined(__linux__)
        Guarded = std::getenv("KRKR_GUARD_BITMAP_ALLOC") != nullptr;
        TVPAddLog(Guarded ? TJS_W("(info) Use guarded mmap for Bitmap")
                          : TJS_W("(info) Use malloc for Bitmap"));
#else
        TVPAddLog(TJS_W("(info) Use malloc for Bitmap"));
#endif
    }
    void *allocate(size_t size) override {
#if defined(__linux__)
        if(Guarded) return AllocateGuardedBitmap(size);
#endif
        return malloc(size);
    }
    void free(void *mem) override {
#if defined(__linux__)
        if(Guarded) {
            FreeGuardedBitmap(mem);
            return;
        }
#endif
        ::free(mem);
    }
private:
#if defined(__linux__)
    bool Guarded = false;
#endif
};

#ifdef TVP_USE_MMAP_TEMP
class MmapAllocator : public iTVPMemoryAllocator {
public:
    MmapAllocator() { TVPAddLog(TJS_W("(info) Use mmap for Bitmap")); }
    void *allocate(size_t size) override { return TVPMmapAlloc(size); }
    void free(void *mem) override { TVPMmapFree(mem); }
};
#endif
#if 0
class GlobalAllocAllocator : public iTVPMemoryAllocator
{
public:
	GlobalAllocAllocator() {
		TVPAddLog( TJS_W("(info) Use GlobalAlloc allocater for Bitmap") );
	}
	void* allocate( size_t size ) { return GlobalAlloc(GMEM_FIXED,size); }
	void free( void* mem ) { GlobalFree((HGLOBAL)mem ); }
};
class HeapAllocAllocator : public iTVPMemoryAllocator
{
	static const DWORD HeapFlag = 0;

	HANDLE HeapHandle;
public:
	HeapAllocAllocator() : HeapHandle(nullptr) {
		tTJSVariant val;
		tjs_uint64 size = 0;
		if(TVPGetCommandLine(TJS_W("-bitmapheapsize"), &val)) {
			ttstr str(val);
			if(str == TJS_W("auto")) {
				size = 0;
			} else {
				size = (tjs_int64)val;
				if( size == 0 ) {
					HeapHandle = ::HeapCreate( HeapFlag, 0, 0 );
				}
				size *= 1024*1024;
			}
		}
		if( HeapHandle == nullptr ) {
			if( size == 0 ) {
				MEMORYSTATUSEX status = { sizeof(MEMORYSTATUSEX) };
				::GlobalMemoryStatusEx(&status);
				size = status.ullAvailVirtual;
				if( size > (512LL*1024*1024) ) {
					size -= (128LL*1024*1024);
				} else {
					size /= 2;
				}
				if( size > (512LL*1024*1024) ) {
					size = (512LL*1024*1024); // 512MB�ɐ���
				}
			}
			while( HeapHandle == nullptr && size > (1024*1024) ) {
				HeapHandle = ::HeapCreate( HeapFlag, (SIZE_T)size, 0 );
				if( HeapHandle == nullptr ) {
					if( size > (128LL*1024*1024) ) {
						size -= (128LL*1024*1024);
					} else {
						size /= 2;
					}
				}
			} 
		}

		if( HeapHandle ) {
			ULONG HeapInformation = 2;
			BOOL lfhenable = ::HeapSetInformation( HeapHandle, HeapCompatibilityInformation, &HeapInformation, sizeof(HeapInformation) );
		}
		TVPAddLog( TJS_W("(info) Use separate heap allocater for Bitmap") );
	}
	virtual ~HeapAllocAllocator() {
		if( HeapHandle ) ::HeapDestroy(HeapHandle);
		HeapHandle = nullptr;
	}
	void* allocate( size_t size ) {
		if( HeapHandle == nullptr ) return nullptr;
		void* result = ::HeapAlloc( HeapHandle, HeapFlag, size );
		if( result == nullptr ) {
			::HeapCompact( HeapHandle, HeapFlag );	// try compact
			result = ::HeapAlloc( HeapHandle, HeapFlag, size ); // retry
		}
		return result;
	}
	void free( void* mem ) {
		if( HeapHandle ) {
			BOOL ret = ::HeapFree( HeapHandle, HeapFlag, mem );
			::HeapCompact( HeapHandle, HeapFlag );
		}
	}
};
#endif

iTVPMemoryAllocator *tTVPBitmapBitsAlloc::Allocator = nullptr;
tTJSCriticalSection tTVPBitmapBitsAlloc::AllocCS;

void tTVPBitmapBitsAlloc::InitializeAllocator() {
    if(Allocator == nullptr) {
#if 0
		tTJSVariant val;
		if (TVPGetCommandLine(TJS_W("-bitmapallocator"), &val)) {
			ttstr str(val);
			if(str == TJS_W("globalalloc"))
				Allocator = new GlobalAllocAllocator();
			else if(str == TJS_W("separateheap"))
				Allocator = new HeapAllocAllocator();
			else    // malloc
#endif
#ifdef TVP_USE_MMAP_TEMP
        Allocator = new MmapAllocator();
#else
        Allocator = new BasicAllocator();
#endif
#if 0
		} else {
			Allocator = new GlobalAllocAllocator();
		}
#endif
    }
}
void tTVPBitmapBitsAlloc::FreeAllocator() {
    if(Allocator)
        delete Allocator;
    Allocator = nullptr;
}
static tTVPAtExit TVPUninitMessageLoad(TVP_ATEXIT_PRI_CLEANUP,
                                       tTVPBitmapBitsAlloc::FreeAllocator);

void *tTVPBitmapBitsAlloc::Alloc(tjs_uint size, tjs_uint width,
                                 tjs_uint height) {
    if(size == 0)
        return nullptr;
    tTJSCriticalSectionHolder Lock(AllocCS); // Lock

    InitializeAllocator();
    tjs_uint8 *ptrorg, *ptr;
    // Prefix must remain >= record+sentinel even after align-down (max -15).
    const tjs_uint prefix =
        32 + sizeof(tTVPLayerBitmapMemoryRecord);
    tjs_uint allocbytes = prefix + size + sizeof(tjs_uint32) * 2;

    ptrorg = (tjs_uint8 *)Allocator->allocate(allocbytes);
    if(!ptrorg)
        TVPThrowExceptionMessage(
            TVPCannotAllocateBitmapBits, TJS_W("at TVPAllocBitmapBits"),
            ttstr((tjs_int)allocbytes) + TJS_W("(") + ttstr((int)width) +
                TJS_W("x") + ttstr((int)height) + TJS_W(")"));
    // Align payload down to 16 bytes; prefix=32+record keeps record in-bounds.
    ptr = ptrorg + prefix;
    *reinterpret_cast<tTJSPointerSizedInteger *>(&ptr) >>= 4;
    *reinterpret_cast<tTJSPointerSizedInteger *>(&ptr) <<= 4;

    tTVPLayerBitmapMemoryRecord *record =
        (tTVPLayerBitmapMemoryRecord *)(ptr -
                                        sizeof(tTVPLayerBitmapMemoryRecord) -
                                        sizeof(tjs_uint32));

    // fill memory allocation record
    record->alloc_ptr = (void *)ptrorg;
    record->size = size;
    record->sentinel_backup1 = rand() + (rand() << 16);
    record->sentinel_backup2 = rand() + (rand() << 16);

    // set sentinel
    *(tjs_uint32 *)(ptr - sizeof(tjs_uint32)) = ~record->sentinel_backup1;
    *(tjs_uint32 *)(ptr + size) = ~record->sentinel_backup2;
    // Stored sentinels are nagated, to avoid that the sentinel
    // backups in tTVPLayerBitmapMemoryRecord becomes the same value
    // as the sentinels. This trick will make the detection of the
    // memory corruption easier. Because on some occasions, running
    // memory writing will write the same values at first sentinel and
    // the tTVPLayerBitmapMemoryRecord.

    // return buffer pointer
    return ptr;
}
void tTVPBitmapBitsAlloc::Free(void *ptr) {
    if(ptr) {
        tTJSCriticalSectionHolder Lock(AllocCS); // Lock

        // get memory allocation record pointer
        tjs_uint8 *bptr = (tjs_uint8 *)ptr;
        tTVPLayerBitmapMemoryRecord *record =
            (tTVPLayerBitmapMemoryRecord *)(bptr -
                                            sizeof(
                                                tTVPLayerBitmapMemoryRecord) -
                                            sizeof(tjs_uint32));

        // check sentinel
        if(~(*(tjs_uint32 *)(bptr - sizeof(tjs_uint32))) !=
           record->sentinel_backup1)
            TVPThrowExceptionMessage(
                TVPLayerBitmapBufferUnderrunDetectedCheckYourDrawingCode);
        if(~(*(tjs_uint32 *)(bptr + record->size)) != record->sentinel_backup2)
            TVPThrowExceptionMessage(
                TVPLayerBitmapBufferOverrunDetectedCheckYourDrawingCode);

        Allocator->free(record->alloc_ptr);
    }
}
