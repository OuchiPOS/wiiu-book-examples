use core::alloc::{GlobalAlloc, Layout};
use core::ffi::c_void;

unsafe extern "C" {
    fn memalign(alignment: usize, size: usize) -> *mut c_void;
    fn free(ptr: *mut c_void);
}

struct WiiUAllocator;

// newlib's memalign honors the requested alignment and pairs with free.
unsafe impl GlobalAlloc for WiiUAllocator {
    unsafe fn alloc(&self, layout: Layout) -> *mut u8 {
        unsafe { memalign(layout.align().max(size_of::<usize>()), layout.size()).cast() }
    }

    unsafe fn dealloc(&self, ptr: *mut u8, _: Layout) {
        unsafe { free(ptr.cast()) }
    }
}

#[global_allocator]
static ALLOCATOR: WiiUAllocator = WiiUAllocator;
