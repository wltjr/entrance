#include <ctype.h>
#include <unistd.h>

#include "entrance_client.h"

/**
 * Detect distro from /etc/os-release
 */
static void _entrance_system_distro_detect(void);

/**
 * @brief Validate icon filename
 *
 * @param name icon filename
 *
 * @return Eina_Bool true if valid, false if not
 */
static Eina_Bool _entrance_system_icon_name_valid(const char *name);

/**
 * @brief Lookup and set the distro logo from distro id
 *
 * @param id distro id
 *
 * @return Eina_Bool true if logo found and set, false if not
 */
static Eina_Bool _entrance_system_logo_id_set(const char *id);

/**
 * @brief Lookup and set the distro logo from icon theme
 *
 * @param name distro logo filename
 *
 * @return Eina_Bool true if logo found and set, false if not
 */
static Eina_Bool _entrance_system_logo_path_set(const char *name);

/**
 * Find distro logo in standard paths
 */
static void _entrance_system_logo_detect(void);

/**
 * @brief Set value from /etc/os-release file
 *
 * @param dest string variable to store the value
 * @param name parameter name to get value from
 */
static void _entrance_system_value_set(char **dest, const char *name);

static char *_distro = NULL;
static char *_distro_id = NULL;
static char *_distro_logo = NULL;
static char *_logo_path = NULL;


static void
_entrance_system_distro_detect(void)
{
   FILE *f;
   char line[512];
   char *name = NULL;

   f = fopen("/etc/os-release", "r");
   if (!f)
     f = fopen("/usr/lib/os-release", "r");

   if (!f)
     {
        _distro = strdup("Linux");
        return;
     }

   while (fgets(line, sizeof(line), f))
     {
        char key[64];
        char value[448];

        if (sscanf(line, "%63[^=]=%447[^\n]", key, value) != 2)
          continue;

        /* sanitize input */
        if(!strcmp(key, "NAME") || !strcmp(key, "ID") || !strcmp(key, "LOGO"))
        {
            size_t len;

            len = strnlen(value, sizeof(value) - 1);
            for(size_t i = 0; i < len; i++)
            {
                if (value[i] == '\n' || value[i] == '\r')
                    value[i] = ' ';
            }
        }

        if (!strcmp(key, "NAME"))
          _entrance_system_value_set(&name, value);
        else if (!strcmp(key, "ID"))
          _entrance_system_value_set(&_distro_id, value);
        else if (!strcmp(key, "LOGO"))
          _entrance_system_value_set(&_distro_logo, value);
     }
   fclose(f);

   if(!_distro_id)
     _distro_id = strdup("Linux");
   _distro = name ? name : strdup(_distro_id);
}

static void
_entrance_system_logo_detect(void)
{
   _logo_path = NULL;

   if (!elm_need_efreet())
     return;

   if (_entrance_system_logo_path_set(_distro_logo))
     return;
   if (_entrance_system_logo_id_set(_distro_id))
     return;
}

static void
_entrance_system_value_set(char **dest, const char *name)
{
    const char *start;
    const char *end;
    size_t len;

    if (*dest || !name)
        return;

    start = name;
    end = start + strlen(start);
    while ((end > start) && *start && isspace((unsigned char)*start))
        start++;
    if (!*start)
        return;

    end = start + strlen(start);
    while ((end > start) && isspace((unsigned char)*(end - 1)))
        end--;

    if (((end - start) >= 2) &&
        (((*start == '"') && (*(end - 1) == '"')) ||
         ((*start == '\'') && (*(end - 1) == '\''))))
    {
        start++;
        end--;
    }

    len = end - start;
    if (!len)
        return;

    *dest = eina_strndup(start, len);
}

static Eina_Bool
_entrance_system_icon_name_valid(const char *name)
{
   if (!name || !name[0]) return EINA_FALSE;

   for (const char *p = name, *end = p + strlen(name); end > p && *p; p++)
     {
        if (!isalnum((unsigned char)*p) &&
            (*p != '-') && (*p != '_') && (*p != '.'))
          return EINA_FALSE;
     }

   return EINA_TRUE;
}

static Eina_Bool
_entrance_system_logo_id_set(const char *id)
{
   char name[256];
   int len;

   if (!_entrance_system_icon_name_valid(id))
     return EINA_FALSE;

   len = snprintf(name, sizeof(name), "distributor-logo-%s", id);
   if ((len >= 0) && ((size_t)len < sizeof(name)) &&
       _entrance_system_logo_path_set(name))
     return EINA_TRUE;

   if (_entrance_system_logo_path_set("distributor-logo"))
     return EINA_TRUE;

   len = snprintf(name, sizeof(name), "start-here-%s", id);
   if ((len >= 0) && ((size_t)len < sizeof(name)) &&
       _entrance_system_logo_path_set(name))
     return EINA_TRUE;

   return EINA_FALSE;
}

static Eina_Bool
_entrance_system_logo_path_set(const char *name)
{
   static const unsigned int sizes[] = { 128, 96, 64, 48, 32 };
   const char *path;
   Eina_List *themes;
   Eina_List *t;
   const Efreet_Icon_Theme *theme;

   if (!_entrance_system_icon_name_valid(name))
     return EINA_FALSE;

   themes = efreet_icon_theme_list_get();
   PT("icon themes: %d", eina_list_count(themes));
   EINA_LIST_FOREACH(themes, t, theme)
   {
        for (int i = 0; i < 5; i++)
          {
             path = efreet_icon_path_find(theme->name.internal, name, sizes[i]);
             if (path)
               {
                  PT("using theme: %s", theme->name.internal);
                  PT("logo path: %s", path);
                  _logo_path = strdup(path);
                  return _logo_path ? EINA_TRUE : EINA_FALSE;
               }
          }
   }
   eina_list_free(themes);

   return EINA_FALSE;
}

void
entrance_system_init(void)
{
   char hostname[256] = "localhost";

   /* Get hostname */
   if (gethostname(hostname, sizeof(hostname)) == 0)
     {
        char *dot;

        hostname[sizeof(hostname) - 1] = '\0';
        dot = strchr(hostname, '.');
        if (dot) *dot = '\0';
     }

   /* Detect distro and logo */
   _entrance_system_distro_detect();
   _entrance_system_logo_detect();

   PT("System: %s on %s, logo: %s",
      _distro ? _distro : "unknown",
      hostname,
      _logo_path ? _logo_path : "none");
}

const char *
entrance_system_distro_get(void)
{
   if (!_distro)
     entrance_system_init();

   return _distro;
}

const char *
entrance_system_logo_get(void)
{
   if (!_distro)
     entrance_system_init();

   return _logo_path;
}

void
entrance_system_shutdown(void)
{
   free(_distro);
   free(_distro_id);
   free(_distro_logo);
   free(_logo_path);
   _distro = NULL;
   _distro_id = NULL;
   _distro_logo = NULL;
   _logo_path = NULL;
}
