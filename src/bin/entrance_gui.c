#include <time.h>
#include <langinfo.h>
#include <locale.h>
#include <string.h>
#include <sys/utsname.h>

#include <Ecore.h>
#include <Ecore_X.h>

#include "entrance_client.h"
#include "entrance_edje.h"

enum {
     ENTRANCE_CONF_NONE = 0,
     ENTRANCE_CONF_WALLPAPER = (1 << 0),
     ENTRANCE_CONF_REQ_PASSWD = (1 << 1),
     ENTRANCE_CONF_SHOWLOGIN = (1 << 2),
     ENTRANCE_CONF_VKBD = (1 << 3),
     ENTRANCE_CONF_AUTOSELECT = (1 << 4)
};

typedef struct Entrance_Gui_
{
   Evas_Object *win;
   Evas_Object *clock;
   Ecore_Timer *time_timer;
   Eina_List *screens;
   Eina_List *xsessions;
   Eina_List *users;
   Eina_List *actions;
   Eina_List *background_pool;
   Eina_List *icon_pool;
   Eina_List *theme_icon_pool;
   const char *theme;
   struct
     {
        const char *path;
        const char *group;
     } bg;
   struct
     {
        const char *path;
        const char *group;
        Eina_Bool random;
     } conf_bg;
   unsigned char changed;
   Eina_Bool req_passwd : 1;
   Eina_Bool showlogin : 1;
   Eina_Bool vkbd_enabled : 1;
   Eina_Bool autoselect_last_user : 1;

} Entrance_Gui;

typedef struct Entrance_Screen_
{
   Evas_Object *edj;
   Evas_Object *background;
   Evas_Object *transition;
   Evas_Object *login;
} Entrance_Screen;

static char *_entrance_gui_action_text_get(void *data,
                                           Evas_Object *obj EINA_UNUSED,
                                           const char *part EINA_UNUSED);
static char *_entrance_gui_user_text_get(void *data,
                                         Evas_Object *obj EINA_UNUSED,
                                         const char *part);
static const char *_entrance_gui_action_label_get(const char *label);
static const char *_entrance_gui_background_random_get(const char *username);
static Evas_Object *_entrance_gui_background_obj_get(Evas_Object *par,
                                                     const char *path,
                                                     const char *group);
static Evas_Object *_entrance_gui_user_icon_random_get(Evas_Object *obj,
                                                       const char *username);
static Evas_Object *_entrance_gui_user_content_get(void *data EINA_UNUSED,
                                                   Evas_Object *obj,
                                                   const char *part);
static Eina_List* _entrance_gui_string_to_entrance_image(Eina_List *src,
                                                         const char *stdfile);
static Eina_List* _entrance_gui_theme_icons_cache_fill(Evas_Object *obj,
                                                       const char *themename);
static void _entrance_gui_actions_populate();
static void _entrance_gui_action_clicked_cb(void *data EINA_UNUSED,
                                            Evas_Object *obj EINA_UNUSED,
                                            void *event_info);
static void _entrance_gui_image_list_del(Eina_List *images);
static void _entrance_gui_time_update(Evas_Object *layout);
static Eina_Bool _entrance_gui_time_update_cb(void *data);
static void _entrance_gui_login_form(Entrance_Screen *screen, Evas_Object *obj);
static void _entrance_gui_update(void);
static void _entrance_gui_users_populate(void);
static void _entrance_gui_user_sel_cb(void *data,
                                      Evas_Object *obj EINA_UNUSED,
                                      void *event_info);

static Entrance_Gui *_gui;

int
entrance_gui_init(const char *theme)
{

   Ecore_X_Window xw;
   int i;
   int j;
   int x;
   int y;
   int w;
   int h;
   int hh = 0;
   int ww = 0;

   PT("Gui init: %s", theme);
   _gui = calloc(1, sizeof(Entrance_Gui));
   _gui->theme = eina_stringshare_add(theme);
   _gui->autoselect_last_user = EINA_TRUE; /* Default to enabled */

   i = ecore_x_xinerama_screen_count_get();
   if (i < 1) i = 1;
   _gui->win = elm_win_add(NULL, "main", ELM_WIN_BASIC);
   elm_win_fullscreen_set(_gui->win, EINA_TRUE);
   elm_win_title_set(_gui->win, PACKAGE);
   for(j = 0; j < i; ++j)
     {
        Entrance_Screen *screen;
        Evas_Object *o;

        screen = calloc(1, sizeof(Entrance_Screen));

        /* layout */
         o = entrance_gui_theme_get(_gui->win, ENTRANCE_EDJE_GROUP_WALLPAPER);
         screen->transition = o;
         /* login form on primary screen only */
         if(j == 0)
            _entrance_gui_login_form(screen, o);
         if(!screen)
            continue;
         evas_object_show(screen->transition);
         /* Add screen to list for all monitors (not just primary) */
         _gui->screens = eina_list_append(_gui->screens, screen);
         ecore_x_xinerama_screen_geometry_get(j, &x, &y, &w, &h);
         evas_object_move(screen->transition, x, y);
         evas_object_resize(screen->transition, w, h);
         if ((x + w) > ww) ww = x + w;
         if ((y + h) > hh) hh = y + h;
     }
   _gui->theme_icon_pool =
      _entrance_gui_theme_icons_cache_fill(_gui->win, _gui->theme);
   _entrance_gui_update();
   xw = elm_win_xwindow_get(_gui->win);
   ecore_x_window_move(xw, 0, 0);
   ecore_x_event_mask_set(ecore_x_window_root_get(xw),
                          ECORE_X_EVENT_MASK_WINDOW_PROPERTY);
   evas_object_resize(_gui->win, ww, hh);
   evas_object_show(_gui->win);
   /* tricky situation. we are not normally running with a wm and thus
    * have to set focus to our window so things work right */
   Ecore_Evas *ee = ecore_evas_ecore_evas_get(evas_object_evas_get(_gui->win));
   ecore_evas_override_set(ee,EINA_TRUE);
   ecore_evas_focus_set(ee, 1);
   /* Let Elementary manage cursor theme and widget-specific cursors
    * Do not set global cursors as this interferes with text input cursors */
   return j;
}

static void
_entrance_gui_image_list_del(Eina_List *images)
{
   Entrance_Image *img;

    EINA_LIST_FREE(images, img)
    {
        eina_stringshare_del(img->path);
        eina_stringshare_del(img->group);

        free(img);
    }
}

static void
_entrance_gui_time_update(Evas_Object *layout)
{
   time_t t;
   struct tm local_tm;
   struct tm tm;
   char date[128];
   const char *fmt;

   if (!layout)
     return;

   t = time(NULL);
   tm = *localtime_r(&t, &local_tm);

   /* Let the theme choose the date format. "%x" is the locale's preferred
    * short representation and avoids clipping for long month names. */
   fmt = edje_object_data_get(elm_layout_edje_get(layout), "date_format");
   if (!fmt || !*fmt)
     fmt = "%x";
   if (strftime(date, sizeof(date), fmt, &tm) == 0)
     snprintf(date, sizeof(date), "%04d-%02d-%02d",
              tm.tm_year + 1900, tm.tm_mon + 1, tm.tm_mday);
   elm_object_part_text_set(layout, ENTRANCE_EDJE_PART_DATE, date);

   /* elm_clock has its own tick, but set the time here as well so the
    * displayed time and date always come from the same sample. */
   if (_gui && _gui->clock)
     elm_clock_time_set(_gui->clock, tm.tm_hour, tm.tm_min, tm.tm_sec);
}

static Eina_Bool
_entrance_gui_time_update_cb(void *data)
{
   _entrance_gui_time_update(data);
   return ECORE_CALLBACK_RENEW;
}

static void
_entrance_gui_login_form(Entrance_Screen *screen, Evas_Object *obj)
{
    Evas_Object *o;
    Evas_Object *ol;
    char version[64];
    struct utsname uname_str;
    const char *logo_path;

    ol = entrance_gui_theme_get(_gui->win, ENTRANCE_EDJE_GROUP_ENTRANCE);
    screen->edj = ol;
    elm_object_part_content_set(obj, ENTRANCE_EDJE_PART_SCREEN, ol);

    /* clock */
    o = elm_clock_add(ol);
    {
       Eina_Bool show_am_pm = EINA_TRUE;
       const char *lc_time = setlocale(LC_TIME, NULL);
       const char *tfmt = nl_langinfo(T_FMT);
       if (lc_time && (!strcmp(lc_time, "C") || !strcmp(lc_time, "POSIX")))
         {
            show_am_pm = EINA_TRUE; /* keep historical default */
         }
       else if (tfmt)
         {
            if (strstr(tfmt, "%H"))
               show_am_pm = EINA_FALSE; /* locale uses 24-hour time */
            else if (strstr(tfmt, "%I"))
               show_am_pm = EINA_TRUE;  /* locale uses 12-hour time */
            else
              {
                 char ampm[16];
                 struct tm t24;
                 memset(&t24, 0, sizeof(t24));
                 t24.tm_hour = 13;
                 ampm[0] = '\0';
                 if (strftime(ampm, sizeof(ampm), "%p", &t24) > 0 && ampm[0] != '\0')
                    show_am_pm = EINA_TRUE;
                 else
                    show_am_pm = EINA_FALSE;
              }
         }
       elm_clock_show_am_pm_set(o, show_am_pm);
    }
    elm_object_part_content_set(ol, ENTRANCE_EDJE_PART_CLOCK, o);
    _gui->clock = o;

    /* date + clock, refreshed every minute so midnight/day changes are
     * reflected without restarting the greeter. */
    _entrance_gui_time_update(ol);
    _gui->time_timer = ecore_timer_add(60.0, _entrance_gui_time_update_cb, ol);

    /* uname */
    if(uname(&uname_str)==0)
    {
        char uname_value[1024];
        snprintf(uname_value,
                1024,
                "%s %s %s %s",
                uname_str.sysname,
                uname_str.nodename,
                uname_str.release,
                uname_str.machine);
        elm_object_part_text_set (ol, ENTRANCE_EDJE_PART_UNAME, uname_value);
    }

    /* version */
    snprintf(version, sizeof(version), "v%s", VERSION);
    elm_object_part_text_set (ol, ENTRANCE_EDJE_PART_VERSION, version);

    /* distro logo */
    entrance_system_init();
    logo_path = entrance_system_logo_get();
    if (logo_path)
    {
        Evas_Object *logo = elm_icon_add(ol);
        if (logo)
        {
            elm_image_file_set(logo, logo_path, NULL);
            elm_image_resizable_set(logo, EINA_TRUE, EINA_TRUE);
            elm_image_aspect_fixed_set(logo, EINA_TRUE);
            evas_object_size_hint_weight_set(logo, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
            evas_object_size_hint_align_set(logo, EVAS_HINT_FILL, EVAS_HINT_FILL);
            evas_object_show(logo);
            elm_object_part_content_set(ol, ENTRANCE_EDJE_PART_ICON, logo);
            PT("Distro logo: %s (%s)", entrance_system_distro_get(), logo_path);
        }
    }
    entrance_system_shutdown();

    o = entrance_login_add(ol, screen);
    if (!o)
    {
        /* Failed to create login, cleanup screen */
        if (_gui->time_timer)
          {
             ecore_timer_del(_gui->time_timer);
             _gui->time_timer = NULL;
          }
        _gui->clock = NULL;
        evas_object_del(screen->transition);
        evas_object_del(screen->edj);
        free(screen);
        screen = NULL;
        return;
    }
    screen->login = o;
    elm_object_part_content_set(ol, ENTRANCE_EDJE_PART_LOGIN, o);
    evas_object_show(screen->login);
    evas_object_show(screen->edj);
}

void
entrance_gui_shutdown(void)
{
   Entrance_Screen *screen;
   const Entrance_Xsession *xsession;

   PT("Gui shutdown");
   if (!_gui)
      return;

    if (_gui->time_timer)
      {
         ecore_timer_del(_gui->time_timer);
         _gui->time_timer = NULL;
      }
    _gui->clock = NULL;

    evas_object_del(_gui->win);
    EINA_LIST_FREE(_gui->screens, screen)
    {
        free(screen);
    }
    eina_stringshare_del(_gui->theme);
    EINA_LIST_FREE(_gui->xsessions, xsession)
    {
        eina_stringshare_del(xsession->name);
        eina_stringshare_del(xsession->command);
        eina_stringshare_del(xsession->icon);
    }

    // free image pools
    _entrance_gui_image_list_del(_gui->background_pool);
    _entrance_gui_image_list_del(_gui->icon_pool);
    _entrance_gui_image_list_del(_gui->theme_icon_pool);

    free(_gui);
}

static Eina_List*
_entrance_gui_string_to_entrance_image(Eina_List *src, const char *stdfile)
{
   // If stdfile is NULL we will set the src string to file, if not we will set the stdfile. And the src as group.
   Eina_List *result = NULL;
   char *src_str;

   EINA_LIST_FREE(src, src_str)
     {
        Entrance_Image *img;

        img = calloc(1, sizeof(Entrance_Image));
        if (stdfile)
          {
            char path[PATH_MAX];

            snprintf(path, PATH_MAX, "entrance/user/%s", src_str);
            img->group = eina_stringshare_add(path);
            eina_stringshare_del(src_str);
            img->path = eina_stringshare_add(stdfile);
          }
        else
          {
            if (!src_str || !src_str[0])
              {
                 /* Invalid image, cleanup */
                 free(img);
                 continue;
              }
            img->path = src_str;
          }
        result = eina_list_append(result,img);
     }
   return result;
}

static Eina_List*
_entrance_gui_theme_icons_cache_fill(Evas_Object *obj, const char *themename)
{
   Evas_Object *edje;
   const Evas_Object *o;
   char buf[PATH_MAX];
   Eina_List *icons = NULL;

   edje = elm_layout_add(obj);
   snprintf(buf, sizeof(buf),
            PACKAGE_DATA_DIR"/themes/%s.edj", themename);
   if (!elm_layout_file_set(edje, buf, ENTRANCE_EDJE_GROUP_USER))
     return NULL; //Can we get to this point ??
   o = elm_layout_edje_get(edje);
   if (!o) return NULL;
   icons = entrance_gui_stringlist_get(edje_object_data_get(o, "items"));
   evas_object_del(edje);
   return _entrance_gui_string_to_entrance_image(icons, buf);
}

Evas_Object *
entrance_gui_theme_get (Evas_Object *win, const char *group)
{
   Evas_Object *edje;

   edje = elm_layout_add(win);
   if (_gui->theme)
     {
        char buf[PATH_MAX];
        snprintf(buf, sizeof(buf),
                 PACKAGE_DATA_DIR"/themes/%s.edj", _gui->theme);
        if (!elm_layout_file_set(edje, buf, group))
          {
             PT("Can't load %s theme fallback to default", _gui->theme);
             elm_layout_file_set(edje, PACKAGE_DATA_DIR"/themes/default.edj",
                                 group);
          }
     }
   else
     elm_layout_file_set(edje, PACKAGE_DATA_DIR"/themes/default.edj", group);
   return edje;
}

Eina_List *
entrance_gui_stringlist_get(const char *str)
{
   const char *b = NULL;
   const char *s = NULL;
   Eina_List *list = NULL;

   if (!str) return NULL;
   b = str;
   s = str;
   for (; 1; s++)
     {
        if ((*s == ' ') || (!*s))
          {
             size_t len = s - b;
             char *t = calloc(len + 1, sizeof(char));
             if (t)
               {
                  memcpy(t, b, len);
                  t[len] = 0;
                  list = eina_list_append(list, eina_stringshare_add(t));
                  free(t);
               }
             b = s + 1;
          }
        if (!*s) break;
     }
   return list;
}

void
entrance_gui_actions_set(Eina_List *actions)
{
   if (!actions) return;
   PT("Actions set");
   _gui->actions = actions;
   _entrance_gui_actions_populate();
}

static void
_entrance_gui_users_populate(void)
{
   Entrance_Screen *screen;
   Eina_List *l;
   Evas_Object *ol;
   Entrance_Fill *ef;
   const char *style;
   const Entrance_Login *first_user = NULL;

   screen = eina_list_data_get(_gui->screens);

   style = edje_object_data_get(elm_layout_edje_get(screen->edj), "item_style_users");

   if (!style)
     style = "default";

   PT("Add users list, using item style: %s", style);
   ef = entrance_fill_new(style,
                          _entrance_gui_user_text_get,
                          _entrance_gui_user_content_get);

   /* Get first user (which is the last logged-in from history) */
   first_user = eina_list_data_get(_gui->users);

   EINA_LIST_FOREACH(_gui->screens, l, screen)
     {
        ol = ENTRANCE_GUI_GET(screen->edj, ENTRANCE_EDJE_PART_USERS);
        if (!ol) continue;
        entrance_fill(ol, ef, _gui->users, NULL,
                      _entrance_gui_user_sel_cb, screen->login);
        elm_object_signal_emit(screen->edj,
                               ENTRANCE_EDJE_SIGNAL_USERS_ENABLED, "");

        /* Auto-select and pre-fill first user (last logged-in) if enabled */
        if (first_user && _gui->autoselect_last_user)
          {
             PT("Auto-selecting user: %s", first_user->login);
             entrance_login_login_set(screen->login, first_user->login);
             /* Bring first item into view and select it */
             Elm_Object_Item *it = elm_gengrid_first_item_get(ol);
             if (it)
               {
                  elm_gengrid_item_selected_set(it, EINA_TRUE);
                  elm_gengrid_item_bring_in(it, ELM_GENGRID_ITEM_SCROLLTO_IN);
               }
          }
        else if (!_gui->autoselect_last_user)
          {
             PT("Auto-select disabled by configuration");
          }
     }
   entrance_fill_del(ef);
}

void
entrance_gui_users_set(Eina_List *users)
{
   _gui->users = users;
   _entrance_gui_users_populate();
}

const Eina_List *
entrance_gui_users_get(void)
{
   return _gui->users;
}

const Entrance_Login*
entrance_gui_user_get(const char* name)
{
   const Entrance_Login *el;
   Eina_List *l;
   EINA_LIST_FOREACH(_gui->users, l, el)
     {
       if(!strcmp(name, el->login))
         {
            return el;
         }
     }
   return NULL;
}

void
entrance_gui_xsessions_set(Eina_List *xsessions)
{
   Entrance_Screen *screen;
   Eina_List *l;

   EINA_LIST_FOREACH(_gui->screens, l, screen)
     {
        entrance_login_xsessions_populate(screen->login, xsessions);
     }
   _gui->xsessions = xsessions;
}

const Eina_List *
entrance_gui_xsessions_get(void)
{
   return _gui->xsessions;
}

void
entrance_gui_conf_set(const Entrance_Conf_Gui_Event *conf)
{
   if (_gui->bg.path != conf->bg.path &&
       (conf->bg.path) && (*conf->bg.path))
     {
        eina_stringshare_replace(&_gui->bg.path, conf->bg.path);
        _gui->changed &= ENTRANCE_CONF_WALLPAPER;
        _gui->conf_bg.path = conf->bg.path;
     }
   if (_gui->bg.group != conf->bg.group && 
       (conf->bg.group) && (*conf->bg.group))
     {
        eina_stringshare_replace(&_gui->bg.group, conf->bg.group);
        _gui->changed &= ENTRANCE_CONF_WALLPAPER;
        _gui->conf_bg.group = conf->bg.group;
     }
   if (_gui->conf_bg.random != conf->bg.random)
     {
        _gui->conf_bg.random = conf->bg.random;
        _gui->changed &= ENTRANCE_CONF_WALLPAPER;
     }
   if (_gui->req_passwd != conf->req_passwd)
     {
        _gui->req_passwd = conf->req_passwd;
        _gui->changed &= ENTRANCE_CONF_REQ_PASSWD;
     }
   if (_gui->showlogin != conf->showlogin)
     {
        _gui->showlogin = conf->showlogin;
        _gui->changed &= ENTRANCE_CONF_SHOWLOGIN;
        // not the best location but better than in _entrance_gui_update
        if(_gui->showlogin)
        {
            Entrance_Screen *screen = (Entrance_Screen *)_gui->screens->data;
            elm_object_signal_emit(screen->login,
                                   ENTRANCE_EDJE_SIGNAL_LOGIN_SHOW, "");
        }
     }
   if (_gui->vkbd_enabled != conf->vkbd_enabled)
     {
        _gui->vkbd_enabled = conf->vkbd_enabled;
        _gui->changed &= ENTRANCE_CONF_VKBD;
     }
   if (_gui->autoselect_last_user != conf->autoselect_last_user)
     {
        _gui->autoselect_last_user = conf->autoselect_last_user;
        _gui->changed &= ENTRANCE_CONF_AUTOSELECT;
     }
   _gui->changed = ~ENTRANCE_CONF_NONE;
   _entrance_gui_update();
}

void
entrance_gui_pools_set(const Entrance_Pools *pool)
{
    _entrance_gui_image_list_del(_gui->background_pool);
    _gui->background_pool = pool->background_pool;

    _entrance_gui_image_list_del(_gui->icon_pool);
    _gui->icon_pool = pool->icon_pool;
}

const char *
entrance_gui_theme_path_get(void)
{
   char buf[PATH_MAX];
   snprintf(buf, sizeof(buf),
            PACKAGE_DATA_DIR"/themes/%s.edj", _gui->theme);
   return eina_stringshare_add(buf);
}

Eina_Bool
entrance_gui_req_passwd_get(void)
{
   return _gui->req_passwd;
}

Eina_Bool
entrance_gui_vkbd_enabled_get(void)
{
   return _gui->vkbd_enabled;
}

static Evas_Object *
_entrance_gui_background_obj_get(Evas_Object *par,
                                 const char *path,
                                 const char *group)
{
  Evas_Object *bg = NULL;
  if (path)
    {
      bg = elm_bg_add(par);
      elm_bg_file_set(bg, path, group);
    }
  return bg;
}

static void
_entrance_gui_update(void)
{
   Eina_List *l;
   Entrance_Screen *screen;

    Evas_Object *bg = NULL;
    if (_gui->changed & ENTRANCE_CONF_WALLPAPER)
    {
        EINA_LIST_FOREACH(_gui->screens, l, screen)
        {
             bg = _entrance_gui_background_obj_get(screen->transition,
                                                   _gui->bg.path,
                                                   _gui->bg.group);
             if (!bg)
               {
                  const char *path = PACKAGE_DATA_DIR"/../elementary/themes/default.edj";
                  const char *group = "e/desktop/background";
                  bg = elm_layout_add(screen->transition);
                  elm_layout_file_set(bg,path,group);
                  eina_stringshare_replace(&_gui->bg.path, path);
                  eina_stringshare_replace(&_gui->bg.group, group);
               }
             PT("Set background %s - %s", _gui->bg.path, _gui->bg.group);
             elm_object_part_content_set(screen->transition,
                                         ENTRANCE_EDJE_PART_WALLPAPER, bg);
             evas_object_del(screen->background);
             screen->background = bg;
          }
     }
   _gui->changed = 0;
}

static const char *
_entrance_gui_background_random_get(const char *username)
{
    unsigned int max = 0;
    unsigned int rnd = 0;
    unsigned int user_backgrounds_count = 0;
    unsigned int sys_backgrounds_count = 0;
    const Entrance_Image *img = NULL;
    const Entrance_Login *el = NULL;
    const Eina_List *sys_backgrounds = NULL;
    const Eina_List *user_backgrounds = NULL;

    if (username)
    {
        el = entrance_gui_user_get(username);
        if (el)
        {
            user_backgrounds = el->background_pool;
            user_backgrounds_count = eina_list_count(user_backgrounds);
        }
    }
    sys_backgrounds = _gui->background_pool;
    sys_backgrounds_count = eina_list_count(sys_backgrounds);

    max = user_backgrounds_count + sys_backgrounds_count;
    // prevent division by zero
    if (!max)
        return NULL;

    rnd = rand() % max;
    if (el && rnd < user_backgrounds_count)
        img = eina_list_nth(user_backgrounds, rnd);
    else if (rnd >= user_backgrounds_count && rnd < max)
        img = eina_list_nth(sys_backgrounds, (rnd - user_backgrounds_count));

    return img->path;
}

///////////////////////////////////////////////////
///////////////// USER ////////////////////////////
///////////////////////////////////////////////////


static Evas_Object*
_entrance_gui_user_icon_random_get(Evas_Object *obj, const char *username)
{
   unsigned int max = 0;
   unsigned int rnd = 0;
   unsigned int user_icons_count = 0;
   unsigned int sys_icons_count = 0;
   Evas_Object *o = NULL;
   const Entrance_Image *img;
   const Entrance_Login *el;
   const Eina_List *user_icons = NULL;

   o = elm_icon_add(obj);
   el = entrance_gui_user_get(username);
   if (el)
   {
       user_icons = el->icon_pool;
       user_icons_count = eina_list_count(user_icons);
   }
   sys_icons_count = eina_list_count(_gui->icon_pool);

   max = user_icons_count + sys_icons_count + eina_list_count(_gui->theme_icon_pool);
   // prevent division by zero
   if(max > 0)
       rnd = rand() % max;
   if (el && rnd < user_icons_count)
     {
        img = eina_list_nth(user_icons, rnd);
        elm_image_file_set(o, img->path, NULL);
     }
   else if((rnd >= user_icons_count) &&
           (rnd < (user_icons_count + sys_icons_count)))
     {
        img = eina_list_nth(_gui->icon_pool, (rnd - user_icons_count));
        elm_image_file_set(o, img->path, NULL);
     }
   else
     {
        img = eina_list_nth(_gui->theme_icon_pool,
                            (rnd - (user_icons_count + sys_icons_count)));
        elm_image_file_set(o, img->path, img->group);
     }
   return o;
}

static void
_entrance_gui_user_sel_cb(void *data,
                          Evas_Object *obj EINA_UNUSED,
                          void *event_info)
{
   const char *path;
   const char *group;
   const Entrance_Login *eu;
   eu = elm_object_item_data_get(event_info);
   entrance_login_login_set(data, eu->login);

    path = eu->bg.path;
    if(!path)
    {
        if(_gui->conf_bg.random)
            path = _entrance_gui_background_random_get(eu->login);
        if(!path && _gui->conf_bg.path)
            path = _gui->conf_bg.path;
    }
    eina_stringshare_replace(&_gui->bg.path, path);
    _gui->bg.path = path;

    group = eu->bg.group;
    if(!group && (_gui->conf_bg.group))
        group = _gui->conf_bg.group;
    eina_stringshare_replace(&_gui->bg.group, group);
    _gui->bg.group = group;

    _gui->changed &= ENTRANCE_CONF_WALLPAPER;
    _gui->changed = ~ENTRANCE_CONF_NONE;
    _entrance_gui_update();
}


static char *
_entrance_gui_user_text_get(void *data,
                            Evas_Object *obj EINA_UNUSED,
                            const char *part)
{
   const Entrance_Login *eu;
   eu = data;
   if (part && !strcmp(part, "elm.text.sub"))
     if (eu->session)
       return strdup(eu->session);
     else
       return NULL;
   else
     return strdup(eu->login);
}

static Evas_Object *
_entrance_gui_user_content_get(void *data EINA_UNUSED,
                               Evas_Object *obj,
                               const char *part)
{
   Evas_Object *ic = NULL;
   Entrance_Login *eu;

   eu = data;
   if (eu && !strcmp(part, "elm.swallow.icon"))
     {
        Evas_Object *o;

        ic = entrance_gui_theme_get(obj, ENTRANCE_EDJE_GROUP_USER);
        if ((!eu->image.path) && (!eu->image.group))
          {
             o = _entrance_gui_user_icon_random_get(obj, eu->login);
             if(eu->image.path || eu->image.group)
                 elm_image_file_get(o,&(eu->image.path),&(eu->image.group));
          }
        else if(eu->image.path && (!eu->image.group))
          {
             o = elm_icon_add(obj);
             elm_image_file_set(o, eu->image.path, NULL);
          }
        else
          {
             o = entrance_gui_theme_get(obj, eu->image.group);
          }

        evas_object_size_hint_weight_set(o, EVAS_HINT_EXPAND, EVAS_HINT_EXPAND);
        evas_object_show(o);
        elm_object_part_content_set(ic ,"entrance.icon", o);
     }
   return ic;
}

///////////////////////////////////////////////////
///////////////// ACTION //////////////////////////
///////////////////////////////////////////////////

static const char *
_entrance_gui_action_label_get(const char *label)
{
   /* Action labels are set by the daemon and arrive untranslated. Gettext
    * is only initialized on the client side, so translate them here. The
    * literal strings below let xgettext extract them into the catalog. */
   if (!strcmp(label, "Shutdown")) return _("Shutdown");
   if (!strcmp(label, "Reboot")) return _("Reboot");
   if (!strcmp(label, "Suspend")) return _("Suspend");
   return label;
}

static char *
_entrance_gui_action_text_get(void *data,
                              Evas_Object *obj EINA_UNUSED,
                              const char *part EINA_UNUSED)
{
   const Entrance_Action *ea;
   ea = data;
   if (part && !strcmp(part, "icon"))
     return strdup(ea->icon);
   return strdup(_entrance_gui_action_label_get(ea->label));
}

static void
_entrance_gui_action_clicked_cb(void *data EINA_UNUSED,
                                Evas_Object *obj EINA_UNUSED,
                                void *event_info)
{
   const Entrance_Action *ea;
   ea = elm_object_item_data_get(event_info);
   if (ea) entrance_connect_action_send(ea->id);
}

static void
_entrance_gui_actions_populate()
{
   Evas_Object *o;
   Eina_List *l;
   Entrance_Screen *screen;
   const char *style;

   screen = eina_list_data_get(_gui->screens);

   style = edje_object_data_get(elm_layout_edje_get(screen->edj), "item_style_actions");

   if (!style)
     style = "default";

   EINA_LIST_FOREACH(_gui->screens, l, screen)
     {
        Entrance_Fill *ef;
        ef = entrance_fill_new(style, _entrance_gui_action_text_get, NULL);
        o = ENTRANCE_GUI_GET(screen->edj, ENTRANCE_EDJE_PART_ACTIONS);
        entrance_fill(o, ef, _gui->actions, NULL,
                      _entrance_gui_action_clicked_cb, screen);
        edje_object_signal_emit(elm_layout_edje_get(screen->edj),
                                ENTRANCE_EDJE_SIGNAL_ACTION_ENABLED, "");
     }
}
