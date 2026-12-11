native_llvm_path = get_option('native_llvm_path')

if not native_llvm_path.startswith('/')
  # Meson only allows relative include paths in case the toolchains are located inside
  # of the project source root, so handle that here.
  llvm_include_path_darwin = include_directories(join_paths('../../..', native_llvm_path, 'include'))
  native_llvm_path = join_paths(meson.project_source_root(), native_llvm_path)
else
  llvm_include_path_darwin = include_directories(join_paths(native_llvm_path, 'include'))
endif

llvm_config_darwin = find_program(join_paths(native_llvm_path, 'bin', 'llvm-config'))
llvm_sys_libs_darwin = run_command(
  llvm_config_darwin, '--system-libs', '--link-static', 'bitwriter', 'passes', check : true
).stdout().strip().split()

llvm_ld_flags_darwin = [
  '-L'+join_paths(native_llvm_path, 'lib'),
] + llvm_sys_libs_darwin

airconv_lib_darwin = static_library('airconv', airconv_src,
  include_directories : [ mullion_include_path, llvm_include_path_darwin ],
  cpp_args            : [ airconv_args ],
  dependencies        : [ dxbc_parser_native_dep ],
  link_args           : llvm_ld_flags_darwin,
  native              : mullion_crossbuild
)

airconv_dep_darwin = declare_dependency(
  link_with           : [ airconv_lib_darwin ],
  include_directories : [ mullion_include_path, include_directories('..') ],
  link_args           : [ llvm_ld_flags_darwin, llvm_deps ] # meh
)

executable('airconv', airconv_src + airconv_cli_src,
  include_directories : [ mullion_include_path, llvm_include_path_darwin ],
  cpp_args            : [ airconv_args ],
  dependencies        : [ dxbc_parser_native_dep ],
  link_args           : [ '-Wl,-dead_strip', llvm_ld_flags_darwin, llvm_deps ],
  native              : mullion_crossbuild
)
