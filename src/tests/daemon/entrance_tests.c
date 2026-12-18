#include <Ecore.h>
#include <Ecore_File.h>

#include "entrance_tests.h"

static int
_run_suite(Suite *suite)
{
    SRunner *runner;
    int failed;

    runner = srunner_create(suite);
    srunner_run_all(runner, CK_NORMAL);
    failed = srunner_ntests_failed(runner);
    srunner_free(runner);
    return failed;
}

int main(void)
{
    int failed = 0;

    eina_init();
    /* UPower and hostname1 open the system bus. meson test runs before dbus. */
    ecore_app_no_system_modules();
    ecore_init();
    ecore_file_init();
    eina_log_color_disable_set(EINA_FALSE); // force color logging
    eina_log_threads_enable();
    _entrance_log = eina_log_domain_register("entrance", EINA_COLOR_CYAN);
    eina_log_domain_level_set("entrance", 5);

    failed += _run_suite(image_suite());
#ifdef HAVE_PAM
    failed += _run_suite(pam_suite());
#endif
    failed += _run_suite(desktop_suite());
    failed += _run_suite(session_suite());

    ecore_file_shutdown();
    ecore_shutdown();
    eina_shutdown();

    return (failed == 0) ? EXIT_SUCCESS : EXIT_FAILURE;
}
