#include <sdkconfig.h>

// Override Arduino's weak C hook. initArduino() must not validate the trial
// image before setup and the 30-second health check in loop().
#if CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE
extern "C" bool verifyRollbackLater() { return true; }
#endif
