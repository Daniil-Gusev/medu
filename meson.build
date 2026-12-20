project('medu', 'cpp',
    version: '0.1.0',
    default_options: ['cpp_std=c++20', 'buildtype=plain', 'warning_level=3', 'unity=on', 'b_vscrt=static_from_buildtype']
)

cpp = meson.get_compiler('cpp')
host_system = host_machine.system()
project_args = []
dependencies = []

cpu = host_machine.cpu_family()
py3 = find_program('python3')

wx_modules = ['core', 'base', 'adv']
if get_option('with_webview') == true
    wx_modules += 'webview'
endif

wx_dep = dependency('wxwidgets', required: true, modules: wx_modules)
dependencies += wx_dep

std_filesystem_available = cpp.links('''
#if defined(__APPLE__)
#include <Availability.h>
#endif
#include <filesystem>
#if defined(__APPLE__) && defined(__MAC_OS_X_VERSION_MIN_REQUIRED) && \
    __MAC_OS_X_VERSION_MIN_REQUIRED < 101500
#error std::filesystem requires macOS 10.15
#endif
int main() {
    std::error_code error;
    const std::filesystem::path path(".");
    std::filesystem::exists(path, error);
    return 0;
}
''', name: 'std::filesystem')
if not std_filesystem_available
    project_args += '-DMEDU_USE_GHC_FILESYSTEM'
endif

sqlite_opt = get_option('sqlite')
if sqlite_opt == 'builtin'
    sqlite_sub = subproject('sqlite3', default_options: ['default_library=static', 'optimization=2', 'warning_level=3'])
    sqlite_dep = sqlite_sub.get_variable('sqlite3_dep')
elif sqlite_opt == 'system'
    sqlite_dep = dependency('sqlite3', required: true, allow_fallback: false)
else
    sqlite_dep = dependency('sqlite3', required: true, fallback: ['sqlite3', 'sqlite3_dep'], default_options: ['default_library=static', 'optimization=2', 'warning_level=3'])
endif
dependencies += sqlite_dep

if host_system == 'linux'
    wx_has_move_to_trash = cpp.compiles('''
#include <wx/filefn.h>
#ifndef wxHAS_MOVE_TO_TRASH
#error wxMoveToTrash is not available
#endif
int main() { return 0; }
''', dependencies: wx_dep)
    if not wx_has_move_to_trash
        gio_dep = dependency('gio-2.0', required: false)
        if gio_dep.found()
            dependencies += gio_dep
            project_args += '-DMEDU_USE_GIO_TRASH'
        endif
    endif
endif

if host_system == 'darwin'
    dependencies += dependency('appleframeworks', modules: ['CoreFoundation', 'Security'])
endif

git = find_program('git', required: false)
git_rev = 'unknown'
if git.found()
    git_rev = run_command(git, 'rev-parse', '--short', 'HEAD', check: false).stdout().strip()
endif

subdir('packaging')

conf_data = configuration_data()
conf_data.set('PROJECT_NAME',     meson.project_name())
conf_data.set('PROJECT_VERSION',  meson.project_version())
conf_data.set('PROJECT_REVISION', git_rev)
conf_data.set('APP_VENDOR',       vendor_name)
conf_data.set('APP_DESCRIPTION',  app_description)
conf_data.set('APP_COPYRIGHT',    '(c) ' + copyright_year + ' ' + copyright_holder)

version_cpp = configure_file(
    input: 'src/version.cpp.in',
    output: 'version.cpp',
    configuration: conf_data
)

platform_sources = []

if host_system == 'windows'
    windows = import('windows')
    wx_cxxflags = wx_dep.get_variable(configtool: 'cxxflags').split()
    windres_args = wx_cxxflags + ['-I' + meson.project_source_root()]
    platform_sources += windows.compile_resources(
        'packaging/windows/app.rc',
        args: windres_args
    )
endif

main_sources = files(
    'src/ui/app.cpp',
    'src/ui/appframe.cpp',
    'src/ui/format.cpp',
    'src/ui/mainframe.cpp',
    'src/ui/mainpanel.cpp',
    'src/ui/scanframe.cpp',
    'src/ui/scanpanel.cpp',
    'src/core/drive_info.cpp',
    'src/core/mount_policy.cpp',
    'src/core/protected_paths.cpp',
    'src/core/scan_database.cpp',
    'src/core/disk_scanner.cpp',
    'src/core/elevated_scanner.cpp',
    'src/core/elevated_helper.cpp',
    'src/core/trash.cpp',
)

if host_system == 'windows'
    main_sources += files('src/ui/tree_ctrl.cpp', 'src/ui/list_ctrl.cpp')
else
    main_sources += files('src/ui/tree_dataview.cpp', 'src/ui/list_dataview.cpp')
endif
use_pch = get_option('b_pch')
pch_headers = []
if use_pch
    pch_headers = ['src/pch.h']
endif

bundle_name = meson.project_name()
app_ex = executable(bundle_name,
    [main_sources, platform_sources, version_cpp],
    include_directories: include_directories('src'),
    dependencies: dependencies,
    cpp_args: project_args,
    cpp_pch: pch_headers,
    win_subsystem: 'windows',
    install: true
)

helper_sources = [
        'src/helper/scan_helper.cpp',
        'src/core/disk_scanner.cpp',
        'src/core/mount_policy.cpp',
        'src/core/scan_database.cpp',
        'src/core/protected_paths.cpp',
]
helper_ex = executable(bundle_name + '-helper',
    helper_sources,
    include_directories: include_directories('src'),
    dependencies: dependencies,
    cpp_args: project_args,
    cpp_pch: pch_headers,
    win_subsystem: 'console',
    install: true
)

dep_check_tool = ''
dep_check_kind = ''
dep_check_wx_libs = []

if host_system == 'windows'
    if cpp.get_id() in ['msvc', 'clang-cl']
        dep_check_kind = 'dumpbin'
        dep_check_prog = find_program('dumpbin', required: false)
    else
        dep_check_kind = 'objdump'
        dep_check_prog = find_program('objdump', required: false)
    endif
    if dep_check_prog.found()
        dep_check_tool = dep_check_prog.full_path()
    endif
elif host_system == 'linux'
    dep_check_kind = 'ldd'
    dep_check_prog = find_program('ldd', required: false)
    if dep_check_prog.found()
        dep_check_tool = dep_check_prog.full_path()
    endif
    wx_libs_flags = wx_dep.get_variable(configtool: 'libs', default_value: '').split()
    foreach flag : wx_libs_flags
        if flag.startswith('-lwx')
            dep_check_wx_libs += flag.substring(2)
        endif
    endforeach
endif

pkg_build_dir = ''
if host_system == 'darwin'
    subdir('packaging/macos')
elif host_system == 'windows'
    subdir('packaging/windows')
elif host_system == 'linux'
    subdir('packaging/linux')
endif

run_target('package',
    command: [
        py3,
        meson.project_source_root() / 'packaging' / 'package.py',
        bundle_name,
        meson.project_version(),
        meson.project_build_root(),
        meson.project_source_root(),
        host_system,
        get_option('prefix')
    ],
    env: [
        'DEP_CHECK_TOOL=' + dep_check_tool,
        'DEP_CHECK_KIND=' + dep_check_kind,
        'DEP_CHECK_WX_LIBS=' + ':'.join(dep_check_wx_libs),
        'TARGET_ARCH=' + cpu,
        'PKG_BUILD_DIR=' + pkg_build_dir,
    ]
)

subdir('locale')
