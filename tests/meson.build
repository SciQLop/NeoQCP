# Under ASan: catch use of a stack event after its handler returned, and fill freed memory so that
# Qt code (not instrumented) reading a deleted widget crashes instead of reading stale data.
tests_env = environment()
if 'address' in get_option('b_sanitize')
    tests_env.append('ASAN_OPTIONS',
                     'halt_on_error=1:abort_on_error=1:print_summary=1:'
                     + 'detect_stack_use_after_return=1:max_free_fill_size=1048576:free_fill_byte=190',
                     separator: ':')
endif

subdir('auto')
if get_option('with_third_party_tests')
    subdir('third-party')
endif
subdir('benchmark')
subdir('manual')
subdir('big_data_for_tracy')
subdir('perf')

# The documented option style is a partial designated initialiser: a member without a default of its
# own makes a user's program warn under -Wextra, so this target builds that form with the warning as
# an error.
initialisers = executable('options-initialisers', 'initialisers/options-initialisers.cpp',
                          dependencies: [NeoQCP_dep],
                          override_options: ['warning_level=3'],
                          cpp_args: meson.get_compiler('cpp').get_supported_arguments(
                              ['-Werror=missing-field-initializers']))
test('test-options-initialisers', initialisers, timeout: 30,
     env: environment({'QT_QPA_PLATFORM': 'offscreen'}))

# Guards the signal rules of M4a: direct emits outside the allow-list, overloaded signal names.
test('check-signals',
     python3,
     args: [meson.project_source_root() / 'tools' / 'check-signals.py',
            meson.project_source_root() / 'src'])

# Guards the 3.0 call style: the 2.x spellings the migration removed stay out of the examples.
test('check-old-idioms',
     python3,
     args: [meson.project_source_root() / 'tests' / 'check-old-idioms.py',
            meson.project_source_root()],
     timeout: 120)

# Guards the [[nodiscard]] rule: every public value-returning declaration in src is marked, or exempt.
test('check-nodiscard',
     python3,
     args: [meson.project_source_root() / 'tests' / 'check-nodiscard.py',
            meson.project_source_root()],
     timeout: 120)

# Every picture of the guide has its place in the online gallery.
test('check-gallery',
     python3,
     args: [meson.project_source_root() / 'examples' / 'wasm-gallery' / 'catalogue.py',
            meson.project_source_root()])

# A shared build on Windows hides a class without QCP_LIB_DECL.
test('check-exports',
     python3,
     args: [meson.project_source_root() / 'tests' / 'check-exports.py',
            meson.project_source_root()],
     timeout: 120)
