#include <errno.h>

#include "entrance.h"

#define ENTRANCE_SESSION_KEY "session"
#define ENTRANCE_HISTORY_FILE "entrance.hst"
#define ENTRANCE_USERS_CONFIG_FILE "users.conf"

static void _entrance_history_read(void);
static void _entrance_history_write(void);
static void _entrance_users_config_get(void);
static void _entrance_logins_init(void);
static void _entrance_logins_shutdown(void);
Entrance_Login *_entrance_history_match(const char *login);


static Eet_Data_Descriptor *_eddh;
static Entrance_History *_entrance_history;
static Eina_List *_logins = NULL;
static Eina_Bool _history_update = EINA_FALSE;

static void
_entrance_users_config_get(void)
{
    Eet_File *ef;
    FILE *f;
    int textlen;
    char *text = NULL;

    ef = eet_open(PACKAGE_CACHE "/" ENTRANCE_HISTORY_FILE,
                  EET_FILE_MODE_READ_WRITE);
    if (!ef)
        ef = eet_open(PACKAGE_CACHE "/" ENTRANCE_HISTORY_FILE,
                      EET_FILE_MODE_WRITE);
    f = fopen(SYSTEM_CONFIG_DIR "/entrance/" ENTRANCE_USERS_CONFIG_FILE, "rb");
    if (!f)
    {
        PT("Failed to open " SYSTEM_CONFIG_DIR "/entrance/" ENTRANCE_USERS_CONFIG_FILE);
        eet_close(ef);
        return;
    }

    fseek(f, 0, SEEK_END);
    textlen = (int)ftell(f);
    rewind(f);
    if (textlen > 0)
    {
        text = (char *)calloc(textlen, sizeof(char));
        if (!text)
            goto cleanup;
    }
    else
        goto cleanup;

    if (fread(text, textlen, 1, f) != 1)
        goto cleanup;

    if (eet_data_undump(ef, ENTRANCE_SESSION_KEY, text, textlen, 1))
        PT("Generating users history cache file");

cleanup:
    fclose(f);
    if (text)
        free(text);
    eet_close(ef);
}

void
entrance_history_init(void)
{
   Eet_Data_Descriptor *edd;
   Eet_Data_Descriptor_Class eddc;
   struct stat cache;
   struct stat conf;

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Entrance_Login);
   edd = entrance_event_login_dd();

   EET_EINA_STREAM_DATA_DESCRIPTOR_CLASS_SET(&eddc, Entrance_History);
   _eddh = eet_data_descriptor_stream_new(&eddc);
   EET_DATA_DESCRIPTOR_ADD_LIST(_eddh, Entrance_History, "history", history, edd);

    if (stat( PACKAGE_CACHE"/"ENTRANCE_HISTORY_FILE, &cache) == -1)
        _entrance_users_config_get();
    else
    {
        int stat_conf = stat(SYSTEM_CONFIG_DIR"/entrance/"ENTRANCE_USERS_CONFIG_FILE, &conf);
        if (stat_conf == 0 && cache.st_mtime < conf.st_mtime)
            _entrance_users_config_get();
    }

   _entrance_history_read();
   _entrance_logins_init();
}

Eina_List
*entrance_history_get(void)
{
   return _logins;
}

void
entrance_history_shutdown(void)
{
   Entrance_Login *el;

   _entrance_history_write();
   _entrance_logins_shutdown();
   EINA_LIST_FREE(_entrance_history->history, el)
     {
        eina_stringshare_del(el->login);
        eina_stringshare_del(el->image.path);
        eina_stringshare_del(el->image.group);
        eina_stringshare_del(el->bg.path);
        eina_stringshare_del(el->bg.group);
        eina_stringshare_del(el->session);
        free(el);
     }
   free(_entrance_history);
}

static void
_entrance_history_read(void)
{
   Eet_File *ef;

   ef = eet_open(PACKAGE_CACHE"/"ENTRANCE_HISTORY_FILE,
                 EET_FILE_MODE_READ_WRITE);
   if (ef)
     {
       _entrance_history = eet_data_read(ef, _eddh, ENTRANCE_SESSION_KEY);
       if(!_entrance_history)
         {
           PT("Error on reading last session login");
           _entrance_history = calloc(1, sizeof(Entrance_History));
         }
       eet_close(ef);
    }
}

static void
_entrance_history_write(void)
{
   if (_history_update)
     {
        Eet_File *ef;

        PT("writing history file");
        ef = eet_open(PACKAGE_CACHE"/"ENTRANCE_HISTORY_FILE,
                      EET_FILE_MODE_READ_WRITE);
        if (!ef)
          ef = eet_open(PACKAGE_CACHE"/"ENTRANCE_HISTORY_FILE,
                        EET_FILE_MODE_WRITE);

        if (!eet_data_write(ef, _eddh, ENTRANCE_SESSION_KEY,
                            _entrance_history, 1))
          PT("Error on updating last session login");

        eet_close(ef);
     }
}

void
entrance_history_check(const char *login, const char *session)
{
   Eina_List *l;
   Entrance_Login *el;

   EINA_LIST_FOREACH(_entrance_history->history, l, el)
     {
        if (strcmp(login, el->login))
            continue;

        PT("History update entry for user %s session %s", login, session);
        if (el->remember_session)
        {
            if (!session)
            {
                eina_stringshare_del(el->session);
                el->session = NULL;
            }
            else if (el->session && strcmp(session, el->session))
            {
                eina_stringshare_replace(&el->session, session);
                _history_update = EINA_TRUE;
            }
        }
        break;
     }
   if (!el)
     {
        PT("History add entry for user %s session %s", login, session);
        el = calloc(1, sizeof(Entrance_Login));
        el->login = eina_stringshare_add(login);
        if (session)
            el->session = eina_stringshare_add(session);
        el->remember_session = EINA_TRUE;
        _entrance_history->history = eina_list_append(_entrance_history->history, el);
        _history_update = EINA_TRUE;
     }
}

Entrance_Login *
_entrance_history_match(const char *login)
{
   Eina_List *l;
   Entrance_Login *el = NULL;

   EINA_LIST_FOREACH(_entrance_history->history, l, el)
     {
        if (el->login == login)
          break;
     }
   return el;
}

static void
_entrance_logins_init(void)
{
   int uid;
   FILE *file;
   Eina_List *lu = NULL;
   char *saveptr;
   const char *token;
   const char *login;
   char buf[PATH_MAX];

   PT("scan for users");
   file = fopen("/etc/passwd", "r");
   if (!file)
      return;

    while (fgets(buf, sizeof(buf), file))
    {
        login = strtok_r(buf, ":", &saveptr);
        if (!login) continue;
        strtok_r(NULL, ":", &saveptr);
        token = strtok_r(NULL, ":", &saveptr);
        if (!token) continue;
        uid = atoi(token);
        if (uid > 999 && uid < 65534)
            lu = eina_list_append(lu, eina_stringshare_add(login));
    }
    fclose(file);
   EINA_LIST_FREE(lu, login)
     {
        Entrance_Login *el;

        el = _entrance_history_match(login);
        if (!el)
          {
            el = (Entrance_Login *) calloc(1, sizeof(Entrance_Login));
            if (el)
              {
                el->login = eina_stringshare_add(login);
                el->remember_session = EINA_TRUE;
              }
          }
        eina_stringshare_del(login);
        if(el)
          {
            struct stat path;

            if(el->image.path && stat(el->image.path, &path) == -1)
              {
                PT("User image path %s error %s", el->image.path, strerror(errno));
                eina_stringshare_del(el->image.path);
                el->image.path = NULL;
              }

            if(el->bg.path && stat(el->bg.path, &path) == -1)
              {
                PT("User background path %s error %s", el->bg.path, strerror(errno));
                eina_stringshare_del(el->bg.path);
                el->bg.path = NULL;
              }
            el->icon_pool = entrance_image_user_icons(el->login);
            el->background_pool = entrance_image_user_backgrounds(el->login);
            _logins = eina_list_append(_logins, el);
          }
     }
}

static void
_entrance_logins_shutdown(void)
{
   Entrance_Login *el;
   const char *buf;
   EINA_LIST_FREE(_logins, el)
     {
        _entrance_history->history = eina_list_remove(_entrance_history->history, el);
        eina_stringshare_del(el->login);
        eina_stringshare_del(el->session);
        eina_stringshare_del(el->image.path);
        eina_stringshare_del(el->image.group);
        eina_stringshare_del(el->bg.path);
        eina_stringshare_del(el->bg.group);
        EINA_LIST_FREE(el->background_pool, buf)
        {
            eina_stringshare_del(buf);
        }
        EINA_LIST_FREE(el->icon_pool, buf)
        {
            eina_stringshare_del(buf);
        }
        free(el);
     }
}

