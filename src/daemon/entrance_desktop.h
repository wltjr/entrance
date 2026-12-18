#ifndef ENTRANCE_DESKTOP_H_
#define ENTRANCE_DESKTOP_H_

/**
 * @brief Scan X11 and Wayland desktop files into the shared desktop list
 */
void entrance_desktop_init(void);

/**
 * @brief Scan one directory of desktop files into the shared desktop list
 *
 * @param dir directory of desktop files, or NULL
 */
void entrance_desktop_scan(const char *dir);

/**
 * @brief Free the desktop list
 */
void entrance_desktop_shutdown(void);

/**
 * @brief Desktop sessions found by entrance_desktop_init
 *
 * @return Eina_List of Entrance_Xsession, or NULL when none were found
 */
Eina_List *entrance_desktop_list_get(void);

/**
 * @brief Whether the named desktop is a Wayland session
 *
 * @param session desktop name
 *
 * @return EINA_TRUE when that desktop was scanned from wayland-sessions
 */
Eina_Bool entrance_desktop_is_wayland(const char *session);

/**
 * @brief Command used to start a desktop, or a user xinit fallback
 *
 * @param path user home directory, used for .xinitrc and .Xsession
 * @param session desktop name, or NULL to skip the desktop list
 *
 * @return command string, or NULL when nothing can be launched
 */
const char *entrance_desktop_command_get(const char *path, const char *session);

#endif /* ENTRANCE_DESKTOP_H_ */
