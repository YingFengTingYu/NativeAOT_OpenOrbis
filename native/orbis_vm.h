#ifndef ORBIS_VM_H
#define ORBIS_VM_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

#define ORBIS_VM_PAGE_SIZE 0x4000u

/* Sizes and addresses must cover whole, nonempty 16 KiB pages of one reservation.
 * Alignment may be zero (default page alignment) or a power of two.
 * Commit zeroes only new pages. Decommit retains the virtual address.
 * Release can return a subrange. The caller must quiesce users of pages being freed. */
void *orbis_vm_reserve(size_t size, size_t alignment);
bool orbis_vm_commit(void *base, size_t size);
bool orbis_vm_decommit(void *base, size_t size);
bool orbis_vm_release(void *base, size_t size);
size_t orbis_vm_committed(void);

#ifdef __cplusplus
}
#endif

#endif
