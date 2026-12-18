#include <stdio.h>
#include <string.h>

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

static void
_free_images(Eina_List *images)
{
   Entrance_Image *img;

   EINA_LIST_FREE(images, img)
     {
        eina_stringshare_del(img->path);
        free(img);
     }
}

START_TEST(entrance_image_test_user_missing)
{
   ck_assert_ptr_eq(entrance_image_user_icons(NULL), NULL);
   ck_assert_ptr_eq(entrance_image_user_backgrounds(NULL), NULL);
   ck_assert_ptr_eq(entrance_image_user_icons("no-such-entrance-user"), NULL);
   ck_assert_ptr_eq(entrance_image_user_backgrounds("no-such-entrance-user"), NULL);
}
END_TEST

START_TEST(entrance_image_test_system_filter)
{
   char icons[PATH_MAX];
   char backgrounds[PATH_MAX];
   char path[PATH_MAX];
   char nested[PATH_MAX];
   Eina_List *found;
   Eina_List *l;
   Entrance_Image *img;
   int keep = 0;
   int rejected = 0;

   _join(icons, sizeof(icons), PACKAGE_DATA_DIR, "icons");
   _join(backgrounds, sizeof(backgrounds), PACKAGE_DATA_DIR, "backgrounds");
   ck_assert(ecore_file_mkpath(icons));
   ck_assert(ecore_file_mkpath(backgrounds));

   _join(path, sizeof(path), icons, "keep.png");
   _write_file(path, "not-really-a-png");
   _join(path, sizeof(path), icons, "skip.txt");
   _write_file(path, "nope");
   _join(path, sizeof(path), icons, ".hidden.png");
   _write_file(path, "hidden");
   _join(nested, sizeof(nested), icons, "nested");
   ck_assert(ecore_file_mkpath(nested));
   _join(path, sizeof(path), nested, "nested.png");
   _write_file(path, "nested");

   _join(path, sizeof(path), backgrounds, "keep.jpg");
   _write_file(path, "not-really-a-jpg");

   found = entrance_image_system_icons();
   EINA_LIST_FOREACH(found, l, img)
     {
        if (!img->path)
          continue;
        if (strstr(img->path, "keep.png"))
          keep = 1;
        if (strstr(img->path, "skip.txt") ||
            strstr(img->path, ".hidden.png") ||
            strstr(img->path, "nested.png"))
          rejected = 1;
     }
   _free_images(found);
   ck_assert_int_eq(keep, 1);
   ck_assert_int_eq(rejected, 0);

   keep = 0;
   found = entrance_image_system_backgrounds();
   EINA_LIST_FOREACH(found, l, img)
     {
        if (img->path && strstr(img->path, "keep.jpg"))
          keep = 1;
     }
   _free_images(found);
   ck_assert_int_eq(keep, 1);
}
END_TEST

Suite *
image_suite(void)
{
   Suite *s;
   TCase *tc;

   s = suite_create("Entrance Image Tests");
   tc = tcase_create("image");
   tcase_add_test(tc, entrance_image_test_user_missing);
   tcase_add_test(tc, entrance_image_test_system_filter);
   suite_add_tcase(s, tc);
   return s;
}
