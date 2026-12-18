#ifndef ENTRANCE_TESTS_H_
#define ENTRANCE_TESTS_H_

#include <check.h>
#include <pwd.h>
#include <string.h>
#include <unistd.h>

#include "../../../src/daemon/entrance.h"

static inline void
_entrance_test_user_store(char *name, size_t size, const char *src)
{
   size_t len = strlen(src);

   if (len >= size)
     {
        src = "nobody";
        len = strlen(src);
     }
   memcpy(name, src, len + 1);
}

/* ubuntu when that account exists (the CI image), otherwise the current user. */
static inline const char *
entrance_test_user(void)
{
   static char name[256];
   struct passwd pwd_buf;
   struct passwd *pwd = NULL;
   char buf[4096];

   if (name[0])
     return name;
   if (getpwnam_r("ubuntu", &pwd_buf, buf, sizeof(buf), &pwd) == 0 && pwd)
     {
        _entrance_test_user_store(name, sizeof(name), pwd->pw_name);
        return name;
     }
   pwd = NULL;
   if (getpwuid_r(geteuid(), &pwd_buf, buf, sizeof(buf), &pwd) == 0 && pwd)
     {
        _entrance_test_user_store(name, sizeof(name), pwd->pw_name);
        return name;
     }
   _entrance_test_user_store(name, sizeof(name), "nobody");
   return name;
}

/**
 * @brief Entrance Pam functions test suite
 *
 * @return Suite* suite containing test functions
 */
Suite *pam_suite(void);

/**
 * @brief Entrance Session functions test suite
 *
 * @return Suite* suite containing test functions
 */
Suite *session_suite(void);

/**
 * @brief System and user image pool lookup
 *
 * @return Suite* suite containing test functions
 */
Suite *image_suite(void);

/**
 * @brief Desktop file scan and command lookup
 *
 * @return Suite* suite containing test functions
 */
Suite *desktop_suite(void);

#endif /* ENTRANCE_TESTS_H_ */
