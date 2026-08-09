#include <stdint.h>

#define ASAN_ATOMIC_EXPORT \
    __attribute__((visibility("default"), no_sanitize_address))

ASAN_ATOMIC_EXPORT uint8_t __aarch64_swp1_sync(uint8_t value, uint8_t* ptr) {
    return __atomic_exchange_n(ptr, value, __ATOMIC_SEQ_CST);
}

ASAN_ATOMIC_EXPORT uint32_t __aarch64_swp4_sync(uint32_t value,
                                                uint32_t* ptr) {
    return __atomic_exchange_n(ptr, value, __ATOMIC_SEQ_CST);
}

ASAN_ATOMIC_EXPORT uint64_t __aarch64_swp8_sync(uint64_t value,
                                                uint64_t* ptr) {
    return __atomic_exchange_n(ptr, value, __ATOMIC_SEQ_CST);
}

ASAN_ATOMIC_EXPORT uint32_t __aarch64_ldadd4_sync(uint32_t value,
                                                  uint32_t* ptr) {
    return __atomic_fetch_add(ptr, value, __ATOMIC_SEQ_CST);
}

ASAN_ATOMIC_EXPORT uint64_t __aarch64_ldadd8_sync(uint64_t value,
                                                  uint64_t* ptr) {
    return __atomic_fetch_add(ptr, value, __ATOMIC_SEQ_CST);
}

ASAN_ATOMIC_EXPORT uint8_t __aarch64_cas1_acq_rel(uint8_t expected,
                                                  uint8_t desired,
                                                  uint8_t* ptr) {
    __atomic_compare_exchange_n(ptr, &expected, desired, 0, __ATOMIC_ACQ_REL,
                                __ATOMIC_ACQUIRE);
    return expected;
}

ASAN_ATOMIC_EXPORT uint32_t __aarch64_cas4_acq_rel(uint32_t expected,
                                                   uint32_t desired,
                                                   uint32_t* ptr) {
    __atomic_compare_exchange_n(ptr, &expected, desired, 0, __ATOMIC_ACQ_REL,
                                __ATOMIC_ACQUIRE);
    return expected;
}

ASAN_ATOMIC_EXPORT uint64_t __aarch64_cas8_acq_rel(uint64_t expected,
                                                   uint64_t desired,
                                                   uint64_t* ptr) {
    __atomic_compare_exchange_n(ptr, &expected, desired, 0, __ATOMIC_ACQ_REL,
                                __ATOMIC_ACQUIRE);
    return expected;
}

ASAN_ATOMIC_EXPORT uint64_t __aarch64_cas8_sync(uint64_t expected,
                                                uint64_t desired,
                                                uint64_t* ptr) {
    __atomic_compare_exchange_n(ptr, &expected, desired, 0, __ATOMIC_SEQ_CST,
                                __ATOMIC_SEQ_CST);
    return expected;
}
