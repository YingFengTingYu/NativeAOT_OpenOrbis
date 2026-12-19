// ABI only. No microphone capture is performed during validation.
#include <stdint.h>
int32_t sceAudioInOpen(int32_t user, uint32_t type, uint32_t index, uint32_t frames, uint32_t rate, uint32_t options);
int32_t sceAudioInHqOpen(int32_t user, uint32_t type, uint32_t index, uint32_t frames, uint32_t rate, uint32_t options);
int32_t sceAudioInGetSilentState(int32_t handle);
int32_t sceAudioInInput(int32_t handle, void *buffer);
int32_t sceAudioInClose(int32_t handle);
