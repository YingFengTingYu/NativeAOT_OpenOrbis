// Public shadPS4 command encoders. Command and register spans are supplied
// by the caller. Sizes passed to these encoders are 32-bit word counts.
#include <stdint.h>

int32_t sceGnmAddEqEvent(int64_t queue, uint64_t id, void *user);
int32_t sceGnmDeleteEqEvent(int64_t queue, uint64_t id);
int32_t sceGnmDispatchDirect(uint32_t *words, uint32_t count, uint32_t x, uint32_t y, uint32_t z, uint32_t flags);
int32_t sceGnmDispatchIndirect(uint32_t *words, uint32_t count, uint32_t offset, uint32_t flags);
int32_t sceGnmDispatchIndirectOnMec(uint32_t *words, uint32_t count, uintptr_t args, uint32_t modifier);
uint32_t sceGnmDispatchInitDefaultHardwareState(uint32_t *words, uint32_t count);
int32_t sceGnmDrawIndex(uint32_t *words, uint32_t count, uint32_t indices, uintptr_t address,
                        uint32_t flags, uint32_t type);
int32_t sceGnmDrawIndexIndirect(uint32_t *words, uint32_t count, uint32_t offset, uint32_t stage,
                                uint32_t vertexSgpr, uint32_t instanceSgpr, uint32_t flags);
int32_t sceGnmDrawIndexIndirectMulti(uint32_t *words, uint32_t count, uint32_t offset, uint32_t maximum,
                                     uint32_t stage, uint32_t vertexSgpr, uint32_t instanceSgpr, uint32_t flags);
int32_t sceGnmDrawIndexOffset(uint32_t *words, uint32_t count, uint32_t first, uint32_t indices, uint32_t flags);
int32_t sceGnmDrawIndirect(uint32_t *words, uint32_t count, uint32_t offset, uint32_t stage,
                           uint32_t vertexSgpr, uint32_t instanceSgpr, uint32_t flags);
int32_t sceGnmDrawIndirectMulti(uint32_t *words, uint32_t count, uint32_t offset, uint32_t maximum,
                                uint32_t stage, uint32_t vertexSgpr, uint32_t instanceSgpr, uint32_t flags);
uint32_t sceGnmDrawInitDefaultHardwareState(uint32_t *words, uint32_t count);
uint32_t sceGnmDrawInitDefaultHardwareState175(uint32_t *words, uint32_t count);
uint32_t sceGnmDrawInitDefaultHardwareState200(uint32_t *words, uint32_t count);
uint32_t sceGnmDrawInitToDefaultContextState(uint32_t *words, uint32_t count);
int32_t sceGnmInsertPopMarker(uint32_t *words, uint32_t count);
int32_t sceGnmInsertPushColorMarker(uint32_t *words, uint32_t count, const char *text, uint32_t color);
int32_t sceGnmInsertPushMarker(uint32_t *words, uint32_t count, const char *text);
int32_t sceGnmInsertSetMarker(uint32_t *words, uint32_t count, const char *text);
int32_t sceGnmInsertWaitFlipDone(uint32_t *words, uint32_t count, int32_t video, uint32_t index);
int32_t sceGnmResetVgtControl(uint32_t *words, uint32_t count);
int32_t sceGnmSetCsShader(uint32_t *words, uint32_t count, const uint32_t *registers);
int32_t sceGnmSetCsShaderWithModifier(uint32_t *words, uint32_t count, const uint32_t *registers, uint32_t modifier);
int32_t sceGnmSetEmbeddedPsShader(uint32_t *words, uint32_t count, uint32_t id, uint32_t modifier);
int32_t sceGnmSetEsShader(uint32_t *words, uint32_t count, const uint32_t *registers, uint32_t modifier);
int32_t sceGnmSetGsRingSizes(uint32_t esgs, uint32_t gsvs);
int32_t sceGnmSetGsShader(uint32_t *words, uint32_t count, const uint32_t *registers);
int32_t sceGnmSetHsShader(uint32_t *words, uint32_t count, const uint32_t *registers, uint32_t config);
int32_t sceGnmSetLsShader(uint32_t *words, uint32_t count, const uint32_t *registers, uint32_t modifier);
int32_t sceGnmSetVgtControl(uint32_t *words, uint32_t count, uint32_t groupSizeMinusOne, uint32_t partial, uint32_t eop);
int32_t sceGnmUpdateGsShader(uint32_t *words, uint32_t count, const uint32_t *registers);
int32_t sceGnmUpdateHsShader(uint32_t *words, uint32_t count, const uint32_t *registers, uint32_t config);
int32_t sceGnmUpdatePsShader(uint32_t *words, uint32_t count, const uint32_t *registers);
int32_t sceGnmUpdatePsShader350(uint32_t *words, uint32_t count, const uint32_t *registers);
int32_t sceGnmUpdateVsShader(uint32_t *words, uint32_t count, const uint32_t *registers, uint32_t modifier);
