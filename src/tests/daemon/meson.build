inc = include_directories('.')

test_deps = [check_dep, deps, ecore_x]
test_incs = [inc, top_inc]
test_sources = [
    '../../../src/daemon/entrance_session_utils.h',
    '../../../src/daemon/entrance_session_utils.c',
    '../../../src/daemon/entrance_image.h',
    '../../../src/daemon/entrance_image.c',
    '../../../src/daemon/entrance_desktop.h',
    '../../../src/daemon/entrance_desktop.c',
    'entrance_tests.h',
    'entrance_tests.c',
    'entrance_session_tests.c',
    'entrance_image_tests.c',
    'entrance_desktop_tests.c'
]

if has_pam
	test_deps += [pam_dep]
	test_incs += [pam_inc]
    test_sources += [
        '../../../src/daemon/entrance_pam.h',
        '../../../src/daemon/entrance_pam.c',
        'entrance_pam_tests.c'
    ]
endif

entrance_tests = executable('entrance_tests', 
    sources             : test_sources,
    include_directories : test_incs,
    dependencies        : test_deps,
    win_subsystem       : 'console',
    install             : false
)

test('unit tests', entrance_tests, timeout : 120)
