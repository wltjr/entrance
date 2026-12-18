#ifndef ENTRANCE_KEYBOARD_H_
#define ENTRANCE_KEYBOARD_H_

/**
 * @brief Initializes keyboard from config, controls caps lock and num lock
 */
void entrance_keyboard_init();

/**
 * @brief Apply caps and num lock for a desktop session
 *
 * Sets the locks once the session process exists, then once more after
 * the session has had time to load its own keymap.
 */
void entrance_keyboard_sync();

#endif /* ENTRANCE_KEYBOARD_H_ */
