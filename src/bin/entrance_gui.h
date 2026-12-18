#ifndef ENTRANCE_GUI_H_
#define ENTRANCE_GUI_H_

#define ENTRANCE_GUI_GET(edj, name) edje_object_part_external_object_get(elm_layout_edje_get(edj), name)

int entrance_gui_init(const char *theme);
void entrance_gui_shutdown(void);
Evas_Object *entrance_gui_theme_get (Evas_Object *win, const char *group);
void entrance_gui_actions_set(Eina_List *actions);
void entrance_gui_logins_set(Eina_List *logins);
const Eina_List *entrance_gui_logins_get(void);
const Entrance_Login* entrance_gui_login_get(const char* login);
void entrance_gui_xsessions_set(Eina_List *xsessions);
const Eina_List *entrance_gui_xsessions_get(void);
void entrance_gui_config_set(const Entrance_Config_Gui_Event *config);
Eina_List *entrance_gui_stringlist_get(const char *str);
Eina_Bool entrance_gui_require_password_get(void);
const char *entrance_gui_theme_path_get(void);
void entrance_gui_pools_set(const Entrance_Pools *pool);

#endif /* ENTRANCE_GUI_H_ */
