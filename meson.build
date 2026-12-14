project('SmoothUV', 'cpp',
  default_options : ['buildtype=release', 'b_ndebug=if-release', 'cpp_std=c++17'],
  meson_version : '>=0.51.0',
  version : '1.2.0'
)

# Prefer system VapourSynth headers, fall back to the vendored API 4 headers.
system_vs_dep = dependency('vapoursynth', version : '>=55', required : false)
if system_vs_dep.found()
  vapoursynth_dep = system_vs_dep.partial_dependency(compile_args : true, includes : true)
else
  vapoursynth_dep = declare_dependency(include_directories : include_directories('include/vapoursynth'))
endif

cxx = meson.get_compiler('cpp')
msvc = cxx.get_argument_syntax() == 'msvc'
clang_cl = cxx.get_id() == 'clang-cl'
if not msvc
  add_project_arguments('-Wall', '-Wextra', '-Wshadow', language : 'cpp')
endif

sources = ['src/SmoothUV.cpp', 'src/kernels.cpp']

# C++, SSE2 (x86) and NEON (AArch64) build with the baseline instruction set; AVX2 in its own library with its
# own flags. All give the same bytes; kernels.cpp picks one at runtime.
cpu = host_machine.cpu_family()
simd_args = []
simd_libs = []
if cpu in ['x86', 'x86_64']
  simd_args += '-DSMOOTHUV_X86'
  if not msvc
    add_project_arguments('-mfpmath=sse', '-msse2', language : 'cpp')
  endif
  simd_libs += static_library('kernels_avx2', 'src/kernels_avx2.cpp',
    cpp_args : simd_args + ((msvc and not clang_cl) ? ['/arch:AVX2'] : ['-mavx2']),
    gnu_symbol_visibility : 'hidden',
    pic : true
  )
elif cpu == 'aarch64'
  simd_args += '-DSMOOTHUV_NEON'
endif

# VapourSynth only autoloads *.dylib on macOS, while Meson defaults to *.so for modules.
suffix = host_machine.system() == 'darwin' ? 'dylib' : []

if get_option('python_package')
  # Same layout as the VapourSynth PyPI package autoloads from: site-packages/vapoursynth/plugins
  py = import('python').find_installation(pure : false)
  install_dir = join_paths(py.get_install_dir(), 'vapoursynth', 'plugins')
else
  libdir = join_paths(get_option('prefix'), get_option('libdir'))
  if system_vs_dep.found()
    libdir = system_vs_dep.get_variable(pkgconfig : 'libdir', default_value : libdir)
  endif
  install_dir = join_paths(libdir, 'vapoursynth')
endif

shared_module('smoothuv', sources,
  cpp_args : simd_args,
  link_with : simd_libs,
  dependencies : [vapoursynth_dep, cxx.find_library('m', required : false)],
  install : true,
  install_dir : install_dir,
  name_suffix : suffix,
  gnu_symbol_visibility : 'hidden'
)
