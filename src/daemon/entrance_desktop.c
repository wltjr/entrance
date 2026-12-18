#include "entrance.h"

static Eina_List *_desktops = NULL;

static int _entrance_desktop_sort(const Entrance_Xsession *a, const Entrance_Xsession *b);
static void _entrance_desktop_scan_file(const char *path);
static void _entrance_desktop_scan(const char *dir);

static int
_entrance_desktop_sort(const Entrance_Xsession *a, const Entrance_Xsession *b)
{
    return strcasecmp(a->name, b->name);
}

static void
_entrance_desktop_scan(const char *dir)
{
   if (ecore_file_is_dir(dir))
     {
        Eina_List *files;
        char *filename;
        char path[PATH_MAX];

        files = ecore_file_ls(dir);
        EINA_LIST_FREE(files, filename)
          {
             snprintf(path, sizeof(path), "%s/%s", dir, filename);
             _entrance_desktop_scan_file(path);
             free(filename);
          }
     }
}

static void
_entrance_desktop_scan_file(const char *path)
{
   Efreet_Desktop *desktop;
   Eina_List *commands;
   Eina_List *l;
   Entrance_Xsession *xsession;
   char *command = NULL;
   Eina_Bool is_wayland = EINA_FALSE;

   desktop = efreet_desktop_get(path);
   if (!desktop) return;
   EINA_LIST_FOREACH(_desktops, l, xsession)
     {
        if (!strcmp(xsession->name, desktop->name))
          {
             efreet_desktop_free(desktop);
             return;
          }
     }

   /* Detect if this is a Wayland session */
   if (strstr(path, "wayland-sessions"))
     is_wayland = EINA_TRUE;

   commands = efreet_desktop_command_local_get(desktop, NULL);
   if (commands)
     command = eina_list_data_get(commands);
   if (command && desktop->name)
     {
        PT("Adding %s as %s session", desktop->name, is_wayland ? "wayland" : "x11");
        xsession= calloc(1, sizeof(Entrance_Xsession));
        if (!xsession)
          return;
        xsession->command = eina_stringshare_add(command);
        xsession->name = eina_stringshare_add(desktop->name);
        xsession->is_wayland = is_wayland;
        if (desktop->icon && strcmp(desktop->icon,""))
          xsession->icon = eina_stringshare_add(desktop->icon);
        _desktops = eina_list_sorted_insert(_desktops,
            (Eina_Compare_Cb)_entrance_desktop_sort,
            xsession);
     }
   EINA_LIST_FREE(commands, command)
     free(command);
   efreet_desktop_free(desktop);
}

void
entrance_desktop_init(void)
{
    efreet_init();
   efreet_desktop_type_alias(EFREET_DESKTOP_TYPE_APPLICATION, "XSession");
   _entrance_desktop_scan("/etc/X11/Sessions");
   _entrance_desktop_scan("/usr/share/xsessions");
   _entrance_desktop_scan("/usr/share/wayland-sessions");
    efreet_shutdown();
}

void
entrance_desktop_shutdown(void)
{
    Entrance_Xsession *xsession;

    EINA_LIST_FREE(_desktops, xsession)
    {
        eina_stringshare_del(xsession->name);
        eina_stringshare_del(xsession->icon);
        if (xsession->command) eina_stringshare_del(xsession->command);
        free(xsession);
    }
}

Eina_List *
entrance_desktop_list_get(void)
{
   return _desktops;
}

Eina_Bool
entrance_desktop_is_wayland(const char *session)
{
   const Entrance_Xsession *xsession = NULL;
   Eina_List *l;

   if (!session) return EINA_FALSE;

   EINA_LIST_FOREACH(_desktops, l, xsession)
     {
        if (!strcmp(xsession->name, session))
          return xsession->is_wayland;
     }
   return EINA_FALSE;
}

const char *
entrance_desktop_command_get(const char *path, const char *session)
{
   const Entrance_Xsession *xsession = NULL;
   char buf[PATH_MAX];
   if (session)
     {
        Eina_List *l;

        EINA_LIST_FOREACH(_desktops, l, xsession)
          {
             if (!strcmp(xsession->name, session) && xsession->command)
               return xsession->command;
          }
     }
   snprintf(buf, sizeof(buf), "%s/%s",
            path, ".xinitrc");
   if (ecore_file_can_exec(buf))
     {
        if (xsession)
          snprintf(buf, sizeof(buf), "%s/%s %s",
                   path, ".xinitrc", xsession->command);
        return eina_stringshare_add(buf);
     }
   snprintf(buf, sizeof(buf), "%s/%s",
            path, ".Xsession");
   if (ecore_file_can_exec(buf))
     {
        if (xsession)
          snprintf(buf, sizeof(buf), "%s/%s %s",
                   path, ".Xsession", xsession->command);
        return eina_stringshare_add(buf);
     }
   if (ecore_file_exists("/etc/X11/xinit/xinitrc"))
     {
        if (xsession)
          {
             snprintf(buf, sizeof(buf), "sh /etc/X11/xinit/xinitrc %s",
                      xsession->command);
             return eina_stringshare_add(buf);
          }
        return eina_stringshare_add("sh /etc/X11/xinit/xinitrc");
     }
   return NULL;
}
