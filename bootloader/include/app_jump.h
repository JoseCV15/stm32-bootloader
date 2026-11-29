#ifndef APP_JUMP_H
#define APP_JUMP_H

#include <stdbool.h>

/**
 * @brief Transfers execution to the application.
 * 
 * @return false if the application is invalid
 *          Does not return if the jump succeeds.
*/
bool app_jump_to_application(void);
bool app_is_valid(void);

#endif /* APP_JUMP_H */