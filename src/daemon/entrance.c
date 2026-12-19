#include <errno.h>
#include <libgen.h>
#include <fcntl.h>
#include <locale.h>
#include <sys/file.h>
#include <sys/ioctl.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <xcb/xcb.h>

#include <Eina.h>
#include "Ecore_Getopt.h"

#include "entrance.h"

#define ENTRANCE_CONFIG_HOME_PATH PACKAGE_CACHE"/client"

typedef struct Entrance_Client_
{
    long id;
    pid_t pid;
    const char *display;
    Ecore_Exe *exe;
    Eina_List *handlers;
} Entrance_Client;

static Eina_Bool _entrance_autologin_lock_get(void);
static Eina_Bool _entrance_client_error(void *data EINA_UNUSED, int type EINA_UNUSED, void *event);
static Eina_Bool _entrance_client_data(void *data EINA_UNUSED, int type EINA_UNUSED, void *event);
static Eina_Bool _entrance_client_del(void *data, int type EINA_UNUSED, void *event);
static Eina_Bool _entrance_lock_create(int pid);
static Eina_Bool _entrance_lock_get(void);
static Eina_Bool _open_log(void);
static pid_t * _entrance_xservers_init(void);
static pid_t _entrance_xserver_start(int id);
static void _entrance_autologin_lock_del(void);
static void _entrance_autologin_lock_set(void);
static void _entrance_client_handlers_del(int id);
static void _entrance_client_log_msg(void *event, int level);
static void _entrance_clients_init(int count);
static void _entrance_clients_shutdown(void);
static void _entrance_kill_and_wait(const char *desc, pid_t pid);
static void _entrance_lock_remove(void);
#ifdef HAVE_LOGIND
static void _entrance_logind_monitor_cb(void *data EINA_UNUSED);
#endif
static void _entrance_session_wait(int id);
static void _entrance_start_client(int id, const char *display);
static void _entrance_uid_gid_init(void);
static void _entrance_xservers_shutdown(void);
static void _signal_cb(int sig);
static void _signal_log(int sig EINA_UNUSED);

static Eina_Bool _entrance_autologin = EINA_FALSE;
static Eina_Bool _xephyr = 0;
static Entrance_Client **_entrance_clients = NULL;

static char *_entrance_home_path = NULL;
static const char *_entrance_start_login = NULL;
static int _entrance_seat_count = 1;
static int _entrance_signal = 0;
static gid_t _entrance_gid = 0;
static uid_t _entrance_uid = 0;
static pid_t *_entrance_xserver_pids = NULL;

int _entrance_log;
int _entrance_client_log;

static const Ecore_Getopt options =
{
  PACKAGE,
  "%prog [options]",
  VERSION,
  "(C) 2026 William L Thomson Jr, see AUTHORS.",
  "GPL, see COPYING",
  "Entrance is a X11 & Wayland display manager, written using EFL libraries.",
  EINA_TRUE,
  {
    ECORE_GETOPT_STORE_TRUE('x', "xephyr", "run under Xephyr."),
    ECORE_GETOPT_HELP ('h', "help"),
    ECORE_GETOPT_VERSION('V', "version"),
    ECORE_GETOPT_COPYRIGHT('R', "copyright"),
    ECORE_GETOPT_LICENSE('L', "license"),
    ECORE_GETOPT_SENTINEL
  }
};

static void
_entrance_autologin_lock_del(void)
{
    if(remove(PACKAGE_CACHE"/login"))
        PT("Failed to remove autologin lock");
}

static Eina_Bool
_entrance_autologin_lock_get(void)
{
    struct stat st_login;

    if (stat(PACKAGE_CACHE"/login", &st_login) == 0)
        return EINA_TRUE;
    else
    {
        PT("Failed to get lock for autologin");
        return EINA_FALSE;
    }
}

static void
_entrance_autologin_lock_set(void)
{
    FILE *file;

    file = fopen(PACKAGE_CACHE"/login", "w");
    if(file)
        fclose(file);
    else
    {
        PT("Failed to create lock for autologin");
        _entrance_autologin = EINA_FALSE;
    }
}

static Eina_Bool
_entrance_client_data(void *data EINA_UNUSED, int type EINA_UNUSED, void *event)
{
   _entrance_client_log_msg(event, 3); // 3 -> info, 2 -> warn

   return ECORE_CALLBACK_DONE;
}

static Eina_Bool
_entrance_client_del(void *data, int type EINA_UNUSED, void *event)
{
   const long id = *(int *)data;
   const Ecore_Exe_Event_Del *ev;

   ev = event;
   if (ev->exe != _entrance_clients[id]->exe)
     return ECORE_CALLBACK_PASS_ON;
   PT("client %ld terminated", id);
   _entrance_clients[id]->exe = NULL;
   _entrance_session_wait((int)id);
    if(!_entrance_signal && !_xephyr)
      {
        PT("stopping X server for seat%ld", id);
        entrance_xserver_shutdown((int)id);
        _entrance_kill_and_wait("xserver", _entrance_xserver_pids[id]);
        PT("session shutdown for seat%ld", id);
        entrance_session_shutdown((int)id);
        _entrance_client_handlers_del((int)id);
        free(_entrance_clients[id]);
        _entrance_clients[id] = NULL;
        PT("restarting X server %ld", id);
        _entrance_xserver_pids[id] = _entrance_xserver_start((int)id);
        PT("X server restarted pid %d", _entrance_xserver_pids[id]);
      }
    else
      {
        PT("session shutdown for seat%ld", id);
        entrance_session_shutdown((int)id);
        ecore_main_loop_quit();
      }
   return ECORE_CALLBACK_DONE;
}

static Eina_Bool
_entrance_client_error(void *data EINA_UNUSED, int type EINA_UNUSED, void *event)
{
   _entrance_client_log_msg(event, 2); // 2 -> warn, 1 -> error

   return ECORE_CALLBACK_DONE;
}

static void
_entrance_client_handlers_del(int id)
{
    Ecore_Event_Handler *h;

    EINA_LIST_FREE(_entrance_clients[id]->handlers, h)
        ecore_event_handler_del(h);
}

static void
_entrance_client_log_msg(void *event, int level)
{
    char *saveptr;
    char buf[4096];
    const Ecore_Exe_Event_Data *ev;
    size_t size;

    ev = event;
    size = ev->size;

    if ((unsigned int)ev->size > sizeof(buf) - 1)
        size = sizeof(buf) - 1;

    memcpy(buf, ev->data, size);
    buf[size] = '\0';  /* Ensure null termination */

    /* hack to supress noise https://github.com/wltjr/entrance/issues/64 */
    if(level == 2 && (strstr(buf, "/lib") || strstr(buf, "fixed")))
        return;

    /* log each line individually, to prevent wrapping under */
    saveptr = buf;

    /* loop in conditional to prevent conditional eval on interation */
    if(level == 2)
        for(char* token = strtok_r(buf, "\n", &saveptr); token != NULL; token = strtok_r(NULL, "\n", &saveptr))
            EINA_LOG_DOM_WARN(_entrance_client_log, "%s", token);
    else
        for(char* token = strtok_r(buf, "\n", &saveptr); token != NULL; token = strtok_r(NULL, "\n", &saveptr))
            EINA_LOG_DOM_INFO(_entrance_client_log, "%s", token);

    return;
}

static void
_entrance_clients_init(int count)
{
    _entrance_clients = (Entrance_Client**) calloc(count, sizeof(Entrance_Client*));
    PT("init %d entrance clients", count);
}

static void
_entrance_clients_shutdown(void)
{
    if(_entrance_clients)
    {
        for(int i = 0; i < _entrance_seat_count; i++)
        {
            if(_entrance_clients[i])
            {
                _entrance_client_handlers_del(i);
                free(_entrance_clients[i]);
            }
        }
        free(_entrance_clients);
    }
}

static void
_entrance_kill_and_wait(const char *desc, pid_t pid)
{
  PT("kill %s",desc);
  kill(pid, SIGTERM);
  while (waitpid(pid, NULL, WUNTRACED | WCONTINUED) > 0)
    {
       PT("Waiting on %s...", desc);
       sleep(1);
    }
}

#ifdef HAVE_LOGIND
/* Callback for logind seat changes */
static void
_entrance_logind_monitor_cb(void *data EINA_UNUSED)
{
   PT("Logind event detected - seat or session change");
   /* Could trigger UI updates, rescan seats, etc. */
}
#endif

static void
_entrance_session_wait(int id)
{
  pid_t session_pid = 0;
  char proc_path[64];
  int wait_result;

    session_pid = entrance_session_pid_get(id);
    if(!session_pid)
        return;

    PT("session #%d running pid %d, waiting...", id, session_pid);
    snprintf(proc_path, sizeof(proc_path), "/proc/%d", session_pid);
    
    /* Try waitpid() - may fail with ECHILD if backgrounded by init system */
    while (!_entrance_signal)
    {
        struct timespec request = { 0, 500000000 };
        wait_result = waitpid(session_pid, NULL, WNOHANG);
        
        if (wait_result > 0)
        {
            /* Child terminated */
            PT("session #%d pid %d exited", id, session_pid);
        }
        else if (wait_result < 0)
        {
            if (errno == ECHILD)
            {
                /* Not a direct child (backgrounded by OpenRC), poll /proc instead */
                PT("session #%d not direct child, polling /proc/%d", id, session_pid);
                while (!_entrance_signal)
                {
                    if (access(proc_path, F_OK) != 0)
                    {
                        PT("session #%d pid %d terminated", id, session_pid);
                        break;
                    }
                    nanosleep(&request, NULL); /* Check every 500ms */
                }
            }
            else
            {
                /* Other error */
                PT("session #%d waitpid error: %d", id, errno);
            }
        }
        if(wait_result != 0)
            break;
        /* wait_result == 0: child still running, sleep and check again */
        nanosleep(&request, NULL);
    }
}

static void
_entrance_start_client(int id, const char *display)
{
   char *home_path = ENTRANCE_CONFIG_HOME_PATH;
   int home_dir;
   struct stat st;
   const Ecore_Event_Handler *h;

    if (_entrance_clients[id] && _entrance_clients[id]->exe)
    {
        PT("started client %d...", id);
        return;
    }
    _entrance_clients[id] = calloc(1, sizeof(Entrance_Client));
    _entrance_clients[id]->id = id;

   PT("starting client %d...", id);
   _entrance_client_handlers_del(id); // maybe unecessary
   h = ecore_event_handler_add(ECORE_EXE_EVENT_DEL, _entrance_client_del, &_entrance_clients[id]->id);
   _entrance_clients[id]->handlers = eina_list_append(_entrance_clients[id]->handlers, h);
   h = ecore_event_handler_add(ECORE_EXE_EVENT_ERROR, _entrance_client_error, NULL);
   _entrance_clients[id]->handlers = eina_list_append(_entrance_clients[id]->handlers, h);
   h = ecore_event_handler_add(ECORE_EXE_EVENT_DATA, _entrance_client_data, NULL);
   _entrance_clients[id]->handlers = eina_list_append(_entrance_clients[id]->handlers, h);
   if(_entrance_home_path)
       home_path = _entrance_home_path;
   home_dir = open(home_path, O_RDONLY);
   if(!home_dir || home_dir<0)
     {
       PT("Failed to open home directory %s", home_path);
       ecore_main_loop_quit();
       return;
     }
   if(flock(home_dir, LOCK_SH)==-1)
     {
       PT("Failed to lock home directory %s", home_path);
       close(home_dir);
       ecore_main_loop_quit();
       return;
     }
   if(fstat(home_dir, &st)!= -1)
     {
       char buf[PATH_MAX];

       if ((st.st_uid != _entrance_uid) ||
           (st.st_gid != _entrance_gid))
         {
            PT("chown home directory %s", home_path);
            fchown(home_dir, _entrance_uid, _entrance_gid);
         }
       snprintf(buf, sizeof(buf),
                "export HOME='%s'; export USER='%s';"
                "export LD_LIBRARY_PATH='"PACKAGE_LIB_DIR"';%s "
                PACKAGE_BIN_DIR"/entrance_client -d '%s' -t '%s' -g %d -u %d -i %d -p %d",
                home_path, _entrance_start_login, entrance_config->command.session_login ? entrance_config->command.session_login : "",
                display, entrance_config->theme,
                _entrance_gid,_entrance_uid, id, entrance_config->port);
       PT("Exec entrance_client: %s", buf);

        _entrance_clients[id]->exe =
            ecore_exe_pipe_run(buf,
                               ECORE_EXE_PIPE_READ | ECORE_EXE_PIPE_ERROR,
                               NULL);
       if(_entrance_clients[id]->exe)
         {
           _entrance_clients[id]->pid = ecore_exe_pid_get(_entrance_clients[id]->exe);
           PT("entrance_client started pid %d", _entrance_clients[id]->pid);
           PT("keyboard init");
           entrance_keyboard_init();
         }
     }
   flock(home_dir, LOCK_UN);
   close(home_dir);
}

static void
_entrance_uid_gid_init(void)
{
   struct passwd pwd_buf;
   struct passwd *pwd = NULL;
   char *parent;
   char buf[4096];
   int result;

   if (entrance_config->start_login
       && entrance_config->start_login[0])
     {
       result = getpwnam_r(entrance_config->start_login, &pwd_buf, buf, sizeof(buf), &pwd);
       if (result != 0 || !pwd)
         pwd = NULL;
     }
   if (!pwd)
     {
       PT("The given user %s, is not valid."
          "Falling back to nobody", entrance_config->start_login);
       result = getpwnam_r("nobody", &pwd_buf, buf, sizeof(buf), &pwd);
       if (result != 0 || !pwd)
         {
           PT("Critical: Cannot get nobody user information");
           return;
         }
       _entrance_start_login = "nobody";
     }
   else
     _entrance_start_login = entrance_config->start_login;
   PT("running under user : %s",_entrance_start_login);
   _entrance_gid = pwd->pw_gid;
   _entrance_uid = pwd->pw_uid;
   if (!pwd->pw_dir ||
       !strcmp(pwd->pw_dir, "/") ||
       !strcmp(pwd->pw_dir, "/nonexistent"))
     {
        PT("No home directory for client");
        if (!ecore_file_exists(ENTRANCE_CONFIG_HOME_PATH))
          {
             PT("Creating new home directory for client");
             ecore_file_mkdir(ENTRANCE_CONFIG_HOME_PATH);
             entrance_chown(ENTRANCE_CONFIG_HOME_PATH, _entrance_uid, _entrance_gid);
          }
        else
          {
             if (!ecore_file_is_dir(ENTRANCE_CONFIG_HOME_PATH))
               {
                  PT("Replacing existing file "
                     ENTRANCE_CONFIG_HOME_PATH
                     " with a directory");
                  ecore_file_remove(ENTRANCE_CONFIG_HOME_PATH);
                  ecore_file_mkdir(ENTRANCE_CONFIG_HOME_PATH);
                  entrance_chown(ENTRANCE_CONFIG_HOME_PATH, _entrance_uid, _entrance_gid);
               }
          }
        _entrance_home_path = strdup(ENTRANCE_CONFIG_HOME_PATH);
     }
   else
     _entrance_home_path = strdup(pwd->pw_dir);
   PT("Home directory %s", _entrance_home_path);

    parent = dirname(strdup(_entrance_home_path));
    entrance_chown(parent, _entrance_uid, _entrance_gid);
    PT("chown %d:%d %s", _entrance_uid, _entrance_gid, parent);
    free(parent);
}

static pid_t *
_entrance_xservers_init(void)
{
    pid_t *pids;
#ifdef HAVE_LOGIND
    char **seats;
    Entrance_Logind_Seat *els = NULL;

    seats = entrance_logind_seats_list(&_entrance_seat_count);
    if(_entrance_seat_count > 0)
        /* Loop through seats, can graphical, start client on each graphical seat */
        els = entrance_logind_seat_get(seats[0]);
    else
        /* fallback to 1 seat if logind is not initialized */
        _entrance_seat_count = 1;
#endif

    pids = calloc(_entrance_seat_count + 1, sizeof(pid_t));
    if (!pids) return NULL;

    /* initialize memory, needs modification for only graphical seats */
    entrance_xservers_init(_entrance_seat_count);
    entrance_sessions_init(_entrance_seat_count);
    _entrance_clients_init(_entrance_seat_count);
#ifdef HAVE_PAM
    entrance_pams_init(_entrance_seat_count);
#endif

    for(int i = 0; i < _entrance_seat_count ; i++)
        pids[i] = _entrance_xserver_start(i);

#ifdef HAVE_LOGIND
    /* may need to relocate of Entrance_Logind_Seat struct data is still used */
    if(els)
        entrance_logind_seat_free(els);
#endif

    return pids;
}

static pid_t 
_entrance_xserver_start(int id)
{
    char display[6] = {0};
    char *e_ptr;
    pid_t pid;
    int vtnr;

    /* initial dynamic display & vt, starting values from config file */
    snprintf(display, 6, "%s", entrance_config->command.xdisplay); // prevents drops const
    snprintf(display, 6, ":%.1f", strtof(display + 1, &e_ptr) + (float)id);
    vtnr = entrance_config->command.vtnr + id;

    PT("session init for seat%d", id);
    entrance_session_start(id, display, vtnr);

    pid = entrance_xserver_start(id, _entrance_start_client, display, vtnr);

    return pid;
}

static Eina_Bool
_entrance_lock_create(int pid)
{
    FILE *f;
    char buf[128];

    f = fopen(entrance_config->lockfile, "w");
    if (!f)
    {
        PT("Could not create lockfile!");
        return (EINA_FALSE);
    }
    snprintf(buf, sizeof(buf), "%d", pid);
    if (!fwrite(buf, strnlen(buf, sizeof(buf)), 1, f))
    {
        fclose(f);
        PT("Could not write the lockfile");
        return EINA_FALSE;
    }
    fclose(f);

    return EINA_TRUE;
}

static Eina_Bool
_entrance_lock_get(void)
{
   FILE *f;
   char buf[128];
   int my_pid;

   my_pid = getpid();
   f = fopen(entrance_config->lockfile, "r");
   if (!f)
     {
        /* No lockfile, so create one */
        if (!_entrance_lock_create(my_pid))
            return (EINA_FALSE);
     }
   else
     {
        int pid = 0;
        char name[1024] = {0};

        /* read the lockfile */
        if (fgets(buf, sizeof(buf), f))
          pid = atoi(buf);
        fclose(f);
        if (pid == my_pid)
          return EINA_TRUE;

        /* get procses name */
        snprintf(name, sizeof(name), "/proc/%d/cmdline", pid);
        f = fopen(name,"r");
        if(f)
        {
            size_t size;

            size = fread(name, sizeof(char), 1024, f);
            if(size > 0 && size <= 1024 && '\n' == name[size-1])
                name[size-1]='\0';
            fclose(f);
        }

        if(!strcmp(name, PACKAGE_SBIN_DIR"/"PACKAGE))
        {
            PT("A lock file is present, another instance exists, pid %d", pid);
            return EINA_FALSE;
        }
        /* recycle lockfile if pid mia or different process */
        else if (!_entrance_lock_create(my_pid))
            return (EINA_FALSE);
     }

   return EINA_TRUE;
}

static void
_entrance_xservers_shutdown(void)
{
    if (_entrance_xserver_pids)
    {
        for(int i = 0; i < _entrance_seat_count; i++)
        {
            if(_entrance_xserver_pids[i])
            {
                PT("xserver ending for seat%d", i);
                _entrance_kill_and_wait("xserver", _entrance_xserver_pids[i]);
            }
        }
        free(_entrance_xserver_pids);
    }
    for(int i = 0; i < _entrance_seat_count; i++)
    {
        entrance_xserver_shutdown(i);
        PT("xserver shutdown for seat%d", i);
    }
    entrance_xservers_shutdown();
}

static Eina_Bool
_open_log(void)
{
   FILE *elog;
   elog = fopen(entrance_config->logfile, "a");
   if (!elog)
     {
        PT("could not open logfile !");
        return EINA_FALSE;
     }
   fclose(elog);
   if (!freopen(entrance_config->logfile, "a", stdout))
     PT("Error on reopen stdout");
   setvbuf(stdout, NULL, _IOLBF, BUFSIZ);
   if (!freopen(entrance_config->logfile, "a", stderr))
     PT("Error on reopen stderr");
   setvbuf(stderr, NULL, _IONBF, BUFSIZ);
   return EINA_TRUE;
}

static void
_entrance_lock_remove(void)
{
   if(remove(entrance_config->lockfile)== -1)
     PT("Could not remove lockfile");
}

static void
_signal_cb(int sig)
{
   pid_t session_pid = 0;

   PT("signal %d received", sig);
   _entrance_signal = sig;
    if (_entrance_clients)
    {
        for(int i = 0; i < _entrance_seat_count; i++)
        {
            if(_entrance_clients[i]->exe)
            {
                PT("terminate client %d", i);
                _entrance_kill_and_wait("entrance_client", _entrance_clients[i]->pid);
            }
        }
    }
   else
     {
        for(int i = 0; i < _entrance_seat_count; i++)
        {
            if((session_pid = entrance_session_pid_get(i))>0)
                _entrance_kill_and_wait("session", session_pid);
        }
     }
   ecore_main_loop_quit();
}

static void
_signal_log(int sig EINA_UNUSED)
{
   PT("reopen the log file");
   entrance_close_log();
   _open_log();
}

Eina_Bool entrance_autologin_enabled(void)
{
  return _entrance_autologin;
}

void
entrance_chown(const char *path, uid_t owner, gid_t group)
{
    if(chown(path, owner, group) != 0)
    {
        if(errno==ENOENT)
            PT("chown failed, file does not exist %s", path);
        else
            PT("chown failed %s", path);
    }
}

void
entrance_client_pid_set(int id, pid_t pid)
{
    _entrance_clients[id]->pid = pid;
}

void
entrance_close_log(void)
{
  fclose(stderr);
  fclose(stdout);
}

int
main (int argc, char ** argv)
{
   int args;
   unsigned char quit_option = 0;

   /* Only LC_MESSAGES for PAM modules to localize messages through gettext.
      Leave LC_NUMERIC untouched for display names such as ":0.1". */
   setlocale(LC_MESSAGES, "");

   Ecore_Getopt_Value values[] =
     {
        ECORE_GETOPT_VALUE_BOOL(_xephyr),
        ECORE_GETOPT_VALUE_BOOL(quit_option),
        ECORE_GETOPT_VALUE_BOOL(quit_option),
        ECORE_GETOPT_VALUE_BOOL(quit_option),
        ECORE_GETOPT_VALUE_BOOL(quit_option),
        ECORE_GETOPT_VALUE_NONE
     };

   if (getuid() != 0)
     {
        fprintf(stderr, "Sorry, only root can run this program!");
        return 1;
     }
   
   args = ecore_getopt_parse(&options, values, argc, argv);
   if (args < 0)
     {
        fprintf(stderr, "ERROR: could not parse options.");
        return -1;
     }

   if (quit_option)
     return 0;

   /* force use of PACKAGE_CACHE, ECORE_CON_LOCAL_SYSTEM defaults to /tmp
      ECORE_CON_LOCAL_USER defaults to order XDG_RUNTIME_DIR, HOME, TMPDIR */
   setenv("XDG_RUNTIME_DIR", PACKAGE_CACHE, 1); // .ecore/entrance/port socket file
   setenv("HOME", PACKAGE_CACHE, 1);            // .cache/ files and other

   eina_init();
   eina_log_color_disable_set(EINA_FALSE); // force color logging
   eina_log_threads_enable();
   ecore_init();
   _entrance_log = eina_log_domain_register("entrance", EINA_COLOR_CYAN);
   _entrance_client_log = eina_log_domain_register("entrance_client",
                                                   EINA_COLOR_CYAN);
   eina_log_domain_level_set("entrance", 5);
   eina_log_domain_level_set("entrance_client", 5);

   eet_init();
   entrance_config_init();
   if (!entrance_config)
     {
        PT("No config file, setting defaults");
        entrance_config_defaults_set();
     }
   if (!entrance_config)
     {
        PT("No config loaded, sorry must quit ...");
        exit(1);
     }


   _entrance_autologin = entrance_config->autologin;

   if (!_entrance_lock_get())
        exit(1);

   if (!_open_log())
     {
        PT("Unable to open log file !!!!");
        entrance_config_shutdown();
        exit(1);
     }

   time_t t = time(0);
   struct tm local_tm;
   struct tm tm = *localtime_r(&t, &local_tm);
   char date[32];
   strftime(date,32,"%a %b %d %T %Y",&tm);

   PT("Starting "PACKAGE_STRING" %s",date);
   /* initialize event handler */

   signal(SIGQUIT, _signal_cb);
   signal(SIGTERM, _signal_cb);
   signal(SIGINT, _signal_cb);
   signal(SIGHUP, _signal_cb);
   signal(SIGPIPE, _signal_cb);
   signal(SIGALRM, _signal_cb);
   signal(SIGUSR2, _signal_log);

   PT("entrance init");

   if(_entrance_autologin)
     _entrance_autologin_lock_set();
   else
     _entrance_uid_gid_init();

#ifdef HAVE_LOGIND
   /* Start monitoring for seat changes */
   if (!entrance_logind_monitor_start(_entrance_logind_monitor_cb, NULL))
     PT("WARNING: Could not start logind monitor");
#endif

   if (_xephyr == EINA_FALSE)
     {
        PT("xserver(s) init");
        _entrance_xserver_pids = _entrance_xservers_init();
        for(int i = 0; i < _entrance_seat_count; i++)
            PT("X server started pid %d", _entrance_xserver_pids[i]);
     }
   else
   {
        /* no logind seat support under xephyr values from config id = 0 */
        entrance_sessions_init(1);
        _entrance_clients_init(1);
#ifdef HAVE_PAM
        entrance_pams_init(1);
#endif
        entrance_session_start(0,
                               entrance_config->command.xdisplay,
                               entrance_config->command.vtnr);
        _entrance_start_client(0, entrance_config->command.xdisplay);
   }

   PT("history init");
   entrance_history_init();
   if (_entrance_autologin && _entrance_autologin_lock_get())
     {
        PT("autologin init");
        xcb_connection_t *disp = NULL;
        disp = xcb_connect(entrance_config->command.xdisplay, NULL);
#ifdef HAVE_PAM
        PT("pam init");
        char tty_name[16];
        snprintf(tty_name, sizeof(tty_name), "tty%u", entrance_config->command.vtnr);
        entrance_pam_start(0, "entrance-autologin", tty_name, entrance_config->autologin_login);
#endif
        PT("login user");
        entrance_session_start(0,
                               entrance_config->command.xdisplay,
                               entrance_config->command.vtnr);
        entrance_session_login(0, entrance_config->session, EINA_TRUE);
        sleep(30);
        xcb_disconnect(disp);
        PT("keyboard init");
        entrance_keyboard_init();
        _entrance_session_wait(0);
        _entrance_autologin_lock_del();
 
        if(!_entrance_signal)
          {
             _entrance_autologin = EINA_FALSE;
             _entrance_uid_gid_init();
             _entrance_start_client(0, entrance_config->command.xdisplay);
          }
     }

   PT("action init");
   entrance_action_init();
   PT("server init");
   entrance_server_init(_entrance_uid, _entrance_gid);
   PT("starting main loop");
   ecore_main_loop_begin();
#ifdef HAVE_LOGIND
   entrance_logind_monitor_stop();
#endif
   PT("main loop end");
   _entrance_clients_shutdown();
   entrance_server_shutdown();
   PT("server shutdown");
   entrance_action_shutdown();
   PT("action shutdown");
   entrance_history_shutdown();
   PT("history shutdown");
    if (!_xephyr)
        _entrance_xservers_shutdown();
    for(int i = 0; i < _entrance_seat_count; i++)
    {
        entrance_session_shutdown(i);
        PT("session shutdown for seat%d", i);
    }
    entrance_sessions_shutdown();
#ifdef HAVE_PAM
   entrance_pams_shutdown();
   PT("pam shutdown");
#endif
   PT("ecore shutdown");
   ecore_shutdown();
   _entrance_lock_remove();
   PT("config shutdown");
   entrance_config_shutdown();
   PT("eet shutdown");
   eet_shutdown();
   /* chown root hack due to above setenv("XDG_RUNTIME_DIR", PACKAGE_CACHE, 1); */
   entrance_chown(dirname(_entrance_home_path), 0, 0);
   PT("chown %d:%d %s", 0, 0, _entrance_home_path);
   if(_entrance_home_path)
     free(_entrance_home_path);
   PT("close log and exit\n\n");
   entrance_close_log();
   efreet_shutdown();
   return 0;
}

