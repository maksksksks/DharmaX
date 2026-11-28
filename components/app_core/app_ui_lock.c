#include "app_ui_lock.h"
#include <stddef.h>

static bool (*s_lock)(int) = NULL;
static void (*s_unlock)(void) = NULL;

void app_ui_lock_set(bool (*lock)(int timeout_ms), void (*unlock)(void))
{
    s_lock = lock;
    s_unlock = unlock;
}

bool app_ui_lock(int timeout_ms)
{
    return s_lock ? s_lock(timeout_ms) : true;
}

void app_ui_unlock(void)
{
    if (s_unlock) s_unlock();
}
