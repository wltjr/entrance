#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "entrance_tests.h"

static void
_join(char *dest, size_t destlen, const char *dir, const char *name)
{
   size_t dlen;
   size_t nlen;

   dlen = strlen(dir);
   nlen = strlen(name);
   ck_assert_uint_lt(dlen + nlen + 2, destlen);
   memcpy(dest, dir, dlen);
   dest[dlen] = '/';
   memcpy(dest + dlen + 1, name, nlen + 1);
}

static void
_write_file(const char *path, const char *text)
{
   FILE *f;

   f = fopen(path, "w");
   ck_assert_ptr_ne(f, NULL);
   fputs(text, f);
   fclose(f);
}

static char *
_temp_dir(void)
{
   char tmpl[] = "/tmp/entrance-desk-XXXXXX";
   char *dir;

   dir = mkdtemp(tmpl);
   ck_assert_ptr_ne(dir, NULL);
   return strdup(dir);
}

static const Entrance_Xsession *
_desktop_find(const char *name)
{
   const Entrance_Xsession *xsession;
   Eina_List *l;

   EINA_LIST_FOREACH(entrance_desktop_list_get(), l, xsession)
     {
        if (xsession->name && !strcmp(xsession->name, name))
          return xsession;
     }
   return NULL;
}

static void
_desktop_setup(void)
{
   entrance_desktop_shutdown();
}

static void
_desktop_teardown(void)
{
   entrance_desktop_shutdown();
}

START_TEST(entrance_desktop_test_scan_sort_wayland)
{
   char *root;
   char wayland[PATH_MAX];
   char xsessions[PATH_MAX];
   char path[PATH_MAX];
   const Entrance_Xsession *alpha;
   const Entrance_Xsession *zed;
   const Entrance_Xsession *first;
   const Entrance_Xsession *second;

   root = _temp_dir();
   _join(wayland, sizeof(wayland), root, "wayland-sessions");
   _join(xsessions, sizeof(xsessions), root, "xsessions");
   ck_assert(ecore_file_mkpath(wayland));
   ck_assert(ecore_file_mkpath(xsessions));

   _join(path, sizeof(path), wayland, "zed.desktop");
   _write_file(path,
               "[Desktop Entry]\n"
               "Type=XSession\n"
               "Name=Zed\n"
               "Exec=/usr/bin/true\n");
   _join(path, sizeof(path), xsessions, "alpha.desktop");
   _write_file(path,
               "[Desktop Entry]\n"
               "Type=Application\n"
               "Name=alpha\n"
               "Exec=/usr/bin/false\n"
               "Icon=test-icon\n");
   _join(path, sizeof(path), xsessions, "zed-again.desktop");
   _write_file(path,
               "[Desktop Entry]\n"
               "Type=XSession\n"
               "Name=Zed\n"
               "Exec=/bin/false\n");
   _join(path, sizeof(path), xsessions, "empty.desktop");
   _write_file(path,
               "[Desktop Entry]\n"
               "Type=Application\n"
               "Name=Empty\n");
   _join(path, sizeof(path), xsessions, "notes.txt");
   _write_file(path, "not a desktop file\n");

   entrance_desktop_scan(NULL);
   entrance_desktop_scan("/tmp/entrance-desk-missing");
   ck_assert_ptr_eq(entrance_desktop_list_get(), NULL);

   entrance_desktop_scan(wayland);
   entrance_desktop_scan(xsessions);

   ck_assert_int_eq(eina_list_count(entrance_desktop_list_get()), 2);
   alpha = _desktop_find("alpha");
   zed = _desktop_find("Zed");
   ck_assert_ptr_ne(alpha, NULL);
   ck_assert_ptr_ne(zed, NULL);
   ck_assert_str_eq(alpha->command, "/usr/bin/false");
   ck_assert_str_eq(alpha->icon, "test-icon");
   ck_assert(!alpha->is_wayland);
   ck_assert_str_eq(zed->command, "/usr/bin/true");
   ck_assert_ptr_eq(zed->icon, NULL);
   ck_assert(zed->is_wayland);
   ck_assert_ptr_eq(_desktop_find("Empty"), NULL);
   ck_assert(!entrance_desktop_is_wayland(NULL));
   ck_assert(!entrance_desktop_is_wayland("missing"));
   ck_assert(!entrance_desktop_is_wayland("alpha"));
   ck_assert(entrance_desktop_is_wayland("Zed"));

   first = eina_list_data_get(entrance_desktop_list_get());
   second = eina_list_data_get(eina_list_next(entrance_desktop_list_get()));
   ck_assert_str_eq(first->name, "alpha");
   ck_assert_str_eq(second->name, "Zed");

   ecore_file_recursive_rm(root);
   free(root);
}
END_TEST

START_TEST(entrance_desktop_test_command_fallback)
{
   char *root;
   char home[PATH_MAX];
   char xinitrc[PATH_MAX];
   char xsession[PATH_MAX];
   const char *cmd;

   root = _temp_dir();
   _join(home, sizeof(home), root, "home");
   ck_assert(ecore_file_mkpath(home));
   _join(xinitrc, sizeof(xinitrc), home, ".xinitrc");
   _join(xsession, sizeof(xsession), home, ".Xsession");
   _write_file(xinitrc, "#!/bin/sh\ntrue\n");
   ck_assert_int_eq(chmod(xinitrc, 0755), 0);

   cmd = entrance_desktop_command_get(home, NULL);
   ck_assert_str_eq(cmd, xinitrc);

   /* no desktop list yet, so the name is ignored and .xinitrc is used alone */
   cmd = entrance_desktop_command_get(home, "missing");
   ck_assert_str_eq(cmd, xinitrc);

   ck_assert_int_eq(chmod(xinitrc, 0644), 0);
   _write_file(xsession, "#!/bin/sh\ntrue\n");
   ck_assert_int_eq(chmod(xsession, 0755), 0);
   cmd = entrance_desktop_command_get(home, NULL);
   ck_assert_str_eq(cmd, xsession);

   ck_assert_int_eq(unlink(xinitrc), 0);
   ck_assert_int_eq(unlink(xsession), 0);
   cmd = entrance_desktop_command_get(home, NULL);
   if (ecore_file_exists("/etc/X11/xinit/xinitrc"))
     ck_assert_str_eq(cmd, "sh /etc/X11/xinit/xinitrc");
   else
     ck_assert_ptr_eq(cmd, NULL);

   ecore_file_recursive_rm(root);
   free(root);
}
END_TEST

START_TEST(entrance_desktop_test_command_from_list)
{
   char *root;
   char wayland[PATH_MAX];
   char home[PATH_MAX];
   char xinitrc[PATH_MAX];
   char path[PATH_MAX];
   const char *cmd;

   root = _temp_dir();
   _join(wayland, sizeof(wayland), root, "wayland-sessions");
   _join(home, sizeof(home), root, "home");
   ck_assert(ecore_file_mkpath(wayland));
   ck_assert(ecore_file_mkpath(home));
   _join(path, sizeof(path), wayland, "zed.desktop");
   _write_file(path,
               "[Desktop Entry]\n"
               "Type=XSession\n"
               "Name=Zed\n"
               "Exec=/usr/bin/true\n");
   entrance_desktop_scan(wayland);

   cmd = entrance_desktop_command_get(home, "Zed");
   ck_assert_str_eq(cmd, "/usr/bin/true");

   _join(xinitrc, sizeof(xinitrc), home, ".xinitrc");
   _write_file(xinitrc, "#!/bin/sh\ntrue\n");
   ck_assert_int_eq(chmod(xinitrc, 0755), 0);
   cmd = entrance_desktop_command_get(home, "missing");
   ck_assert_str_eq(cmd, xinitrc);

   ecore_file_recursive_rm(root);
   free(root);
}
END_TEST

START_TEST(entrance_desktop_test_init_sorted)
{
   const Entrance_Xsession *prev = NULL;
   const Entrance_Xsession *xsession;
   Eina_List *l;

   entrance_desktop_init();
   EINA_LIST_FOREACH(entrance_desktop_list_get(), l, xsession)
     {
        ck_assert_ptr_ne(xsession->name, NULL);
        ck_assert_ptr_ne(xsession->command, NULL);
        if (prev)
          ck_assert_int_le(strcasecmp(prev->name, xsession->name), 0);
        prev = xsession;
     }
}
END_TEST

Suite *
desktop_suite(void)
{
   Suite *s;
   TCase *tc;

   s = suite_create("Entrance Desktop Tests");
   tc = tcase_create("desktop");
   tcase_add_checked_fixture(tc, _desktop_setup, _desktop_teardown);
   tcase_add_test(tc, entrance_desktop_test_scan_sort_wayland);
   tcase_add_test(tc, entrance_desktop_test_command_fallback);
   tcase_add_test(tc, entrance_desktop_test_command_from_list);
   tcase_add_test(tc, entrance_desktop_test_init_sorted);
   suite_add_tcase(s, tc);
   return s;
}
