// Use the same C parameter records as the OpenOrbis Init and GetResult calls.
#include <stddef.h>
#include <stdint.h>
#include <orbis/_types/ime_dialog.h>

typedef struct OrbisImePositionAndForm {
    uint32_t type;
    float posx, posy;
    uint32_t horizontalAlignment, verticalAlignment, width, height;
} OrbisImePositionAndForm;

int32_t sceImeDialogAbort(void);
int32_t sceImeDialogForceClose(void);
uint32_t sceImeDialogGetStatus(void);
int32_t sceImeDialogGetPanelPositionAndForm(OrbisImePositionAndForm *position);
int32_t sceImeDialogGetPanelSize(const OrbisImeDialogSetting *parameters, uint32_t *width, uint32_t *height);
int32_t sceImeDialogGetPanelSizeExtended(const OrbisImeDialogSetting *parameters,
                                        const OrbisImeSettingsExtended *extended, uint32_t *width, uint32_t *height);
int32_t sceImeDialogSetPanelPosition(int32_t x, int32_t y);
int32_t sceImeDialogTerm(void);
