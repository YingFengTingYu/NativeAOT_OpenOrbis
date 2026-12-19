#include <stdint.h>
int32_t sceSaveDataDialogInitialize(void);
uint32_t sceSaveDataDialogGetStatus(void);
uint32_t sceSaveDataDialogUpdateStatus(void);
int32_t sceSaveDataDialogProgressBarInc(uint32_t target, uint32_t step);
int32_t sceSaveDataDialogProgressBarSetValue(uint32_t target, uint32_t value);
int32_t sceSaveDataDialogClose(void);
int32_t sceSaveDataDialogTerminate(void);
