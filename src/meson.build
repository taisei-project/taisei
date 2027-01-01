
version_deps += custom_target('version information',
    command : [preprocess_command, '@INPUT@', '@OUTPUT@'],
    build_by_default : true,
    build_always_stale : true,
    input : 'version_auto.c.in',
    output : 'version_auto.c',
)

taisei_main_src = files('main.c')

if host_machine.system() == 'windows'
    winmod = import('windows')

    icons_dir = join_paths(meson.project_source_root(), 'misc', 'icons')
    icon_main = join_paths(icons_dir, 'taisei.ico')
    icon_replay = join_paths(icons_dir, 'taisei-replay.ico')
    manifest = join_paths(meson.current_source_dir(), 'taisei.manifest')

    rcdefs = [
        '-DICON_MAIN=@0@'.format(icon_main),
        '-DICON_REPLAY=@0@'.format(icon_replay),
        '-DMANIFEST=@0@'.format(manifest),
    ]

    if is_developer_build
        rcdefs += ['-DBUILDTYPE_DEFINE=#define DEBUG_BUILD']
    else
        rcdefs += ['-DBUILDTYPE_DEFINE=#define RELEASE_BUILD']
    endif

    # https://github.com/mesonbuild/meson/issues/4301
    rc_target = custom_target('windows-resource',
        command : [preprocess_command, rcdefs, '@INPUT@', '@OUTPUT@'],
        build_always_stale : true,
        build_by_default : true,
        input : 'taisei.rc.in',
        output : 'taisei.rc',
    )

    taisei_main_src += winmod.compile_resources(
        rc_target,
        depend_files : files(
            'taisei.manifest',
            icon_main,
            icon_replay,
        )
    )

    # msvcrt is dumb and only supports up to c89.
    # with this defined, alternative implementations from mingw for e.g. the
    # printf family of functions will be used, which conform to c11.
    config.set('__USE_MINGW_ANSI_STDIO', 1)
endif

# 'shared_library' can be used to check for missing deps, but the final result
# won't work correctly because of openlibm funnies.
internal_lib_type = 'static_library'

taisei_internal_libs = {}

taisei_common_dep = declare_dependency(
    compile_args : taisei_c_args,
    include_directories : include_directories('.'),
    dependencies : [
        dep_cglm,
        dep_m,
        dep_sdl3,
    ],
)

#
#   libtaisei-base: common low-level utils and data structures
#

base_src = files(
    'color.c',
    'dynarray.c',
    'hashtable.c',
    'hirestime.c',
    'list.c',
    'log.c',
    'log_sdl.c',
    'ringbuf.c',
    'taskmanager.c',
    'thread.c',
    'version.c',
    'zipfile.c',
)

subdir('memory')
subdir('platform')
subdir('util')

base_src += [
    memory_src,
    platform_src,
    util_src,
]

base_deps = [
    dep_crypto,
    memory_deps,
    platform_deps,
    util_deps,
]

libtaisei_base = build_target('taisei-base', base_src,
    target_type : internal_lib_type,
    dependencies : [taisei_common_dep, base_deps],
    c_pch : 'pch/taisei_base.pch.h',
    install : false,
)

taisei_base_dep = declare_dependency(
    dependencies : taisei_common_dep,
    link_with : libtaisei_base,
)

taisei_internal_libs += { 'base' : {
    'lib' : libtaisei_base,
    'dep' : taisei_base_dep,
}}

#
#   libtaisei-iostream: SDL_IOStream extensions
#

subdir('iostream')

libtaisei_iostream = build_target('taisei-iostream', iostream_src,
    target_type : internal_lib_type,
    dependencies : iostream_deps,
    c_pch : 'pch/taisei_iostream.pch.h',
    install : false,
)

taisei_iostream_dep = declare_dependency(
    dependencies : taisei_common_dep,
    link_with : libtaisei_iostream,
)

taisei_internal_libs += { 'iostream' : {
    'lib' : libtaisei_iostream,
    'dep' : taisei_iostream_dep,
}}

#
#   libtaisei-vfs: Virtual File System
#

subdir('vfs')

libtaisei_vfs = build_target('taisei-vfs', vfs_src,
    target_type : internal_lib_type,
    dependencies : vfs_deps,
    c_pch : 'pch/taisei_vfs.pch.h',
    install : false,
)

taisei_vfs_dep = declare_dependency(
    dependencies : taisei_common_dep,
    link_with : libtaisei_vfs,
)

taisei_internal_libs += { 'vfs' : {
    'lib' : libtaisei_vfs,
    'dep' : taisei_vfs_dep,
}}

#
#   libtaisei-shaderlib: shader compilation, translation, and reflection
#

subdir('shaderlib')

libtaisei_shaderlib = build_target('taisei-shaderlib', shaderlib_src,
    target_type : internal_lib_type,
    dependencies : shaderlib_deps,
    c_pch : 'pch/taisei_shaderlib.pch.h',
    install : false,
)

taisei_shaderlib_dep = declare_dependency(
    dependencies : taisei_common_dep,
    link_with : libtaisei_shaderlib,
)

taisei_internal_libs += { 'shaderlib' : {
    'lib' : libtaisei_shaderlib,
    'dep' : taisei_shaderlib_dep,
}}

#
#   libtaisei-pixmap: Image I/O and manipulation
#

subdir('pixmap')

libtaisei_pixmap = build_target('taisei-pixmap', pixmap_src,
    target_type : internal_lib_type,
    dependencies : pixmap_deps,
    c_pch : 'pch/taisei_pixmap.pch.h',
    install : false,
)

taisei_pixmap_dep = declare_dependency(
    dependencies : taisei_common_dep,
    link_with : libtaisei_pixmap,
)

taisei_internal_libs += { 'pixmap' : {
    'lib' : libtaisei_pixmap,
    'dep' : taisei_pixmap_dep,
}}

#
#   libtaisei-engine: framework systems (video, rendering, audio, resources, input, etc.)
#

subdir('audio')
subdir('eventloop')
subdir('filewatch')
subdir('gfx')
subdir('i18n')
subdir('renderer')
subdir('resource')

taisei_engine_deps = [
    taisei_base_dep,
    taisei_iostream_dep,
    taisei_pixmap_dep,
    taisei_shaderlib_dep,
    taisei_vfs_dep,

    audio_deps,
    filewatch_deps,
    renderer_deps,

    dep_basisu_transcoder,
    dep_freetype,
    dep_libunibreak,
    dep_zlib,
    dep_zstd,
]

taisei_engine_src = files(
    'aniplayer.c',
    'config.c',
    'debug_text.c',
    'events.c',
    'framerate.c',
    'gamepad.c',
    'input.c',
    'random.c',
    'transition.c',
    'video.c',
    'video_postprocess.c',
    'watchdog.c',
)

taisei_engine_src += [
    audio_src,
    eventloop_src,
    filewatch_src,
    gfx_src,
    i18n_src,
    renderer_src,
    resource_src,

    # FIXME: these are needed until all libs are isolated in their own root subdirs
    pixmap_engine_src,
]

libtaisei_engine = build_target('taisei-engine', taisei_engine_src, version_deps,
    target_type : internal_lib_type,
    dependencies : taisei_engine_deps,
    c_pch : 'pch/taisei_engine.pch.h',
    install : false,
)

taisei_engine_dep = declare_dependency(
    dependencies : taisei_common_dep,
    link_with : libtaisei_engine,
)

taisei_internal_libs += { 'engine' : {
    'lib' : libtaisei_engine,
    'dep' : taisei_engine_dep,
}}

#
#   libtaisei: everything else (that hasn't been split up yet)
#

taisei_deps = [
    taisei_engine_dep,
    dep_koishi,

    # FIXME: only for library version logging in main.c
    dep_freetype,
    dep_libunibreak,
    dep_zstd,

    dep_zlib,  # main.c, progress.c
]

taisei_src = files(
    'boss.c',
    'cli.c',
    'common_tasks.c',
    'credits.c',
    'dialog.c',
    'difficulty.c',
    'enemy.c',
    'enemy_classes.c',
    'entity.c',
    'gamesession.c',
    # FIXME: move out of gfx/; the rest of gfx/ is in libtaisei-engine
    'gfx/graphics.c',
    'item.c',
    'move.c',
    'player.c',
    'plrmodes.c',
    'portrait.c',
    'progress.c',
    'projectile.c',
    'projectile_prototypes.c',
    'screencap.c',
    'stage.c',
    'stagedraw.c',
    'stageinfo.c',
    'stageobjects.c',
    'stagetext.c',
    'stageutils.c',
    'stats.c',
    'taisei_app.c',
    'transition_rules.c',
)

if is_developer_build
    taisei_src += files(
        'camcontrol.c'
    )
endif

subdir('coroutine')
subdir('cutscenes')
subdir('dialog')
subdir('lasers')
subdir('menu')
subdir('plrmodes')
subdir('replay')
subdir('stages')

taisei_src += [
    coroutine_src,
    cutscenes_src,
    dialog_src,
    lasers_src,
    menu_src,
    plrmodes_src,
    replay_src,
    # NOTE: stages_src added later
]

taisei_libs = []
taisei_libs_deps = []

foreach name, def : taisei_internal_libs
    taisei_libs += def['lib']
    taisei_libs_deps += def['dep']
endforeach

taisei_deps_linkwhole = [
    dep_m_linkwhole
]

if stages_live_reload
    taisei_src += files('dynstage.c')

    # We want this to build fast
    libstages_opts = ['b_lto=false']
    if get_option('optimization') != '0'
        # Don't force a higher optimization level if we're building the project
        # without optimizations
        libstages_opts += ['optimization=g']
    endif

    # Everything is linked into the executable; the module only needs the headers
    taisei_stages_deps = []
    foreach dep : taisei_deps
        taisei_stages_deps += dep.partial_dependency(compile_args : true, includes : true)
    endforeach

    taisei_stages = shared_module('taisei-stages', stages_src,
        dependencies : [taisei_deps_linkwhole, taisei_stages_deps],
        c_args : taisei_c_args,
        c_pch : 'pch/taisei_stages.pch.h',
        build_by_default : true,
        gnu_symbol_visibility : 'hidden',
        override_options : libstages_opts,
    )

    taisei_deps += cc.find_library('dl', required : false)

    # Try to call ninja directly; `meson compile` adds a significant start delay

    build_root = meson.project_build_root()
    is_ninja = meson.backend() == 'ninja'
    ninja_prog = is_ninja ? find_program('ninja', 'ninja-build', 'samu', required : false) : disabler()

    if ninja_prog.found()
        taisei_stages_compile_command = [
            ninja_prog, '-C', build_root, '-v',
            fs.relative_to(taisei_stages.full_path(), build_root),
        ]
    else
        taisei_stages_compile_command = [
            find_program('meson'), 'compile', '-C', build_root, '-v', taisei_stages.name(),
        ]
    endif

    r = run_command(format_array_command, taisei_stages_compile_command, check : true)

    config.set_quoted('TAISEI_BUILDCONF_DYNSTAGE_LIB', taisei_stages.full_path())
    config.set_quoted('TAISEI_BUILDCONF_DYNSTAGE_SRCROOT', stages_srcdir)
    config.set('TAISEI_BUILDCONF_DYNSTAGE_REBUILD_CMD', r.stdout().strip())
else
    taisei_src += files('dynstage_stub.c')
    taisei_src += stages_src
endif

configure_file(configuration : config, output : 'build_config.h')

do_link_check = (get_option('linkcheck_internal_libs')
    .require(host_machine.system() not in ['emscripten', 'nx'],
        error_message : 'linkcheck_internal_libs doesn\'t work on @0@'.format(host_machine.system()))
    .require(get_option('b_staticpic'),
        error_message : 'linkcheck_internal_libs requires b_staticpic=true')
    .require(get_option('b_sanitize') == 'none',
        error_message : 'linkcheck_internal_libs requires b_sanitize=none')
    .enable_auto_if(is_developer_build)).enabled()
do_link_check = do_link_check and internal_lib_type == 'static_library'

if do_link_check
    foreach name, def : taisei_internal_libs
        shared_library(f'taisei-@name@-linkcheck',
            link_whole : def['lib'],
            dependencies : [taisei_deps_linkwhole, def['dep']],
            override_options : ['b_lundef=true'],
            build_by_default : true,
            install : false,
            link_args : taisei_link_args,
        )
    endforeach
endif

taisei_basename = (macos_app_bundle ? 'Taisei' : 'taisei')
have_libtaisei = false
have_taisei_exe = false
have_debug_syms_target = false

if host_machine.system() == 'emscripten'
    if get_option('b_staticpic')
        warning('b_staticpic is not compatible with the LLVM WebAssembly backend')
    endif

    # Asyncify instrumentation is very overzealous by default.
    # This crazy list is not exhaustive, but still helps us reduce code size quite a bit.
    # Link with -s ASYNCIFY_ADVISE to see what gets instrumented.
    asyncify_ignore = [
        '*printf',
        'AlphaApplyFilter',
        'ApplyInverseTransforms',
        'Bezier_*',
        'DecodeImageData',
        'DoUVTransform',
        'EmitFancyRGB',
        'EmitRescaledAlphaRGB',
        'EmitRescaledRGB',
        'EmitSampledRGB',
        'Emscripten_*',
        'FT_*',
        'FlushRenderCommands',
        'ReconstructRow',
        'SDL_*',
        'T1_*',
        'TT_*',
        'VP8*',
        'VP8ExitCritical',
        'WebP*',
        'ZSTD_*',
        '__*',
        '__ftello_unlocked',
        '__fwritex',
        '__shgetc',
        '__toread',
        '__vfprintf_internal',
        '_dynarray_*',
        '_ht_*',
        '_taisei_log*',
        '_text_draw',
        'af_*',
        'afm_*',
        'apply_kerning',
        'astream_*',
        'basist*',
        'camera3d_*',
        'cf2_*',
        'cff_*',
        'deflate*',
        'fbmgr_*',
        'fclose',
        'fread',
        'ft_*',
        'gamepad_*',
        'get_glyph',
        'gl33_*',
        'glcommon_*',
        'gles30_*',
        'hash_bucket',
        'ht_*',
        'inflate*',
        'log_*',
        'log_internal',
        'op_get_next_page',
        'op_seek_helper',
        'pfr_*',
        'pixmap_*',
        'png_*',
        'printf_core',
        'px_*',
        'qsort',
        'sfnt_*',
        'sift',
        'stdio_*',
        'strtox',
        't1_*',
        't42_*',
        'tt_*',
        'vfs_decref',
        'wrapper_cmp',
    ]

    em_debug = is_debug_build
    em_link_outputs = []
    em_link_output_suffixes = ['js', 'wasm']  # first element is significant
    em_data_dir = config.get_unquoted('TAISEI_BUILDCONF_DATA_PATH')
    em_common_args = []
    em_link_args = [
        '-O@0@'.format(get_option('optimization')),
        '-s', 'ALLOW_MEMORY_GROWTH=1',
        '-s', 'ASYNCIFY_REMOVE=@0@'.format(','.join(asyncify_ignore)),
        '-s', 'AUTO_ARCHIVE_INDEXES=0',
        '-s', 'AUTO_JS_LIBRARIES=0',
        '-s', 'AUTO_NATIVE_LIBRARIES=0',
        '-s', 'DEFAULT_LIBRARY_FUNCS_TO_INCLUDE=["$autoResumeAudioContext"]',
        '-s', 'DYNAMIC_EXECUTION=0',
        '-s', 'ENVIRONMENT=web',
        '-s', 'EXIT_RUNTIME=0',
        '-s', 'EXPORT_NAME=createTaisei',
        '-s', 'EXPORTED_FUNCTIONS=["_main", "_vfs_sync_callback"]',
        '-s', 'EXPORTED_RUNTIME_METHODS=["ccall","callMain","FS","ENV"]',
        '-s', 'FETCH_SUPPORT_INDEXEDDB=0',
        '-s', 'FETCH',
        '-s', 'FILESYSTEM=1',
        '-s', 'FORCE_FILESYSTEM=1',
        '-s', 'GL_ENABLE_GET_PROC_ADDRESS',
        '-s', 'GL_POOL_TEMP_BUFFERS=0',
        '-s', 'GL_PREINITIALIZED_CONTEXT=1',
        '-s', 'GL_SUPPORT_AUTOMATIC_ENABLE_EXTENSIONS=0',
        '-s', 'GL_SUPPORT_SIMPLE_ENABLE_EXTENSIONS=0',
        '-s', 'IGNORE_MISSING_MAIN=0',
        '-s', 'INITIAL_MEMORY=268435456',
        '-s', 'INVOKE_RUN=0',
        '-s', 'LLD_REPORT_UNDEFINED',
        '-s', 'MAX_WEBGL_VERSION=2',
        '-s', 'MIN_WEBGL_VERSION=2',
        '-s', 'MODULARIZE=1',
        '-s', 'STACK_SIZE=1MB',
        '-s', 'SUPPORT_BIG_ENDIAN=1',
        '-s', 'WASM=1',
        '-lGL',
        '-legl.js',
        '-lidbfs.js',
        '-lwebgl.js',
        '-lhtml5',   # NOTE: SDL dependency; should be fixed there
    ]

    em_link_args += subproject('koishi').get_variable('koishi_external_link_args')

    if em_debug
        em_link_output_suffixes += ['wasm.map']
        em_link_args += [
            '--profiling',
            '-g3',
            '-gsource-map',
            '--source-map-base', meson.get_external_property('source_map_base', 'http://0.0.0.0:6931/'),
            '-s', 'ASSERTIONS=2',
            '-s', 'GL_ASSERTIONS=1',
            '-s', 'GL_DEBUG=1',
            '-s', 'GL_TRACK_ERRORS=1',
        ]
    else
        em_link_args += [
            '-g0',
            '-s', 'ASSERTIONS=0',
            '-s', 'GL_TRACK_ERRORS=0',
        ]

        if get_option('optimization') != '0'
            em_link_args += ['--closure', '1']
        endif
    endif

    foreach suffix : em_link_output_suffixes
        em_link_outputs += ['@0@.@1@'.format(taisei_basename, suffix)]
    endforeach

    # The only way to bundle transitive deps into a link_whole static library
    # is to install it (https://github.com/mesonbuild/meson/issues/12638),
    # so do that and remove it later with an install script.
    libtaisei = static_library(taisei_basename, taisei_src, taisei_main_src,
        dependencies : [taisei_deps_linkwhole, taisei_deps, taisei_libs_deps],
        c_args : [em_common_args, taisei_c_args],
        c_pch : 'pch/taisei.pch.h',
        install : true,
        install_dir : '.',
        install_tag : 'trash',
        # Give it a predictable name for the removal script
        name_prefix : 'lib',
        name_suffix : 'a',
    )

    meson.add_install_script(
        post_install_remove_command, 'lib' + libtaisei.name() + '.a',
        install_tag : 'trash',
    )

    taisei = static_library(taisei_basename + '-full',
        link_whole : libtaisei,
    )

    taisei_js = custom_target(em_link_outputs[0],
        command : [
            meson.get_compiler('cpp').cmd_array(),
            taisei,
            '--pre-js', em_preamble,
            get_option('c_args'),
            taisei_link_args,
            get_option('c_link_args'),
            em_common_args,
            em_link_args,
            '-o', '@OUTPUT0@',
        ],
        build_by_default : true,
        output : em_link_outputs,
        install : true,
        install_dir : bindir,
        install_tag : 'runtime',
        console : true,
    )

    bindist_deps += taisei_js
elif host_machine.system() == 'nx'
    taisei_elf_name = '@0@.elf'.format(taisei_basename)
    taisei_elf = executable(taisei_elf_name, taisei_src, taisei_main_src,
        dependencies : [taisei_deps_linkwhole, taisei_deps, taisei_libs_deps],
        c_args : taisei_c_args,
        c_pch : 'pch/taisei.pch.h',
        link_args : taisei_link_args,
        install : is_debug_build,
        install_dir : bindir,
        override_options: ['strip=false'],
    )
    bindist_deps += taisei_elf

    taisei_nacp_name = '@0@.nacp'.format(taisei_basename)
    taisei_nacp = custom_target(taisei_nacp_name,
        command : [
            find_program('nacptool'),
            '--create',
            nx_app_title,
            nx_app_author,
            taisei_version_string,
            '@OUTPUT@',
        ],
        build_by_default : true,
        install : false,
        output : taisei_nacp_name,
    )

    taisei_nro_name = '@0@.nro'.format(taisei_basename)
    taisei_nro = custom_target(taisei_nro_name,
        command : [
            find_program('elf2nro'),
            taisei_elf,
            '@OUTPUT@',
            '--nacp=@0@'.format(taisei_nacp.full_path()),   # if we could pass the path in a standalone argument, we could have meson generate an implicit dependency here...
            '--icon=@0@'.format(nx_icon_path),
        ],
        build_by_default : true,
        depends : [taisei_nacp],
        install : true,
        install_dir : bindir,
        install_tag : 'runtime',
        output : taisei_nro_name,
    )
    bindist_deps += taisei_nro
else
    libtaisei = static_library(taisei_basename, taisei_src,
        dependencies : [taisei_deps, taisei_libs_deps],
        c_args : taisei_c_args,
        c_pch : 'pch/taisei.pch.h',
        install : false,
    )

    libtaisei_dep = declare_dependency(
        compile_args : taisei_c_args,
        dependencies : [taisei_deps_linkwhole, taisei_deps, taisei_libs_deps],
        include_directories : include_directories('.'),
        # The other internal libs go here too for .as_link_whole() to do its job
        link_with : [libtaisei, taisei_libs],
    )

    have_taisei_exe = true
    taisei = executable(taisei_basename, taisei_main_src,
        dependencies : stages_live_reload ? libtaisei_dep.as_link_whole() : libtaisei_dep,
        win_subsystem : get_option('win_console') ? 'console' : 'windows',
        install : true,
        install_dir : bindir,
        export_dynamic : stages_live_reload,
        link_args : taisei_link_args,
    )

    if host_machine.system() == 'darwin'
        have_debug_syms_target = true
        debug_symbols_file = '@0@.dwarf'.format(taisei_basename)
        debug_symbols = custom_target(debug_symbols_file,
            command : [
                find_program('dsymutil'),
                '--flat',
                '@INPUT@',
                '-o', '@OUTPUT@',
            ],
            build_by_default : false,
            install : false,
            input : taisei,
            output : debug_symbols_file
        )
    else
        have_debug_syms_target = true
        debug_symbols_file = '@0@.dwarf'.format(taisei_basename)
        debug_symbols = custom_target(debug_symbols_file,
            command : [
                find_program('strip'),
                '--only-keep-debug',
                '@INPUT@',
                '-o', '@OUTPUT@'
            ],
            build_by_default : false,
            install : false,
            input : taisei,
            output : debug_symbols_file
        )
    endif

    bindist_deps += taisei
    have_libtaisei = true
endif
