#pragma once
#include <errno.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>

// Values from CoreLib's Interop.Sys.LockType, independent of native fcntl.
enum { ReadRange = 0, WriteRange = 1, UnlockRange = 2 };

// Each descriptor owns a sorted, disjoint set of half-open intervals. The
// file registry mutex protects all lists and their owners for the whole call.
typedef struct FileRange {
    uint64_t start, end;
    int type;
    struct FileRange *next;
} FileRange;

static void release_ranges(FileRange **list)
{
    while (*list) {
        FileRange *old = *list;
        *list = old->next;
        free(old);
    }
}

static bool range_conflicts(const FileRange *range, uint64_t start, uint64_t end, int type)
{
    for (; range && range->start < end; range = range->next)
        if (start < range->end && (type == WriteRange || range->type == WriteRange))
            return true;
    return false;
}

static int replace_range(FileRange **list, uint64_t start, uint64_t end, int type)
{
    FileRange **at = list;
    while (*at && (*at)->end <= start) at = &(*at)->next;
    FileRange *first = *at;
    bool split = first && first->start < start && end < first->end;

    // An interval contained in one old range can split it into three. Make
    // every allocation before releasing any part of an existing lock.
    FileRange *added = NULL, *tail = NULL;
    if (type != UnlockRange && !(added = malloc(sizeof(*added)))) return ENOMEM;
    if (split && !(tail = malloc(sizeof(*tail)))) {
        free(added);
        return ENOMEM;
    }
    if (split) {
        *tail = (FileRange){ end, first->end, first->type, first->next };
        first->next = tail;
    }
    if (first && first->start < start) {
        first->end = start;
        at = &first->next;
    }
    while (*at && (*at)->end <= end) {
        FileRange *old = *at;
        *at = old->next;
        free(old);
    }
    if (*at && (*at)->start < end) (*at)->start = end;
    if (added) {
        *added = (FileRange){ start, end, type, *at };
        *at = added;
        // Repeated overlapping or adjacent Lock calls should not accumulate
        // one allocation per call.
        for (FileRange *p = *list; p && p->next; ) {
            FileRange *next = p->next;
            if (p->end == next->start && p->type == next->type) {
                p->end = next->end;
                p->next = next->next;
                free(next);
            } else {
                p = next;
            }
        }
    }
    return 0;
}
