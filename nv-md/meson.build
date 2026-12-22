# SPDX-License-Identifier: MIT
# Compila sozinha (meson setup build nv-md) ou como subprojeto.
project('nv-md', 'cpp', version: '1', license: 'MIT', meson_version: '>= 1.1.0',
        default_options: ['cpp_std=c++20', 'warning_level=2'])

md4c = dependency('md4c')
inc = include_directories('include')

nv_md_lib = static_library('nv-md',
  'src/prepare.cpp', 'src/tree.cpp', 'src/extend.cpp', 'src/ranges.cpp', 'src/parse.cpp',
  'src/math.cpp', 'src/capi.cpp',
  include_directories: inc, dependencies: md4c, pic: true)

nv_md_dep = declare_dependency(link_with: nv_md_lib, include_directories: inc, dependencies: md4c)

test('nv-md', executable('test-nv-md', 'test/test_nv_md.cpp', dependencies: nv_md_dep),
     args: [meson.current_source_dir() / 'test' / 'amostra.md'], suite: 'nv-md')
