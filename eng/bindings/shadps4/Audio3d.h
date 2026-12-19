// Common subset of the two selectable shadPS4 Audio3d backends.
#include <stdint.h>

typedef struct OrbisAudio3dOpenParameters {
    uint64_t size_this;
    uint32_t granularity, rate, max_objects, queue_depth, buffer_mode, padding, num_beds;
} OrbisAudio3dOpenParameters;
typedef struct OrbisAudio3dAttribute {
    uint32_t attribute_id;
    void *value;
    uint64_t value_size;
} OrbisAudio3dAttribute;

int32_t sceAudio3dInitialize(int64_t reserved);
int32_t sceAudio3dGetDefaultOpenParameters(OrbisAudio3dOpenParameters *parameters);
int32_t sceAudio3dPortOpen(int32_t user, const OrbisAudio3dOpenParameters *parameters, uint32_t *port);
int32_t sceAudio3dPortCreate(uint32_t granularity, uint32_t rate, int64_t reserved, uint32_t *port);
int32_t sceAudio3dPortGetAttributesSupported(uint32_t port, uint32_t *attributes, uint32_t *count);
int32_t sceAudio3dPortGetQueueLevel(uint32_t port, uint32_t *level, uint32_t *available);
int32_t sceAudio3dObjectReserve(uint32_t port, uint32_t *objectId);
int32_t sceAudio3dObjectSetAttributes(uint32_t port, uint32_t objectId, uint64_t count,
                                      const OrbisAudio3dAttribute *attributes);
int32_t sceAudio3dObjectUnreserve(uint32_t port, uint32_t objectId);
int32_t sceAudio3dBedWrite(uint32_t port, uint32_t channels, uint32_t format, void *samples, uint32_t count);
int32_t sceAudio3dPortAdvance(uint32_t port);
int32_t sceAudio3dPortPush(uint32_t port, uint32_t blocking);
int32_t sceAudio3dPortFlush(uint32_t port);
int32_t sceAudio3dPortClose(uint32_t port);
int32_t sceAudio3dTerminate(void);
